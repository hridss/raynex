// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_progev.h"

#include <math.h>
#include <string.h>

static int text_ok(const char *s, size_t cap) {
    size_t i = 0;
    for (; i < cap && s[i]; i++)
        if ((unsigned char)s[i] < 0x21 || (unsigned char)s[i] > 0x7e) return 0;
    return i > 0 && i < cap;
}

static int pos_ok(const float p[3], float lim) {
    for (int i = 0; i < 3; i++)
        if (!isfinite(p[i]) || fabsf(p[i]) > lim) return 0;
    return 1;
}

static int zeros(const uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (p[i]) return 0;
    return 1;
}

#define S2A_CODEC(prefix, T, okfn)                                                          \
    int prefix##_encode(const T *e, uint8_t *out) {                                         \
        if (!e || !out || !okfn(e)) return 0;                                               \
        memcpy(out, e, sizeof *e);                                                          \
        return 1;                                                                           \
    }                                                                                       \
    int prefix##_decode(const uint8_t *in, size_t len, T *out) {                            \
        if (!in || !out || len != sizeof(T)) return 0;                                      \
        T e;                                                                                \
        memcpy(&e, in, sizeof e);                                                           \
        if (!okfn(&e)) return 0;                                                            \
        *out = e;                                                                           \
        return 1;                                                                           \
    }

// ---- GATE_RIDE 3 / GATE_LEAVE 4 ----
int s2a_coop_gate_ride_ok(const s2a_coop_gate_ride *e) {
    return e && pos_ok(e->pos, 100000.0f) && text_ok(e->event, sizeof e->event);
}
S2A_CODEC(s2a_coop_gate_ride, s2a_coop_gate_ride, s2a_coop_gate_ride_ok)

int s2a_coop_gate_leave_ok(const s2a_coop_gate_leave *e) {
    return e && e->area && text_ok(e->name, sizeof e->name);
}
S2A_CODEC(s2a_coop_gate_leave, s2a_coop_gate_leave, s2a_coop_gate_leave_ok)

// ---- SWITCH 5 / SWITCH_HIT 6 ----
int s2a_coop_switch_ok(const s2a_coop_switch *e) {
    return e && e->hash && e->area && e->on <= 1 && zeros(e->pad, sizeof e->pad);
}
S2A_CODEC(s2a_coop_switch, s2a_coop_switch, s2a_coop_switch_ok)

// ---- STORY 7 / STORY_ACK 13 / STORYREQ 51 ----
int s2a_coop_story_ok(const s2a_coop_story *e) {
    return e && text_ok(e->flow, sizeof e->flow) && text_ok(e->entry, sizeof e->entry) &&
           pos_ok(e->pos, 100000.0f) && e->area;
}
S2A_CODEC(s2a_coop_story, s2a_coop_story, s2a_coop_story_ok)

int s2a_coop_story_ack_ok(const s2a_coop_story_ack *e) {
    return e && text_ok(e->flow, sizeof e->flow) && text_ok(e->entry, sizeof e->entry) && e->started <= 1;
}
S2A_CODEC(s2a_coop_story_ack, s2a_coop_story_ack, s2a_coop_story_ack_ok)

int s2a_coop_story_req_ok(const s2a_coop_story_req *e) {
    if (!e || !text_ok(e->flow, sizeof e->flow)) return 0;
    for (int i = 0; i < 12; i++)
        if (!isfinite(e->m[i]) || fabsf(e->m[i]) > 100000.0f) return 0;
    for (int r = 0; r < 3; r++) {
        const float *w = e->m + r * 4;
        float l = w[0] * w[0] + w[1] * w[1] + w[2] * w[2];
        if (l < 0.9f || l > 1.1f) return 0;
    }
    return 1;
}
S2A_CODEC(s2a_coop_story_req, s2a_coop_story_req, s2a_coop_story_req_ok)

// ---- BEAST_ROT 12 ----
int s2a_coop_beast_rot_ok(const s2a_coop_beast_rot *e) {
    return e && e->hash && e->area && isfinite(e->angle) && fabsf(e->angle) <= 6.3f;
}
S2A_CODEC(s2a_coop_beast_rot, s2a_coop_beast_rot, s2a_coop_beast_rot_ok)

