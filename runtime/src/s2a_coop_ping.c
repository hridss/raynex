// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_ping.h"

#include <string.h>

void s2a_coop_pings_init(s2a_coop_pings *p) {
    if (p) memset(p, 0, sizeof *p);
}

static int find_owner(const s2a_coop_pings *p, uint8_t owner) {
    for (int i = 0; i < S2A_COOP_PING_MAX; i++)
        if (p->m[i].used && p->m[i].owner == owner) return i;
    return -1;
}

int s2a_coop_pings_apply(s2a_coop_pings *p, const s2a_coop_ping *e, uint64_t now_ns) {
    if (!p || !e || !s2a_coop_ping_ok(e)) return 0;
    if (e->what == S2A_COOP_PING_DEL) {
        int k = find_owner(p, e->owner);
        if (k < 0 || p->m[k].id != e->id) return 0;
        memset(&p->m[k], 0, sizeof p->m[k]);
        return 1;
    }
    int k = find_owner(p, e->owner);
    if (k < 0) {
        for (int i = 0; i < S2A_COOP_PING_MAX; i++)
            if (!p->m[i].used) { k = i; break; }
        if (k < 0) return 0;   // 表满：最多 8 名玩家，正常到不了
    }
    s2a_coop_ping_mark *m = &p->m[k];
    memset(m, 0, sizeof *m);
    m->used = 1;
    m->owner = e->owner;
    m->id = e->id;
    m->area = e->area;
    memcpy(m->pos, e->pos, sizeof m->pos);
    m->placed_ns = now_ns;
    m->until_ns = now_ns + (uint64_t)e->secs * 1000000000ull;
    return 1;
}

int s2a_coop_pings_expire(s2a_coop_pings *p, uint64_t now_ns) {
    if (!p) return 0;
    int gone = 0;
    for (int i = 0; i < S2A_COOP_PING_MAX; i++) {
        if (!p->m[i].used) continue;
        if (now_ns >= p->m[i].until_ns) {
            memset(&p->m[i], 0, sizeof p->m[i]);
            gone++;
        }
    }
    return gone;
}

int s2a_coop_pings_count(const s2a_coop_pings *p) {
    if (!p) return 0;
    int n = 0;
    for (int i = 0; i < S2A_COOP_PING_MAX; i++)
        if (p->m[i].used) n++;
    return n;
}

const s2a_coop_ping_mark *s2a_coop_pings_at(const s2a_coop_pings *p, int i) {
    if (!p || i < 0) return NULL;
    for (int k = 0; k < S2A_COOP_PING_MAX; k++) {
        if (!p->m[k].used) continue;
        if (i-- == 0) return &p->m[k];
    }
    return NULL;
}
