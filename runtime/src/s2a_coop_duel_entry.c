// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_duel_entry.h"

#include <string.h>
#include <unistd.h>

#include "s2a_coop_duel_udp.h"

static int send_msg(s2a_coop_duel_entry *e, uint8_t type, const s2a_duel_msg *m, uint32_t tick, uint64_t now_ms) {
    (void)now_ms;
    s2a_duel_hdr h;
    memset(&h, 0, sizeof h);
    h.room_gen = e->room_gen;
    h.match_id = e->match_id;
    h.round_no = 1;
    h.seat = (uint8_t)e->role;
    h.seq = ++e->seq;
    h.tick = tick;
    h.revision = e->role == S2A_DUEL_ENTRY_HOST ? e->host.duel.revision : 0;
    uint8_t buf[S2A_DUEL_MAX_FRAME];
    int n = s2a_coop_duel_pack(type, &h, m, buf, sizeof buf);
    if (n <= 0 || s2a_duel_udp_send(e->fd, &e->peer, buf, (size_t)n) != 1) return 0;
    e->tx_frames++;
    return 1;
}

static void send_ack(s2a_coop_duel_entry *e, const s2a_duel_frame *fr, uint8_t ack_type, uint32_t tick, uint64_t now_ms) {
    s2a_duel_msg a;
    memset(&a, 0, sizeof a);
    a.ack_type = ack_type;
    a.ack_seq = fr->h.seq;
    a.applied_rev = fr->h.revision;
    e->last_ack_type = ack_type;
    send_msg(e, S2A_DUEL_MSG_ACK, &a, tick, now_ms);
}

int s2a_coop_duel_entry_open(s2a_coop_duel_entry *e, int role, uint32_t peer_ip_be, uint16_t peer_port,
                             uint16_t local_port, uint64_t room_gen, uint32_t match_id, uint32_t rules_gen) {
    if (!e || (role != S2A_DUEL_ENTRY_HOST && role != S2A_DUEL_ENTRY_GUEST)) return 0;
    if (role == S2A_DUEL_ENTRY_HOST && !peer_ip_be && !peer_port) {
        // 房主等访客 HELLO 学习地址（peer_port 0 = 未已知）
    } else if (!peer_ip_be || !peer_port) {
        return 0;
    }
    memset(e, 0, sizeof *e);
    e->fd = s2a_duel_udp_open(local_port);
    if (e->fd < 0) return 0;
    uint16_t got = 0;
    if (!s2a_duel_udp_port(e->fd, &got)) {
        s2a_coop_duel_entry_close(e);
        return 0;
    }
    e->role = role;
    e->local_port = got;
    e->peer_port = peer_port;
    e->peer.sin_family = AF_INET;
    e->peer.sin_port = htons(peer_port);
    e->peer.sin_addr.s_addr = peer_ip_be;
    e->room_gen = room_gen;
    e->match_id = match_id;
    e->ids_adopted = role == S2A_DUEL_ENTRY_HOST;   // 房主的编号是自己的；访客等房主 HELLO 再对齐
    e->rules_gen = rules_gen ? rules_gen : 1;
    s2a_duel_cfg_default(&e->cfg);
    if (role == S2A_DUEL_ENTRY_HOST) {
        s2a_coop_duel_host_init(&e->host, &e->cfg, match_id, e->rules_gen, 0, 1, 1, 30, 100, 0);
        s2a_coop_duel_arbiter_init(&e->arb, &e->host);
    }
    e->active = 1;
    return 1;
}

void s2a_coop_duel_entry_close(s2a_coop_duel_entry *e) {
    if (!e) return;
    if (e->fd >= 0) close(e->fd);
    e->fd = -1;
    e->active = 0;
}

int s2a_coop_duel_entry_contact(s2a_coop_duel_entry *e, int attacker, int target, int guarded, uint32_t instance,
                                uint64_t now_ms) {
    if (!e || !e->active || e->role != S2A_DUEL_ENTRY_HOST) return 0;
    s2a_coop_duel_host *h = &e->host;
    if (h->duel.phase != S2A_DUEL_FIGHT) return 0;
    uint64_t elapsed_ms = (uint64_t)s2a_duel_fight_elapsed_ms(&h->duel, now_ms * 1000000ull);
    uint32_t tick = h->start_tick + (uint32_t)(elapsed_ms * h->tick_hz / 1000ull);
    if (tick < h->start_tick) tick = h->start_tick;
    return s2a_coop_duel_host_queue_contact(h, (uint8_t)attacker, (uint8_t)target, guarded ? 1 : 2, instance, tick,
                                            now_ms);
}

