// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_duel.h"

#include <string.h>

void s2a_duel_cfg_default(s2a_duel_cfg *c) {
    if (!c) return;
    c->round_ms = 90000;
    c->hp = 12;
    c->dmg_light = 2;
    c->dmg_guarded = 0;
    c->wins_needed = 2;
    c->max_rounds = 5;
    c->countdown_ms = 3000;
    c->round_break_ms = 1500;
    c->reconnect_grace_ms = 10000;
}

void s2a_duel_init(s2a_duel *d, const s2a_duel_cfg *cfg, uint32_t match_id) {
    if (!d) return;
    memset(d, 0, sizeof *d);
    if (cfg) d->cfg = *cfg;
    else s2a_duel_cfg_default(&d->cfg);
    d->match_id = match_id;
    d->phase = S2A_DUEL_LOBBY;
    d->revision = 1;
}

static int dedup_has(const s2a_duel *d, const s2a_duel_key *k) {
    for (int i = 0; i < d->seen_n && i < S2A_DUEL_MAX_DEDUP; i++) {
        const s2a_duel_key *s = &d->seen[i];
        if (s->match_id == k->match_id && s->round_no == k->round_no && s->attacker == k->attacker &&
            s->target == k->target && s->instance == k->instance)
            return 1;
    }
    return 0;
}

static void dedup_add(s2a_duel *d, const s2a_duel_key *k) {
    int i = d->seen_n < S2A_DUEL_MAX_DEDUP ? d->seen_n++ : d->seen_next;
    d->seen[i] = *k;
    if (d->seen_n >= S2A_DUEL_MAX_DEDUP) d->seen_next = (d->seen_next + 1) % S2A_DUEL_MAX_DEDUP;
}

static void enter_countdown(s2a_duel *d, uint64_t now) {
    d->phase = S2A_DUEL_COUNTDOWN;
    d->phase_ns = now;
    d->paused = 0;
    d->paused_total_ns = 0;
    d->pause_start_ns = 0;
    d->round_result = 0;
}

static void resolve_round(s2a_duel *d, uint64_t now) {
    int r;
    if (d->hp[0] <= 0 && d->hp[1] <= 0) r = 3;
    else if (d->hp[0] <= 0) r = 2;
    else if (d->hp[1] <= 0) r = 1;
    else if (d->hp[0] > d->hp[1]) r = 1;
    else if (d->hp[1] > d->hp[0]) r = 2;
    else r = 3;
    d->round_result = r;
    if (r == 1) d->wins[0]++;
    else if (r == 2) d->wins[1]++;
    d->revision++;
    d->phase_ns = now;
    if (d->wins[0] >= d->cfg.wins_needed || d->wins[1] >= d->cfg.wins_needed || d->round_no >= d->cfg.max_rounds) {
        d->phase = S2A_DUEL_MATCH_END;
        if (d->wins[0] > d->wins[1]) d->match_result = 1;
        else if (d->wins[1] > d->wins[0]) d->match_result = 2;
        else d->match_result = 3;
        d->paused = 0;
    } else {
        d->phase = S2A_DUEL_ROUND_END;
    }
}

void s2a_duel_ready_set(s2a_duel *d, int pid, int ready, uint64_t now) {
    if (!d || pid < 0 || pid > 1) return;
    if (d->phase != S2A_DUEL_LOBBY && d->phase != S2A_DUEL_READY) return;
    d->ready[pid] = ready ? 1 : 0;
    if (d->ready[0] && d->ready[1]) {
        d->phase = S2A_DUEL_READY;
        d->round_no = 1;
        d->hp[0] = d->hp[1] = d->cfg.hp;
        d->wins[0] = d->wins[1] = 0;
        d->match_result = 0;
        d->round_result = 0;
        enter_countdown(d, now);
    } else if (d->phase == S2A_DUEL_READY) {
        d->phase = S2A_DUEL_LOBBY;
    }
}

