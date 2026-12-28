// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_obj.h"

#include <math.h>
#include <string.h>

int s2a_coop_obj_ok(const s2a_coop_obj *o) {
    if (!o) return 0;
    for (int k = 0; k < 3; k++)
        if (!isfinite(o->pos[k]) || fabsf(o->pos[k]) > 100000.0f || !isfinite(o->vel[k]) || fabsf(o->vel[k]) > 1000.0f)
            return 0;
    if (o->flags & S2A_COOP_OBJ_RAIL) {
        for (int k = 0; k < 4; k++)
            if (!isfinite(o->rot[k]) || fabsf(o->rot[k]) > 100000.0f) return 0;
        return o->rot[2] >= 0.0f && o->rot[2] <= 1.0f && o->hash != 0 && o->pid < S2A_COOP_MAX_PLAYERS;
    }
    float norm2 = 0;
    for (int k = 0; k < 4; k++) {
        if (!isfinite(o->rot[k]) || fabsf(o->rot[k]) > 1.01f) return 0;
        norm2 += o->rot[k] * o->rot[k];
    }
    return norm2 >= 0.5f && norm2 <= 1.5f && o->hash != 0 && o->pid < S2A_COOP_MAX_PLAYERS;
}

int s2a_coop_obj_parse(const uint8_t *body, size_t n, uint8_t version, s2a_coop_obj_packet *out) {
    if (!body || !out || n != S2A_COOP_OBJ_BODY_SIZE) return 0;
    uint32_t magic;
    memcpy(&magic, body, 4);
    if (magic != S2A_COOP_OBJ_MAGIC) return 0;
    if (body[4] != version) return 0;
    if (body[5] > S2A_COOP_OBJ_MAX) return 0;
    memcpy(out, body, sizeof *out);
    return 1;
}

size_t s2a_coop_obj_pack(const s2a_coop_obj_packet *p, uint8_t *out, size_t cap) {
    if (!p || !out || cap < S2A_COOP_OBJ_BODY_SIZE) return 0;
    if (p->count > S2A_COOP_OBJ_MAX) return 0;
    s2a_coop_obj_packet q = *p;
    q.magic = S2A_COOP_OBJ_MAGIC;
    memcpy(out, &q, sizeof q);
    return sizeof q;
}