// C2 访客上报自机一次接触（挥剑命中/被格挡）：发给房主，由房主按自己的时间轴排队结算。
int s2a_coop_duel_entry_report_contact(s2a_coop_duel_entry *e, int attacker, int target, int guarded,
                                      uint32_t instance, uint64_t now_ms) {
    if (!e || !e->active || e->role != S2A_DUEL_ENTRY_GUEST) return 0;
    if (attacker != 0 || target != 1) return 0;   // 访客只能报告自己受击
    if (!e->start_seen || e->ui.phase != 3) return 0;   // 只在 FIGHT 阶段报
    s2a_duel_msg m;
    memset(&m, 0, sizeof m);
    m.attacker = (uint8_t)attacker;
    m.target = (uint8_t)target;
    m.verdict = (uint8_t)(guarded ? 1 : 2);   // 与 queue_contact 一致：1 = 被格挡，2 = 命中
    m.instance = instance;
    return send_msg(e, S2A_DUEL_MSG_CONTACT, &m, 0, now_ms);
}

static void host_tick(s2a_coop_duel_entry *e, uint64_t now_ms) {
    s2a_coop_duel_host *h = &e->host;
    s2a_duel_msg m;
    if (!e->peer.sin_port) return;   // 还不知道访客地址（等 HELLO）
    if (!e->rules_sent) {
        memset(&m, 0, sizeof m);
        s2a_coop_duel_host_fill_rules(h, &m);
        send_msg(e, S2A_DUEL_MSG_RULES, &m, 0, now_ms);
        e->rules_sent = 1;
    }
    if (!e->ready_sent) {
        memset(&m, 0, sizeof m);
        e->host.ready_gen = s2a_coop_duel_host_announce_ready(h, &m, now_ms);
        send_msg(e, S2A_DUEL_MSG_READY, &m, 0, now_ms);
        e->ready_sent = 1;
    }
    if (e->start_sent && h->duel.phase != S2A_DUEL_MATCH_END && h->duel.phase != S2A_DUEL_ABORTED) {
        s2a_coop_duel_host_commit(h, now_ms);
        for (int i = 0; i < h->out_n; i++) {
            memset(&m, 0, sizeof m);
            s2a_coop_duel_host_fill_contact(h, i, &m);
            send_msg(e, S2A_DUEL_MSG_CONTACT, &m, h->start_tick, now_ms);
        }
        if (h->duel.revision != e->last_score_rev) {
            memset(&m, 0, sizeof m);
            s2a_coop_duel_host_fill_score(h, &m);
            if (send_msg(e, S2A_DUEL_MSG_SCORE, &m, h->start_tick, now_ms)) e->last_score_rev = h->duel.revision;
        }
    }
    if (h->end_emitted && !h->end_acked && now_ms >= e->last_end_ms) {
        memset(&m, 0, sizeof m);
        s2a_coop_duel_host_fill_end(h, &m);
        send_msg(e, S2A_DUEL_MSG_END, &m, h->duel.revision, now_ms);
        e->last_end_ms = now_ms + 200;
    }
}

static void host_rx(s2a_coop_duel_entry *e, const s2a_duel_frame *fr, const s2a_duel_msg *m, uint64_t now_ms) {
    s2a_coop_duel_host *h = &e->host;
    switch (fr->h.type) {
    case S2A_DUEL_MSG_HELLO:
        break;
    case S2A_DUEL_MSG_READY:
        if (!e->start_sent && m->ready && m->ready_gen == h->ready_gen) {
            uint32_t st = 0, dl = 0;
            if (s2a_coop_duel_host_confirm_ready(h, m->ready_gen, now_ms, &st, &dl)) {
                s2a_duel_msg sm;
                memset(&sm, 0, sizeof sm);
                s2a_coop_duel_host_fill_start(h, &sm);
                send_msg(e, S2A_DUEL_MSG_START, &sm, st, now_ms);
                e->start_sent = 1;
                e->last_score_rev = 0;
            }
        }
        break;
    case S2A_DUEL_MSG_ACK:
        s2a_coop_duel_host_on_ack(h, m->ack_type, m->ack_seq, m->applied_rev, now_ms);
        break;
    case S2A_DUEL_MSG_CONTACT:
        // CONTACT 由受击端采样。访客占席 1，不能把上报者当成攻击者。
        if (fr->h.seat == 1 && m->target == 1 && m->attacker == 0 && (m->verdict == 1 || m->verdict == 2))
            s2a_coop_duel_entry_contact(e, m->attacker, m->target, m->verdict == 1, m->instance, now_ms);
        break;
    case S2A_DUEL_MSG_POSE: {
        uint64_t elapsed_ms = (uint64_t)s2a_duel_fight_elapsed_ms(&h->duel, now_ms * 1000000ull);
        uint32_t tick = h->start_tick + (uint32_t)(elapsed_ms * h->tick_hz / 1000ull);
        int r = s2a_coop_duel_arbiter_pose(&e->arb, fr->h.seat, m, fr->h.tick ? fr->h.tick : tick, now_ms);
        (void)r;
        break;
    }
    case S2A_DUEL_MSG_RESYNC:
        if (!e->rules_sent) break;
        {
            s2a_duel_msg rm;
            memset(&rm, 0, sizeof rm);
            s2a_coop_duel_host_fill_rules(h, &rm);
            send_msg(e, S2A_DUEL_MSG_RULES, &rm, 0, now_ms);
            if (e->ready_sent && !e->start_sent) {   // 准备也重发：对齐前的那份可能已被丢
                memset(&rm, 0, sizeof rm);
                e->host.ready_gen = s2a_coop_duel_host_announce_ready(h, &rm, now_ms);
                send_msg(e, S2A_DUEL_MSG_READY, &rm, 0, now_ms);
            }
            if (e->start_sent) {
                memset(&rm, 0, sizeof rm);
                s2a_coop_duel_host_fill_score(h, &rm);
                send_msg(e, S2A_DUEL_MSG_SCORE, &rm, h->start_tick, now_ms);
            }
        }
        break;
    case S2A_DUEL_MSG_ABORT:
        s2a_duel_abort(&h->duel, now_ms * 1000000ull, 2);
        s2a_coop_duel_host_commit(h, now_ms);
        break;
    default:
        break;
    }
}