void s2a_duel_tick(s2a_duel *d, uint64_t now) {
    if (!d) return;
    switch (d->phase) {
    case S2A_DUEL_COUNTDOWN:
        if (d->paused) break;
        if (now >= d->phase_ns && now - d->phase_ns >= (uint64_t)d->cfg.countdown_ms * 1000000ull) {
            d->phase = S2A_DUEL_FIGHT;
            d->phase_ns = d->fight_start_ns = now;
            d->paused_total_ns = 0;
            d->revision++;
        }
        break;
    case S2A_DUEL_FIGHT: {
        if (d->paused) {
            if (d->pause_start_ns && now > d->pause_start_ns &&
                now - d->pause_start_ns >= (uint64_t)d->cfg.reconnect_grace_ms * 1000000ull) {
                d->phase = S2A_DUEL_ABORTED;
                d->aborted_reason = 1;
                d->paused = 0;
                d->revision++;
            }
            break;
        }
        if (d->hp[0] <= 0 || d->hp[1] <= 0) {
            resolve_round(d, now);
            break;
        }
        if (now > d->fight_start_ns && now - d->fight_start_ns - d->paused_total_ns >=
                                          (uint64_t)d->cfg.round_ms * 1000000ull)
            resolve_round(d, now);
        break;
    }
    case S2A_DUEL_ROUND_END:
        if (now >= d->phase_ns && now - d->phase_ns >= (uint64_t)d->cfg.round_break_ms * 1000000ull) {
            d->round_no++;
            d->hp[0] = d->hp[1] = d->cfg.hp;
            d->round_result = 0;
            enter_countdown(d, now);
            d->revision++;
        }
        break;
    default:
        break;
    }
}

int s2a_duel_contact(s2a_duel *d, int attacker, int target, int guarded, uint32_t instance, uint64_t now,
                     int *dmg_out) {
    if (dmg_out) *dmg_out = 0;
    if (!d || attacker < 0 || attacker > 1 || target < 0 || target > 1 || attacker == target) return 0;
    if (d->phase != S2A_DUEL_FIGHT || d->paused) return 0;   // 倒计时/结算/暂停期间的接触无效
    if (now < d->fight_start_ns ||
        now - d->fight_start_ns - d->paused_total_ns >= (uint64_t)d->cfg.round_ms * 1000000ull)
        return 0;
    s2a_duel_key k;
    memset(&k, 0, sizeof k);
    k.match_id = d->match_id;
    k.round_no = (uint32_t)d->round_no;
    k.attacker = (uint8_t)attacker;
    k.target = (uint8_t)target;
    k.instance = instance;
    if (dedup_has(d, &k)) return 0;
    dedup_add(d, &k);
    int dmg = guarded ? d->cfg.dmg_guarded : d->cfg.dmg_light;
    if (dmg < 0) dmg = 0;
    d->hp[target] -= dmg;
    if (d->hp[target] < 0) d->hp[target] = 0;
    d->revision++;
    if (dmg_out) *dmg_out = dmg;
    return 1;
}

void s2a_duel_disconnect(s2a_duel *d, int pid, uint64_t now) {
    if (!d || pid < 0 || pid > 1) return;
    if (d->disconnected[pid]) return;
    d->disconnected[pid] = 1;
    if (!d->paused) {
        d->paused = 1;
        d->pause_start_ns = now;
    }
}

void s2a_duel_reconnect(s2a_duel *d, int pid, uint64_t now) {
    if (!d || pid < 0 || pid > 1 || !d->disconnected[pid]) return;
    d->disconnected[pid] = 0;
    if (d->paused && !d->disconnected[0] && !d->disconnected[1]) {
        if (d->pause_start_ns && now > d->pause_start_ns)
            d->paused_total_ns += now - d->pause_start_ns;
        d->paused = 0;
        d->pause_start_ns = 0;
    }
}

void s2a_duel_abort(s2a_duel *d, uint64_t now, int reason) {
    if (!d) return;
    (void)now;
    d->phase = S2A_DUEL_ABORTED;
    d->aborted_reason = reason ? reason : 2;
    d->paused = 0;
    d->revision++;
}

int s2a_duel_paused_ms(const s2a_duel *d, uint64_t now) {
    if (!d || !d->paused || !d->pause_start_ns || now <= d->pause_start_ns) return 0;
    return (int)((now - d->pause_start_ns) / 1000000ull);
}

int s2a_duel_fight_elapsed_ms(const s2a_duel *d, uint64_t now) {
    if (!d || d->phase != S2A_DUEL_FIGHT) return 0;
    uint64_t paused = d->paused_total_ns;
    if (d->paused && d->pause_start_ns && now > d->pause_start_ns) paused += now - d->pause_start_ns;
    if (now <= d->fight_start_ns + paused) return 0;
    return (int)((now - d->fight_start_ns - paused) / 1000000ull);
}

uint8_t s2a_duel_wire_phase(s2a_duel_phase p) {
    switch (p) {
    case S2A_DUEL_LOBBY: return 0;
    case S2A_DUEL_READY: return 1;
    case S2A_DUEL_COUNTDOWN: return 2;
    case S2A_DUEL_FIGHT: return 3;
    case S2A_DUEL_ROUND_END: return 5;
    case S2A_DUEL_MATCH_END: return 6;
    case S2A_DUEL_ABORTED: return 6;
    default: return 0;
    }
}
