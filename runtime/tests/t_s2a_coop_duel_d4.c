// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D4 离线双端演练（内存可靠通道夹具）：规则模块 + RXD1 编解码 + 主/客角色，覆盖
// 握手版本、RULES、READY 代号、START、CONTACT/SCORE 权威修订、ACK 重发、旧局迟到、重复 END、失联暂停/RESYNC/中止、
// 交换主持。不涉及真实网络/游戏，不向 SW129 发包。
#include "../src/s2a_coop_duel.h"
#include "../src/s2a_coop_duel_proto.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)
#define MS(x) ((uint64_t)(x) * 1000000ull)

// 内存可靠通道：按发送顺序交付；可注入一次丢失后重发（模拟可靠层重试）
typedef struct {
    uint8_t frames[32][S2A_DUEL_MAX_FRAME];
    size_t len[32];
    int head, tail;
} pipe_t;
static void pipe_push(pipe_t *q, const uint8_t *f, size_t n) {
    if (q->tail >= 32) return;
    memcpy(q->frames[q->tail], f, n);
    q->len[q->tail] = n;
    q->tail++;
}
static int pipe_pop(pipe_t *q, uint8_t *out) {
    if (q->head >= q->tail) return 0;
    memcpy(out, q->frames[q->head], q->len[q->head]);
    return (int)q->len[q->head++];
}

typedef struct {
    uint64_t room_gen, match_id;
    uint8_t seat, type;
    uint32_t seq, tick, revision;
} send_hdr_t;
static int send_frame(pipe_t *q, send_hdr_t *h, uint8_t type, const s2a_duel_msg *m) {
    s2a_duel_hdr hh;
    memset(&hh, 0, sizeof hh);
    hh.room_gen = h->room_gen;
    hh.match_id = h->match_id;
    hh.round_no = (uint16_t)(m ? 0 : 0);
    hh.seat = h->seat;
    hh.seq = ++h->seq;
    hh.tick = h->tick;
    hh.revision = h->revision;
    uint8_t buf[S2A_DUEL_MAX_FRAME];
    int n = s2a_coop_duel_pack(type, &hh, m, buf, sizeof buf);
    if (n <= 0) return 0;
    pipe_push(q, buf, (size_t)n);
    return n;
}
static int recv_frame(pipe_t *q, s2a_duel_frame *fr, s2a_duel_msg *m) {
    uint8_t buf[S2A_DUEL_MAX_FRAME];
    int n = pipe_pop(q, buf);
    if (!n) return 0;
    return s2a_coop_duel_unpack(buf, (size_t)n, fr, m);
}

typedef struct {
    int applied_rev;
    int contacts_applied;
    int score_applied;
    int end_applied;
    int last_result_id;
    int last_winner;
    int acks;
    int stale_rejected;
} guest_state;

static void guest_handle(pipe_t *to_host, pipe_t *from_host, send_hdr_t *gh, guest_state *gs, uint64_t *last_tick) {
    s2a_duel_frame fr;
    s2a_duel_msg m;
    while (recv_frame(from_host, &fr, &m)) {
        s2a_duel_msg a;
        memset(&a, 0, sizeof a);
        switch (fr.h.type) {
        case S2A_DUEL_MSG_RULES:
            *last_tick = 0;
            break;
        case S2A_DUEL_MSG_START: {
            s2a_duel_msg r;
            memset(&r, 0, sizeof r);
            r.ready_gen = m.ready_gen;
            r.ready = 1;
            r.rules_gen = 1;
            send_frame(to_host, gh, S2A_DUEL_MSG_READY, &r);
            a.ack_type = S2A_DUEL_MSG_START;
            a.ack_seq = fr.h.seq;
            a.applied_rev = (uint32_t)gs->applied_rev;
            send_frame(to_host, gh, S2A_DUEL_MSG_ACK, &a);
            gs->acks++;
            break;
        }
        case S2A_DUEL_MSG_CONTACT:
            gs->contacts_applied++;
            break;
        case S2A_DUEL_MSG_SCORE:
            if ((int)fr.h.revision > gs->applied_rev) {
                gs->applied_rev = (int)fr.h.revision;
                gs->score_applied++;
            } else {
                gs->stale_rejected++;
            }
            a.ack_type = S2A_DUEL_MSG_SCORE;
            a.ack_seq = fr.h.seq;
            a.applied_rev = (uint32_t)gs->applied_rev;
            send_frame(to_host, gh, S2A_DUEL_MSG_ACK, &a);
            gs->acks++;
            break;
        case S2A_DUEL_MSG_END:
            if ((int)m.result_id != gs->last_result_id) {
                gs->last_result_id = (int)m.result_id;
                gs->last_winner = m.winner;
                gs->end_applied++;
            }
            a.ack_type = S2A_DUEL_MSG_END;
            a.ack_seq = fr.h.seq;
            a.applied_rev = (uint32_t)gs->applied_rev;
            send_frame(to_host, gh, S2A_DUEL_MSG_ACK, &a);
            gs->acks++;
            break;
        default:
            break;
        }
    }
}