static void guest_rx(s2a_coop_duel_entry *e, const s2a_duel_frame *fr, const s2a_duel_msg *m, uint64_t now_ms) {
    e->peer_seq = fr->h.seq;
    switch (fr->h.type) {
    case S2A_DUEL_MSG_RULES:
        e->rules_gen = m->rules_gen;
        e->ui.rules_gen = m->rules_gen;
        e->ui.rules_ready = m->rules_gen != 0;
        e->ui.wins_needed = m->wins_needed;
        e->ui.max_rounds = m->max_rounds;
        e->ui.hp[0] = e->ui.hp[1] = m->hp;
        break;
    case S2A_DUEL_MSG_READY:
        if (!e->ready_echoed && m->ready_gen) {
            s2a_duel_msg r;
            memset(&r, 0, sizeof r);
            r.rules_gen = e->rules_gen;
            r.ready_gen = m->ready_gen;
            r.ready = 1;
            send_msg(e, S2A_DUEL_MSG_READY, &r, 0, now_ms);
            e->ready_echoed = 1;
            e->ui.ready[0] = 1;
            e->ui.ready[1] = 1;
            e->ui.phase = 1;
        }
        break;
    case S2A_DUEL_MSG_START:
        e->start_tick = m->start_tick;
        e->deadline_tick = m->deadline_tick;
        e->start_seen = 1;
        e->ui.phase = 2;
        e->ui.countdown_ms = 3000;
        send_ack(e, fr, S2A_DUEL_MSG_START, m->start_tick, now_ms);
        break;
    case S2A_DUEL_MSG_SCORE:
        e->ui.phase = m->phase;
        e->ui.hp[0] = m->hp_now[0];
        e->ui.hp[1] = m->hp_now[1];
        e->ui.score[0] = m->wins[0];
        e->ui.score[1] = m->wins[1];
        e->ui.remain_ms = (int)(m->remain_tick && m->remain_tick < 0x7fffffffu ? m->remain_tick : 0);
        send_ack(e, fr, S2A_DUEL_MSG_SCORE, 0, now_ms);
        break;
    case S2A_DUEL_MSG_END:
        e->ui.phase = 6;
        e->ui.result = m->winner == 0 ? 1 : m->winner == 1 ? 2 : 3;   // 线格式 0 主 / 1 客 / 2 平 → 界面 1/2/3
        if (m->wins[0] || m->wins[1]) {
            e->ui.score[0] = m->wins[0];
            e->ui.score[1] = m->wins[1];
        }
        e->ended = 1;
        send_ack(e, fr, S2A_DUEL_MSG_END, 0, now_ms);
        break;
    case S2A_DUEL_MSG_ABORT:
        e->ui.phase = 6;
        e->ui.aborted_reason = m->reason ? 2 : 1;
        e->ended = 1;
        break;
    default:
        break;
    }
}