// ---- GYRO 15 ----
int s2a_coop_gyro_ok(const s2a_coop_gyro *e) {
    if (!e || !e->hash || !e->area || (e->flags & ~S2A_COOP_GYRO_DRIVING) || e->pad) return 0;
    for (int r = 0; r < 3; r++) {
        float l = 0;
        for (int k = 0; k < 3; k++) {
            float v = e->rot[3 * r + k];
            if (!isfinite(v) || fabsf(v) > 1.01f) return 0;
            l += v * v;
        }
        if (l < 0.9f || l > 1.1f) return 0;
    }
    return 1;
}
S2A_CODEC(s2a_coop_gyro, s2a_coop_gyro, s2a_coop_gyro_ok)

// ---- CHEST_SHUT 23 ----
int s2a_coop_chest_shut_ok(const s2a_coop_chest_shut *e) {
    return e && e->hash && e->area && !e->flags && pos_ok(e->pos, 100000.0f);
}
S2A_CODEC(s2a_coop_chest_shut, s2a_coop_chest_shut, s2a_coop_chest_shut_ok)

// ---- WATERPUZ 29 ----
int s2a_coop_waterpuz_ok(const s2a_coop_waterpuz *e) {
    if (!e || !e->hash || !e->area || e->kind < S2A_COOP_WP_WHEEL || e->kind > S2A_COOP_WP_TIMELAG ||
        (e->flags & ~S2A_COOP_WP_FLAGS))
        return 0;
    for (int k = 0; k < 3; k++)
        if (!isfinite(e->pos[k]) || fabsf(e->pos[k]) > 100000.0f || !isfinite(e->val[k])) return 0;
    for (int k = 0; k < 4; k++)
        if (!isfinite(e->rot[k]) || fabsf(e->rot[k]) > 1.01f) return 0;
    if (e->kind == S2A_COOP_WP_WHEEL) {
        float qn = 0;
        for (int k = 0; k < 4; k++) qn += e->rot[k] * e->rot[k];
        if (qn < 0.9f || qn > 1.1f) return 0;
        for (int k = 0; k < 3; k++)
            if (fabsf(e->val[k]) > 50.0f) return 0;
        return 1;
    }
    if (e->rot[0] != 0.0f || e->rot[1] != 0.0f || e->rot[2] != 0.0f || e->rot[3] != 1.0f) return 0;
    if (e->kind == S2A_COOP_WP_WATER)
        return e->pos[0] == 0.0f && e->pos[2] == 0.0f && fabsf(e->val[0]) <= 100000.0f && e->val[1] >= 0.0f &&
               e->val[1] <= 100.0f && e->val[2] == 0.0f;
    return e->pos[0] == 0.0f && e->pos[1] == 0.0f && e->pos[2] == 0.0f && e->val[0] >= 0.0f && e->val[0] <= 10000.0f &&
           e->val[1] > 0.0f && e->val[1] <= 10000.0f && e->val[2] == 0.0f;
}
S2A_CODEC(s2a_coop_waterpuz, s2a_coop_waterpuz, s2a_coop_waterpuz_ok)

// ---- SHRINE_RIDE 37 / SHRINE_DOOR 38 ----
int s2a_coop_shrine_ride_ok(const s2a_coop_shrine_ride *e) { return e && e->hash && pos_ok(e->pos, 10000.0f); }
S2A_CODEC(s2a_coop_shrine_ride, s2a_coop_shrine_ride, s2a_coop_shrine_ride_ok)

int s2a_coop_shrine_door_ok(const s2a_coop_shrine_door *e) {
    return e && (e->dungeon <= S2A_COOP_SHRINE_MAX || e->dungeon == S2A_COOP_SHRINE_DOOR_SCENE) && pos_ok(e->pos, 10000.0f);
}
S2A_CODEC(s2a_coop_shrine_door, s2a_coop_shrine_door, s2a_coop_shrine_door_ok)

// ---- KOROK 43 ----
int s2a_coop_korok_ok(const s2a_coop_korok *e) {
    return e && e->hashid && e->area && e->kind == S2A_COOP_KOROK_APPEAR && zeros(e->pad, sizeof e->pad) &&
           pos_ok(e->pos, 10000.0f);
}
S2A_CODEC(s2a_coop_korok, s2a_coop_korok, s2a_coop_korok_ok)

