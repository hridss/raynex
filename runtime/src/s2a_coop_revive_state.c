// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_revive_state.h"

#include <string.h>

void s2a_coop_down_init(s2a_coop_down *d, int players) {
    if (!d) return;
    memset(d, 0, sizeof *d);
    d->n = players < 1 ? 1 : players > (int)S2A_COOP_DOWN_MAX ? (int)S2A_COOP_DOWN_MAX : players;
}

int s2a_coop_down_apply(s2a_coop_down *d, const s2a_coop_revive *e, uint8_t from, uint64_t now_ms) {
    if (!d || !e || from >= (uint8_t)d->n || !s2a_coop_revive_ok(e)) return 0;
    s2a_coop_down_slot *me = &d->p[from];
    switch (e->what) {
    case S2A_COOP_REVIVE_EV_DOWNED:
        if (me->downed) return 0;   // 已在倒地中：不重启倒计时
        me->downed = 1;
        me->dead = 0;
        me->seconds = e->seconds;
        me->deadline_ms = now_ms + (uint64_t)e->seconds * 1000ull;
        return 1;
    case S2A_COOP_REVIVE_EV_UP:
        if (!me->downed && !me->dead) return 0;
        me->downed = 0;
        me->dead = 0;
        me->seconds = 0;
        me->deadline_ms = 0;
        return 1;
    case S2A_COOP_REVIVE_EV_REVIVE:
        if (e->target >= (uint8_t)d->n) return 0;
        s2a_coop_down_slot *t = &d->p[e->target];
        if (!t->downed && !t->dead) return 0;
        t->downed = 0;
        t->dead = 0;
        t->seconds = 0;
        t->deadline_ms = 0;
        return 1;
    case S2A_COOP_REVIVE_EV_DIE:
        for (int i = 0; i < d->n; i++) {
            d->p[i].downed = 0;
            d->p[i].dead = 1;
            d->p[i].seconds = 0;
            d->p[i].deadline_ms = 0;
        }
        return 1;
    default:
        return 0;
    }
}

int s2a_coop_down_tick(s2a_coop_down *d, uint64_t now_ms) {
    if (!d) return 0;
    int died = 0;
    for (int i = 0; i < d->n; i++) {
        s2a_coop_down_slot *p = &d->p[i];
        if (!p->downed || now_ms < p->deadline_ms) continue;
        p->downed = 0;
        p->dead = 1;
        p->seconds = 0;
        p->deadline_ms = 0;
        died++;
    }
    d->expired += (uint32_t)died;
    return died;
}

int s2a_coop_down_can_revive(const s2a_coop_down *d, uint8_t target) {
    return d && target < (uint8_t)d->n && d->p[target].downed;
}

uint64_t s2a_coop_down_remaining_ms(const s2a_coop_down *d, uint8_t target, uint64_t now_ms) {
    if (!d || target >= (uint8_t)d->n || !d->p[target].downed) return 0;
    return d->p[target].deadline_ms > now_ms ? d->p[target].deadline_ms - now_ms : 0;
}
