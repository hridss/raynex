// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_duel_host.h"

#include <string.h>

static uint32_t ms_to_tick(const s2a_coop_duel_host *h, uint64_t ms) {
    if (!h->tick_hz) return 0;
    return (uint32_t)((ms * (uint64_t)h->tick_hz) / 1000ull);
}

void s2a_coop_duel_host_init(s2a_coop_duel_host *h, const s2a_duel_cfg *cfg, uint32_t match_id, uint32_t rules_gen,
                             uint32_t area, uint16_t venue, uint16_t equip_set, uint32_t tick_hz, uint16_t window_ms,
                             uint8_t seat) {
    if (!h) return;
    memset(h, 0, sizeof *h);
    if (cfg) h->cfg = *cfg;
    else s2a_duel_cfg_default(&h->cfg);
    s2a_duel_init(&h->duel, &h->cfg, match_id);
    h->match_id = match_id;
    h->rules_gen = rules_gen;
    h->area = area;
    h->venue = venue;
    h->equip_set = equip_set;
    h->tick_hz = tick_hz ? tick_hz : 30;
    h->window_ms = window_ms;
    h->seat = seat;
    h->last_hp[0] = h->last_hp[1] = (uint16_t)h->cfg.hp;
}

void s2a_coop_duel_host_fill_rules(const s2a_coop_duel_host *h, s2a_duel_msg *m) {
    if (!h || !m) return;
    memset(m, 0, sizeof *m);
    m->rules_gen = h->rules_gen;
    m->area = h->area;
    m->venue = h->venue;
    m->equip_set = h->equip_set;
    m->hp = (uint16_t)h->cfg.hp;
    m->dmg = (uint16_t)h->cfg.dmg_light;
    m->time_limit_s = (uint16_t)(h->cfg.round_ms / 1000);
    m->countdown_s = (uint8_t)(h->cfg.countdown_ms / 1000);
    m->wins_needed = (uint8_t)h->cfg.wins_needed;
    m->max_rounds = (uint8_t)h->cfg.max_rounds;
    m->tick_hz = (uint8_t)h->tick_hz;
    m->window_ms = h->window_ms;
}

uint32_t s2a_coop_duel_host_announce_ready(s2a_coop_duel_host *h, s2a_duel_msg *m, uint64_t now_ms) {
    (void)now_ms;
    if (!h) return 0;
    h->ready_gen++;
    h->start_sent = h->start_acked = 0;
    h->score_dirty = 1;
    if (m) {
        memset(m, 0, sizeof *m);
        m->rules_gen = h->rules_gen;
        m->ready_gen = h->ready_gen;
        m->ready = 1;
    }
    return h->ready_gen;
}

int s2a_coop_duel_host_confirm_ready(s2a_coop_duel_host *h, uint32_t ready_gen, uint64_t now_ms, uint32_t *start_tick,
                                     uint32_t *deadline_tick) {
    if (!h || !ready_gen || ready_gen != h->ready_gen) return 0;
    if (h->duel.phase != S2A_DUEL_LOBBY && h->duel.phase != S2A_DUEL_READY) return 0;
    s2a_duel_ready_set(&h->duel, 0, 1, now_ms * 1000000ull);
    s2a_duel_ready_set(&h->duel, 1, 1, now_ms * 1000000ull);
    if (h->duel.phase != S2A_DUEL_COUNTDOWN) return 0;
    uint64_t start_ms = now_ms + (uint64_t)h->cfg.countdown_ms;
    h->start_tick = ms_to_tick(h, start_ms);
    h->deadline_tick = h->start_tick + ms_to_tick(h, (uint64_t)h->cfg.round_ms);
    h->start_sent = 1;
    h->start_acked = 0;
    h->result_id = 0;
    h->end_emitted = h->end_acked = 0;
    h->last_hp[0] = h->last_hp[1] = (uint16_t)h->cfg.hp;
    h->last_wins[0] = h->last_wins[1] = 0;
    h->score_dirty = 1;
    if (start_tick) *start_tick = h->start_tick;
    if (deadline_tick) *deadline_tick = h->deadline_tick;
    return 1;
}

void s2a_coop_duel_host_fill_start(const s2a_coop_duel_host *h, s2a_duel_msg *m) {
    if (!h || !m) return;
    memset(m, 0, sizeof *m);
    m->ready_gen = h->ready_gen;
    m->start_tick = h->start_tick;
    m->deadline_tick = h->deadline_tick;
}

int s2a_coop_duel_host_queue_contact(s2a_coop_duel_host *h, uint8_t attacker, uint8_t target, uint8_t verdict,
                                     uint32_t instance, uint32_t tick, uint64_t now_ms) {
    (void)now_ms;
    if (!h || attacker > 1 || target > 1 || attacker == target || verdict > 2) return 0;
    if (h->duel.phase != S2A_DUEL_FIGHT || h->duel.paused) return 0;
    if (tick < h->start_tick || tick >= h->deadline_tick) return 0;   // 仅 [开始, 截止) 可判分
    if (h->pend_n >= S2A_DUEL_HOST_PEND_MAX) return 0;
    int i = h->pend_n++;
    h->pend[i].attacker = attacker, h->pend[i].target = target, h->pend[i].verdict = verdict;
    h->pend[i].instance = instance, h->pend[i].tick = tick;
    return 1;
}