void s2a_coop_duel_entry_tick(s2a_coop_duel_entry *e, uint64_t now_ms) {
    if (!e || !e->active) return;
    for (int i = 0; i < 16; i++) {
        s2a_duel_frame fr;
        s2a_duel_msg m;
        struct sockaddr_in from;
        memset(&from, 0, sizeof from);
        int r = s2a_duel_udp_recv(e->fd, &fr, &m, &from);
        if (r == 0) break;
        if (r < 0) {
            e->rx_bad++;
            continue;
        }
        if (fr.h.room_gen != e->room_gen || fr.h.match_id != e->match_id) {
            // C1 握手协商：编号在 HELLO 里对齐（房主的编号为准），对齐前的其它帧一律丢弃。
            if (fr.h.type == S2A_DUEL_MSG_HELLO && (e->role == S2A_DUEL_ENTRY_HOST || !e->ids_adopted)) {
                if (e->role == S2A_DUEL_ENTRY_HOST) {
                    if (!e->peer.sin_port && from.sin_port) {
                        e->peer = from;
                        e->peer_port = ntohs(from.sin_port);
                    }
                    s2a_duel_msg hm;
                    memset(&hm, 0, sizeof hm);
                    hm.hello_min = 1;
                    hm.hello_max = 1;
                    hm.caps = S2A_DUEL_HELLO_CAP_TRAJ | S2A_DUEL_HELLO_CAP_RELIABLE;
                    send_msg(e, S2A_DUEL_MSG_HELLO, &hm, 0, now_ms);   // 带房主自己的 room_gen/match_id
                } else {
                    e->room_gen = fr.h.room_gen;
                    e->match_id = fr.h.match_id;
                    e->ids_adopted = 1;
                }
                e->rx_frames++;
                continue;
            }
            if (e->role == S2A_DUEL_ENTRY_GUEST && !e->ids_adopted) {
                e->rx_early++;   // 访客还没对齐编号：这是正常的握手竞态，不算非法帧
                continue;
            }
            e->rx_bad++;
            continue;
        }
        if (fr.h.type == S2A_DUEL_MSG_HELLO && e->role == S2A_DUEL_ENTRY_GUEST) {
            e->ids_adopted = 1;   // 编号已一致：也视为对齐完成
            continue;
        }
        e->rx_frames++;
        e->last_rx_ms = now_ms;
        if (e->role == S2A_DUEL_ENTRY_HOST && !e->peer.sin_port && from.sin_port) {
            e->peer = from;
            e->peer_port = ntohs(from.sin_port);
        }
        if (e->role == S2A_DUEL_ENTRY_HOST) host_rx(e, &fr, &m, now_ms);
        else guest_rx(e, &fr, &m, now_ms);
    }
    if (e->role == S2A_DUEL_ENTRY_HOST) host_tick(e, now_ms);
    else if (e->role == S2A_DUEL_ENTRY_GUEST && e->ids_adopted && !e->ui.rules_ready && !e->resync_sent) {
        // C1 对齐后房规/准备可能已被丢（对齐前所有帧都过不了编号检查）：请房主重发一次。
        s2a_duel_msg rm;
        memset(&rm, 0, sizeof rm);
        if (send_msg(e, S2A_DUEL_MSG_RESYNC, &rm, 0, now_ms)) e->resync_sent = 1;
    }
    if (e->role == S2A_DUEL_ENTRY_GUEST && !e->start_seen && !e->ui.rules_ready) {
        if (!e->last_hello_ms || now_ms > e->last_hello_ms + 500) {
            e->last_hello_ms = now_ms;
            s2a_duel_msg hm;
            memset(&hm, 0, sizeof hm);
            hm.hello_min = 1;
            hm.hello_max = 1;
            hm.caps = S2A_DUEL_HELLO_CAP_TRAJ | S2A_DUEL_HELLO_CAP_RELIABLE;
            send_msg(e, S2A_DUEL_MSG_HELLO, &hm, 0, now_ms);
        }
    }
}

const s2a_coop_duel_ui_state *s2a_coop_duel_entry_ui(s2a_coop_duel_entry *e, uint64_t now_ms) {
    if (!e) return NULL;
    if (e->role == S2A_DUEL_ENTRY_HOST) {
        s2a_coop_duel_ui_from(&e->host.duel, now_ms, -1, e->rules_gen, &e->ui);
    } else {
        e->ui.mode = S2A_DUEL_UI_MODE_DUEL;
        e->ui.latency_ms = -1;
        if (e->ui.phase < 2 && e->ui.rules_ready && e->ui.phase == 0 && !e->ready_echoed) e->ui.phase = 0;
    }
    return &e->ui;
}

int s2a_coop_duel_entry_done(const s2a_coop_duel_entry *e) {
    if (!e || !e->active) return 0;
    if (e->role == S2A_DUEL_ENTRY_HOST)
        return e->host.duel.phase == S2A_DUEL_MATCH_END || e->host.duel.phase == S2A_DUEL_ABORTED;
    return e->ended;
}
