// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_roster.h"

#include <stdio.h>
#include <string.h>

void s2a_coop_roster_init(s2a_coop_roster *r, uint64_t host_session) {
    if (!r) return;
    memset(r, 0, sizeof *r);
    r->host_session = host_session ? host_session : 1;
}

int s2a_coop_roster_join(s2a_coop_roster *r, uint8_t id, uint64_t session, const char *name, uint64_t now_ns) {
    if (!r || id >= S2A_COOP_ROSTER_MAX || !session) return 0;
    for (int i = 0; i < S2A_COOP_ROSTER_MAX; i++)
        if (r->p[i].used && r->p[i].id == id) return 0;
    for (int i = 0; i < S2A_COOP_ROSTER_MAX; i++) {
        if (r->p[i].used) continue;
        s2a_coop_roster_player *p = &r->p[i];
        memset(p, 0, sizeof *p);
        p->used = 1;
        p->id = id;
        p->session = session;
        p->joined_ns = now_ns;
        p->last_ns = now_ns;
        if (name) {
            snprintf(p->name, sizeof p->name, "%s", name);
        }
        r->n++;
        return 1;
    }
    return 0;
}

int s2a_coop_roster_leave(s2a_coop_roster *r, uint8_t id) {
    if (!r || id >= S2A_COOP_ROSTER_MAX) return 0;
    for (int i = 0; i < S2A_COOP_ROSTER_MAX; i++) {
        if (!r->p[i].used || r->p[i].id != id) continue;
        memset(&r->p[i], 0, sizeof r->p[i]);
        r->n--;
        return 1;
    }
    return 0;
}

int s2a_coop_roster_update(s2a_coop_roster *r, uint8_t id, uint64_t session, uint32_t area, const float pos[3],
                           int in_world, int downed, uint64_t now_ns) {
    if (!r || id >= S2A_COOP_ROSTER_MAX) return 0;
    for (int i = 0; i < S2A_COOP_ROSTER_MAX; i++) {
        s2a_coop_roster_player *p = &r->p[i];
        if (!p->used || p->id != id || p->session != session) continue;
        p->area = area;
        p->in_world = !!in_world;
        p->downed = !!downed;
        if (pos) memcpy(p->pos, pos, sizeof p->pos);
        p->last_ns = now_ns;
        return 1;
    }
    return 0;
}

int s2a_coop_roster_expire(s2a_coop_roster *r, uint64_t now_ns, uint64_t timeout_ns) {
    if (!r) return 0;
    if (!timeout_ns) timeout_ns = S2A_COOP_ROSTER_TIMEOUT_NS;
    int gone = 0;
    for (int i = 0; i < S2A_COOP_ROSTER_MAX; i++) {
        s2a_coop_roster_player *p = &r->p[i];
        if (!p->used || p->id == 0) continue;
        if (now_ns > p->last_ns && now_ns - p->last_ns > timeout_ns) {
            memset(p, 0, sizeof *p);
            r->n--;
            gone++;
        }
    }
    return gone;
}

int s2a_coop_roster_count(const s2a_coop_roster *r) { return r ? r->n : 0; }

const s2a_coop_roster_player *s2a_coop_roster_find(const s2a_coop_roster *r, uint8_t id) {
    if (!r) return NULL;
    for (int i = 0; i < S2A_COOP_ROSTER_MAX; i++)
        if (r->p[i].used && r->p[i].id == id) return &r->p[i];
    return NULL;
}