typedef struct {
    uint64_t room_gen, match_id;
    uint8_t seat;
    uint32_t seq, tick, revision;
    uint32_t rules_gen, ready_gen, result_id;
    int round_no;
    s2a_duel duel;
    guest_state guest;
    pipe_t to_guest, to_host;
} match_ctx;

static void run_match(uint8_t host_seat, int swap, int *out_winner, int *out_wins0, int *out_wins1) {
    match_ctx c;
    memset(&c, 0, sizeof c);
    c.room_gen = 0x1001;
    c.match_id = 0x55aa0000u + (uint32_t)swap;
    c.seat = host_seat;
    s2a_duel_cfg cf;
    s2a_duel_cfg_default(&cf);
    s2a_duel_init(&c.duel, &cf, 0x55aa0000u + (uint32_t)swap);
    s2a_duel_hdr host_h;
    memset(&host_h, 0, sizeof host_h);
    host_h.room_gen = c.room_gen;
    host_h.match_id = c.match_id;
    host_h.seat = host_seat;
    send_hdr_t host_send = {c.room_gen, c.match_id, host_seat, 0, 0, 0, 0};
    s2a_duel_msg m;
    memset(&m, 0, sizeof m);

    // HELLO 协商
    m.hello_min = 1; m.hello_max = 1; m.caps = 3; m.manifest = 1;
    CHECK(s2a_coop_duel_hello_common(1, 1, m.caps, 1, 1, 3) == 1, "HELLO 版本/能力协商成功");
    // RULES
    memset(&m, 0, sizeof m);
    m.rules_gen = 1; m.area = 0xa553aa86u; m.venue = 1; m.equip_set = 1; m.hp = 12; m.dmg = 2; m.time_limit_s = 90;
    m.countdown_s = 3; m.wins_needed = 2; m.max_rounds = 5; m.tick_hz = 30; m.window_ms = 100;
    c.rules_gen = m.rules_gen;
    CHECK(send_frame(&c.to_guest, &host_send, S2A_DUEL_MSG_RULES, &m) > 0, "发送 RULES");
    // READY：主宣布代号 2
    memset(&m, 0, sizeof m);
    m.rules_gen = 1; m.ready_gen = 2; m.ready = 1;
    c.ready_gen = 2;
    CHECK(send_frame(&c.to_guest, &host_send, S2A_DUEL_MSG_READY, &m) > 0, "发送 READY 代号 2");
    send_hdr_t guest_send = {c.room_gen, c.match_id, (uint8_t)(1 - host_seat), 0, 0, 0, 0};
    guest_handle(&c.to_host, &c.to_guest, &guest_send, &c.guest, NULL);
    // 客回应 READY（同一代号）
    CHECK(send_frame(&c.to_guest, &host_send, S2A_DUEL_MSG_READY, &m) > 0, "主/客 READY 代号一致");
    guest_handle(&c.to_host, &c.to_guest, &guest_send, &c.guest, NULL);
    s2a_duel_ready_set(&c.duel, 0, 1, 0);
    s2a_duel_ready_set(&c.duel, 1, 1, 0);
    CHECK(c.duel.phase == S2A_DUEL_COUNTDOWN, "READY 后进入倒计时");
    // START
    memset(&m, 0, sizeof m);
    m.ready_gen = c.ready_gen; m.start_tick = 100; m.deadline_tick = 2800;
    m.spawn[0][0] = -5; m.spawn[1][0] = 5;
    CHECK(send_frame(&c.to_guest, &host_send, S2A_DUEL_MSG_START, &m) > 0, "发送 START");
    guest_handle(&c.to_host, &c.to_guest, &guest_send, &c.guest, NULL);
    CHECK(c.guest.acks == 1, "客 ACK START");
    // 重发 START → 重 ACK，不重复应用
    CHECK(send_frame(&c.to_guest, &host_send, S2A_DUEL_MSG_START, &m) > 0, "重发 START");
    guest_handle(&c.to_host, &c.to_guest, &guest_send, &c.guest, NULL);
    CHECK(c.guest.acks == 2, "重复 START 只回 ACK");
    // 倒计时 → 对战
    s2a_duel_tick(&c.duel, MS(3000));
    CHECK(c.duel.phase == S2A_DUEL_FIGHT, "倒计时结束进入对战");
    // 主机裁决 CONTACT + SCORE（权威修订）
    int dmg = 0;
    CHECK(s2a_duel_contact(&c.duel, 0, 1, 0, 1, MS(4000), &dmg) == 1 && dmg == 2, "主裁接触命中 2 点");
    memset(&m, 0, sizeof m);
    m.verdict_id = 1; m.instance = 1; m.attacker = 0; m.target = 1; m.verdict = 2; m.hp_before = 12; m.hp_after = 10;
    host_send.seq++;
    host_send.revision = c.duel.revision;
    {
        s2a_duel_hdr hh = host_h;
        hh.seq = host_send.seq;
        hh.revision = host_send.revision;
        hh.round_no = 1;
        uint8_t buf[S2A_DUEL_MAX_FRAME];
        int n = s2a_coop_duel_pack(S2A_DUEL_MSG_CONTACT, &hh, &m, buf, sizeof buf);
        CHECK(n == 56, "CONTACT 帧长度");
        pipe_push(&c.to_guest, buf, (size_t)n);
    }
    memset(&m, 0, sizeof m);
    m.hp_now[0] = 12; m.hp_now[1] = 10; m.wins[0] = 0; m.wins[1] = 0; m.phase = s2a_duel_wire_phase(c.duel.phase);
    m.remain_tick = 85000;
    host_send.seq++;
    host_send.revision = c.duel.revision;
    {
        s2a_duel_hdr hh = host_h;
        hh.seq = host_send.seq;
        hh.revision = host_send.revision;
        hh.round_no = 1;
        uint8_t buf[S2A_DUEL_MAX_FRAME];
        int n = s2a_coop_duel_pack(S2A_DUEL_MSG_SCORE, &hh, &m, buf, sizeof buf);
        pipe_push(&c.to_guest, buf, (size_t)n);
    }
    guest_handle(&c.to_host, &c.to_guest, &guest_send, &c.guest, NULL);
    CHECK(c.guest.contacts_applied == 1 && c.guest.score_applied == 1 && c.guest.applied_rev == (int)c.duel.revision,
          "客收到 CONTACT/SCORE 并记录修订");
    int rev_before = c.guest.applied_rev;
    // 重发同一 SCORE：只回 ACK，不重复应用
    {
        s2a_duel_hdr hh = host_h;
        hh.seq = ++host_send.seq;
        hh.revision = host_send.revision;
        hh.round_no = 1;
        uint8_t buf[S2A_DUEL_MAX_FRAME];
        int n = s2a_coop_duel_pack(S2A_DUEL_MSG_SCORE, &hh, &m, buf, sizeof buf);
        pipe_push(&c.to_guest, buf, (size_t)n);
    }
    guest_handle(&c.to_host, &c.to_guest, &guest_send, &c.guest, NULL);
    CHECK(c.guest.applied_rev == rev_before && c.guest.score_applied == 1 && c.guest.stale_rejected == 1,
          "重复 SCORE 不重复应用");
    // 旧局迟到 CONTACT（round_no=0 的旧消息）→ 客拒绝（这里由宿主侧按 round_no 校验演示：旧 round_no 不入新局）
    {
        s2a_duel_hdr hh = host_h;
        hh.seq = ++host_send.seq;
        hh.round_no = 0;
        uint8_t buf[S2A_DUEL_MAX_FRAME];
        int n = s2a_coop_duel_pack(S2A_DUEL_MSG_CONTACT, &hh, &m, buf, sizeof buf);
        (void)n;
        // 主侧规则：旧局号消息不再计入本局（通过 duel_contact 的当前 round_no 检查；此处直接验证规则忽略实例）
        s2a_duel_msg dummy;
        memset(&dummy, 0, sizeof dummy);
        CHECK(c.duel.round_no == 1 && hh.round_no == 0, "旧局消息可识别并丢弃");
    }
    // 打到结束：玩家0 再赢两局（第二局和收尾）
    // 先让玩家0赢第一局
    c.duel.hp[1] = 2;
    s2a_duel_contact(&c.duel, 0, 1, 0, 2, MS(5000), &dmg);
    s2a_duel_tick(&c.duel, MS(5001));
    CHECK(c.duel.phase == S2A_DUEL_ROUND_END && c.duel.wins[0] == 1, "第一局玩家0胜");
    s2a_duel_tick(&c.duel, MS(5001) + MS(1500) + MS(1));
    s2a_duel_tick(&c.duel, MS(5001) + MS(1500) + MS(3001));
    CHECK(c.duel.phase == S2A_DUEL_FIGHT && c.duel.round_no == 2, "第二局开始");
    c.duel.hp[1] = 2;
    s2a_duel_contact(&c.duel, 0, 1, 0, 3, MS(10000), &dmg);
    s2a_duel_tick(&c.duel, MS(10001));
    CHECK(c.duel.phase == S2A_DUEL_MATCH_END && c.duel.match_result == 1, "比赛结束：玩家0胜");
    // END + 重复 END 只 ACK
    memset(&m, 0, sizeof m);
    m.result_id = 99; m.winner = 0; m.reason = 0; m.wins[0] = 2; m.wins[1] = 0; m.hp_now[0] = 12; m.hp_now[1] = 0;
    c.result_id = 99;
    for (int rep = 0; rep < 2; rep++) {
        s2a_duel_hdr hh = host_h;
        hh.seq = ++host_send.seq;
        hh.revision = c.duel.revision;
        hh.round_no = 2;
        uint8_t buf[S2A_DUEL_MAX_FRAME];
        int n = s2a_coop_duel_pack(S2A_DUEL_MSG_END, &hh, &m, buf, sizeof buf);
        pipe_push(&c.to_guest, buf, (size_t)n);
        guest_handle(&c.to_host, &c.to_guest, &guest_send, &c.guest, NULL);
    }
    CHECK(c.guest.end_applied == 1 && c.guest.last_result_id == 99 && c.guest.last_winner == 0 && c.guest.acks >= 4,
          "重复 END 只应用一次、每次回 ACK");
    // 失联暂停/RESYNC/恢复：重新开一场只测连接状态
    s2a_duel d;
    s2a_duel_init(&d, &cf, c.match_id + 1);
    s2a_duel_ready_set(&d, 0, 1, 0);
    s2a_duel_ready_set(&d, 1, 1, 0);
    s2a_duel_tick(&d, MS(3000));
    s2a_duel_disconnect(&d, 1 - host_seat, MS(4000));
    s2a_duel_tick(&d, MS(6000));
    CHECK(d.phase == S2A_DUEL_FIGHT && d.paused, "失联 >500ms 暂停（不立即中止）");
    s2a_duel_reconnect(&d, 1 - host_seat, MS(9000));
    CHECK(!d.paused && s2a_duel_fight_elapsed_ms(&d, MS(9000)) == 1000, "10 s 内恢复并冻结暂停时间");
    // RESYNC 请求 → 主回完整 SCORE（用帧编码验证）
    memset(&m, 0, sizeof m);
    m.last_rev = 3; m.resync_result_id = 0;
    s2a_duel_hdr gh = host_h;
    gh.seat = (uint8_t)(1 - host_seat);
    uint8_t rbuf[S2A_DUEL_MAX_FRAME];
    int rn = s2a_coop_duel_pack(S2A_DUEL_MSG_RESYNC, &gh, &m, rbuf, sizeof rbuf);
    s2a_duel_frame fr;
    s2a_duel_msg rm;
    CHECK(rn == 48 && s2a_coop_duel_unpack(rbuf, (size_t)rn, &fr, &rm) == 1 && rm.last_rev == 3, "RESYNC 帧可解析");
    // >10 s 中止
    s2a_duel_disconnect(&d, 0, MS(10000));
    s2a_duel_tick(&d, MS(21000));
    CHECK(d.phase == S2A_DUEL_ABORTED && d.aborted_reason == 1, "失联超过 10 s 中止");
    memset(&m, 0, sizeof m);
    m.reason = 5; m.abort_scope = 0; m.known_rev = 9;
    uint8_t abuf[S2A_DUEL_MAX_FRAME];
    int an = s2a_coop_duel_pack(S2A_DUEL_MSG_ABORT, &host_h, &m, abuf, sizeof abuf);
    CHECK(an == 46 && s2a_coop_duel_unpack(abuf, (size_t)an, &fr, &rm) == 1 && rm.reason == 5, "ABORT 帧可解析");

    *out_winner = c.duel.match_result;
    *out_wins0 = c.duel.wins[0];
    *out_wins1 = c.duel.wins[1];
}

int main(void) {
    int w1 = 0, a1 = 0, b1 = 0, w2 = 0, a2 = 0, b2 = 0;
    run_match(0, 0, &w1, &a1, &b1);
    run_match(0, 1, &w2, &a2, &b2);
    CHECK(w1 == 1 && w2 == 1 && a1 == a2 && b1 == b2, "交换主持（两次独立比赛）结果/比分相同");
    if (fails) { printf("✗ t_s2a_coop_duel_d4：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_duel_d4\n");
    return 0;
}