void s2a_coop_duel_host_commit(s2a_coop_duel_host *h, uint64_t now_ms) {
    if (!h) return;
    h->out_n = 0;
    // 先汇总本 tick 所有接触，再统一应用（同 tick 双杀平局）
    int np = h->pend_n;
    h->pend_n = 0;
    uint64_t now_ns = now_ms * 1000000ull;
    for (int i = 0; i < np; i++) {
        int a = h->pend[i].attacker, t = h->pend[i].target;
        uint16_t before = (uint16_t)(h->duel.hp[t] > 0 ? h->duel.hp[t] : 0);
        int dmg = 0;
        int applied = 0;
        if (h->pend[i].verdict == 2) applied = s2a_duel_contact(&h->duel, a, t, 0, h->pend[i].instance, now_ns, &dmg);
        else if (h->pend[i].verdict == 1)
            applied = s2a_duel_contact(&h->duel, a, t, 1, h->pend[i].instance, now_ns, &dmg);
        else applied = 1;   // 落空：不扣血，只出展示
        if (!applied) continue;   // 重复/过期
        uint16_t after = (uint16_t)(h->duel.hp[t] > 0 ? h->duel.hp[t] : 0);
        s2a_duel_contact_result *r = &h->out[h->out_n++];
        r->verdict_id = ++h->next_verdict_id;
        r->instance = h->pend[i].instance;
        r->attacker = (uint8_t)a, r->target = (uint8_t)t, r->verdict = h->pend[i].verdict;
        r->hp_before = before, r->hp_after = after;
        if (before != after) h->score_dirty = 1;
    }
    s2a_duel_tick(&h->duel, now_ns);
    // 新一局：刷新开始/截止 tick（规则模块在 ROUND_END 后进入 COUNTDOWN）
    if (h->duel.phase == S2A_DUEL_COUNTDOWN && h->duel.round_no > 1 && h->score_dirty) {
        h->start_tick = ms_to_tick(h, now_ms + (uint64_t)h->cfg.countdown_ms);
        h->deadline_tick = h->start_tick + ms_to_tick(h, (uint64_t)h->cfg.round_ms);
    }
    if (h->duel.revision != (uint32_t)h->score_acked_rev) h->score_dirty = 1;
    if (h->duel.phase == S2A_DUEL_MATCH_END && !h->end_emitted) {
        h->end_emitted = 1;
        h->result_id = h->match_id ? (h->match_id ^ 0x9e3779b9u) : 1;
        if (!h->result_id) h->result_id = 1;
        h->score_dirty = 1;
    }
    h->last_hp[0] = (uint16_t)(h->duel.hp[0] > 0 ? h->duel.hp[0] : 0);
    h->last_hp[1] = (uint16_t)(h->duel.hp[1] > 0 ? h->duel.hp[1] : 0);
    h->last_wins[0] = (uint8_t)h->duel.wins[0], h->last_wins[1] = (uint8_t)h->duel.wins[1];
}

void s2a_coop_duel_host_fill_contact(const s2a_coop_duel_host *h, int idx, s2a_duel_msg *m) {
    if (!h || !m || idx < 0 || idx >= h->out_n) return;
    const s2a_duel_contact_result *r = &h->out[idx];
    memset(m, 0, sizeof *m);
    m->verdict_id = r->verdict_id;
    m->instance = r->instance;
    m->attacker = r->attacker, m->target = r->target, m->verdict = r->verdict;
    m->hp_before = r->hp_before, m->hp_after = r->hp_after;
}

void s2a_coop_duel_host_fill_score(const s2a_coop_duel_host *h, s2a_duel_msg *m) {
    if (!h || !m) return;
    memset(m, 0, sizeof *m);
    m->hp_now[0] = h->last_hp[0], m->hp_now[1] = h->last_hp[1];
    m->wins[0] = h->last_wins[0], m->wins[1] = h->last_wins[1];
    m->phase = s2a_duel_wire_phase(h->duel.phase);
    int remain_ms = 0;
    if (h->duel.phase == S2A_DUEL_FIGHT || h->duel.phase == S2A_DUEL_COUNTDOWN) {
        // 由截止 tick 估算剩余 tick（与主机单调时钟无关的近似；实际由调用方按时间填充）
        remain_ms = h->duel.phase == S2A_DUEL_FIGHT ? h->cfg.round_ms : 0;
    }
    m->remain_tick = (uint32_t)((h->duel.phase == S2A_DUEL_FIGHT ? h->cfg.round_ms - remain_ms : 0) * h->tick_hz / 1000);
}

void s2a_coop_duel_host_fill_end(const s2a_coop_duel_host *h, s2a_duel_msg *m) {
    if (!h || !m) return;
    memset(m, 0, sizeof *m);
    m->result_id = h->result_id;
    m->winner = (uint8_t)(h->duel.match_result == 1 ? 0 : h->duel.match_result == 2 ? 1 : 2);
    m->reason = 0;
    m->wins[0] = h->last_wins[0], m->wins[1] = h->last_wins[1];
    m->hp_now[0] = h->last_hp[0], m->hp_now[1] = h->last_hp[1];
}

int s2a_coop_duel_host_on_ack(s2a_coop_duel_host *h, uint8_t acked_type, uint32_t seq, uint32_t applied_rev,
                              uint32_t now_ms) {
    (void)seq;
    if (!h || !s2a_coop_duel_ack_allowed(acked_type)) return 0;
    if (acked_type == S2A_DUEL_MSG_START) {
        h->start_acked = 1;
        return 1;
    }
    if (acked_type == S2A_DUEL_MSG_SCORE) {
        if ((int)applied_rev >= h->score_acked_rev) {
            h->score_acked_rev = (int)applied_rev;
            if ((uint32_t)h->score_acked_rev >= h->duel.revision) h->score_dirty = 0;
        }
        return 1;
    }
    if (acked_type == S2A_DUEL_MSG_END) {
        h->end_acked = 1;
        return 1;
    }
    (void)now_ms;
    return 0;
}
