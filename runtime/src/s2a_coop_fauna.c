// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_fauna.h"

#include <math.h>
#include <string.h>

#include "s2a_coop_misc_events.h"

int s2a_coop_fauna_ok(const s2a_coop_fauna *f) {
    if (!f || !f->area || f->count > S2A_COOP_FAUNA_MAX) return 0;
    for (int i = 0; i < 7; i++)
        if (f->pad[i]) return 0;
    for (int i = 0; i < 3; i++)
        if (!isfinite(f->center[i]) || fabsf(f->center[i]) > 100000.0f) return 0;
    for (int i = 0; i < S2A_COOP_FAUNA_MAX; i++) {
        const s2a_coop_fauna_animal *a = &f->a[i];
        if (i >= f->count) {
            static const s2a_coop_fauna_animal zero;
            if (memcmp(a, &zero, sizeof zero)) return 0;
            continue;
        }
        if (!a->id || !s2a_coop_fauna_name(a->species) || (a->flags & ~(S2A_COOP_FAUNA_PLACED | S2A_COOP_FAUNA_FLED)))
            return 0;
        float d = 0;
        for (int k = 0; k < 3; k++) {
            if (!isfinite(a->pos[k]) || fabsf(a->pos[k]) > 100000.0f) return 0;
            float delta = a->pos[k] - f->center[k];
            d += delta * delta;
        }
        if (d > S2A_COOP_FAUNA_R * S2A_COOP_FAUNA_R) return 0;
        for (int j = 0; j < i; j++)
            if (f->a[j].id == a->id && f->a[j].flags == a->flags) return 0;
    }
    return 1;
}

int s2a_coop_fauna_parse(const uint8_t *body, size_t n, uint8_t version, s2a_coop_fauna_packet *out) {
    if (!body || !out || n != S2A_COOP_FAUNA_BODY_SIZE) return 0;
    s2a_coop_fauna_packet p;
    memcpy(&p, body, sizeof p);
    if (p.magic != S2A_COOP_FAUNA_MAGIC || p.version != version || p.reserved8 || p.reserved || p.pad) return 0;
    if (!s2a_coop_fauna_ok(&p.f)) return 0;
    *out = p;
    return 1;
}

size_t s2a_coop_fauna_pack(const s2a_coop_fauna_packet *p, uint8_t *out, size_t cap) {
    if (!p || !out || cap < sizeof *p || !s2a_coop_fauna_ok(&p->f)) return 0;
    s2a_coop_fauna_packet q = *p;
    q.magic = S2A_COOP_FAUNA_MAGIC;
    memset(&q.reserved8, 0, 1);
    q.reserved = 0;
    q.pad = 0;
    memcpy(out, &q, sizeof q);
    return sizeof q;
}