// ---- MAPMARK 34 ----
int s2a_coop_mapmark_ok(const s2a_coop_mapmark *e) {
    if (!e || (e->what != S2A_COOP_MAPMARK_ADD && e->what != S2A_COOP_MAPMARK_DEL) || !zeros(e->pad, sizeof e->pad))
        return 0;
    if (!((e->no >= 27 && e->no <= 35) || (e->no >= 37 && e->no <= 41))) return 0;
    return pos_ok(e->pos, 10000.0f);
}
S2A_CODEC(s2a_coop_mapmark, s2a_coop_mapmark, s2a_coop_mapmark_ok)

// ---- PING 50 ----
int s2a_coop_ping_ok(const s2a_coop_ping *e) {
    if (!e || e->owner >= S2A_COOP_MAX_PLAYERS || !e->id || !e->area || !zeros(e->pad, sizeof e->pad)) return 0;
    if (e->what == S2A_COOP_PING_DEL)
        return e->secs == 0 && e->pos[0] == 0.0f && e->pos[1] == 0.0f && e->pos[2] == 0.0f;
    if (e->what != S2A_COOP_PING_ADD || e->secs < 1 || e->secs > 600) return 0;
    return pos_ok(e->pos, 10000.0f);
}
S2A_CODEC(s2a_coop_ping, s2a_coop_ping, s2a_coop_ping_ok)

// ---- BEAST_WP 56 ----
int s2a_coop_beast_wp_ok(const s2a_coop_beast_wp *e) {
    return e && e->hash && !(e->active & ~S2A_COOP_BEAST_WP_MASK) && !(e->alive & ~S2A_COOP_BEAST_WP_MASK) && e->eye <= 1 &&
           zeros(e->pad, sizeof e->pad);
}
S2A_CODEC(s2a_coop_beast_wp, s2a_coop_beast_wp, s2a_coop_beast_wp_ok)

int s2a_coop_progev_check(uint16_t type, const uint8_t *in, size_t len) {
    if (!in) return 0;
    switch (type) {
    case S2A_COOP_EV_GATE_RIDE: { s2a_coop_gate_ride e; return s2a_coop_gate_ride_decode(in, len, &e); }
    case S2A_COOP_EV_GATE_LEAVE: { s2a_coop_gate_leave e; return s2a_coop_gate_leave_decode(in, len, &e); }
    case S2A_COOP_EV_SWITCH:
    case S2A_COOP_EV_SWITCH_HIT: { s2a_coop_switch e; return s2a_coop_switch_decode(in, len, &e); }
    case S2A_COOP_EV_STORY: { s2a_coop_story e; return s2a_coop_story_decode(in, len, &e); }
    case S2A_COOP_EV_STORY_ACK: { s2a_coop_story_ack e; return s2a_coop_story_ack_decode(in, len, &e); }
    case S2A_COOP_EV_STORYREQ: { s2a_coop_story_req e; return s2a_coop_story_req_decode(in, len, &e); }
    case S2A_COOP_EV_BEAST_ROT: { s2a_coop_beast_rot e; return s2a_coop_beast_rot_decode(in, len, &e); }
    case S2A_COOP_EV_GYRO: { s2a_coop_gyro e; return s2a_coop_gyro_decode(in, len, &e); }
    case S2A_COOP_EV_CHEST_SHUT: { s2a_coop_chest_shut e; return s2a_coop_chest_shut_decode(in, len, &e); }
    case S2A_COOP_EV_WATERPUZ: { s2a_coop_waterpuz e; return s2a_coop_waterpuz_decode(in, len, &e); }
    case S2A_COOP_EV_SHRINE_RIDE: { s2a_coop_shrine_ride e; return s2a_coop_shrine_ride_decode(in, len, &e); }
    case S2A_COOP_EV_SHRINE_DOOR: { s2a_coop_shrine_door e; return s2a_coop_shrine_door_decode(in, len, &e); }
    case S2A_COOP_EV_KOROK: { s2a_coop_korok e; return s2a_coop_korok_decode(in, len, &e); }
    case S2A_COOP_EV_MAPMARK: { s2a_coop_mapmark e; return s2a_coop_mapmark_decode(in, len, &e); }
    case S2A_COOP_EV_PING: { s2a_coop_ping e; return s2a_coop_ping_decode(in, len, &e); }
    case S2A_COOP_EV_BEAST_WP: { s2a_coop_beast_wp e; return s2a_coop_beast_wp_decode(in, len, &e); }
    default: return 0;
    }
}
