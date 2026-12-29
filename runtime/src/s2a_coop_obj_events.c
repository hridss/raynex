// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_obj_events.h"

#include <math.h>
#include <string.h>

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

static s2a_coop_drop_name_fn g_drop_name_fn;
void s2a_coop_obj_events_set_drop_name_validator(s2a_coop_drop_name_fn fn) { g_drop_name_fn = fn; }

static int drop_name_ok(const char *name, size_t cap) {
    if (!name || !*name) return 0;
    if (g_drop_name_fn && !g_drop_name_fn(name, cap)) return 0;
    for (size_t i = 0; i < cap; i++) {
        char ch = name[i];
        if (!ch) return i > 0;
        if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_')) return 0;
    }
    return 0;
}

#define S2A_CODEC(prefix, T, okfn)                                              \
    int prefix##_encode(const T *e, uint8_t *out) {                             \
        if (!e || !out || !okfn(e)) return 0;                                   \
        memcpy(out, e, sizeof *e);                                              \
        return 1;                                                               \
    }                                                                           \
    int prefix##_decode(const uint8_t *in, size_t len, T *out) {                \
        if (!in || !out || len != sizeof(T)) return 0;                          \
        T e;                                                                    \
        memcpy(&e, in, sizeof e);                                               \
        if (!okfn(&e)) return 0;                                                \
        *out = e;                                                               \
        return 1;                                                               \
    }

// ---- DROP 10 ----
int s2a_coop_drop_ok(const s2a_coop_drop *e) {
    if (!e || !(e->id & S2A_COOP_DROP_ID) || e->life < -1 || e->life > 10000000 || e->pad2) return 0;
    if ((e->flags & ~(S2A_COOP_DROP_F_MOVING | S2A_COOP_DROP_F_UPDATE | S2A_COOP_DROP_F_TREE | S2A_COOP_DROP_F_LIVE)) ||
        !zeros(e->pad, sizeof e->pad))
        return 0;
    if ((e->flags & S2A_COOP_DROP_F_LIVE) &&
        (!(e->flags & S2A_COOP_DROP_F_TREE) || (e->flags & S2A_COOP_DROP_F_MOVING)))
        return 0;
    float qlen = 0;
    for (int i = 0; i < 4; i++) {
        if (!isfinite(e->rot[i]) || fabsf(e->rot[i]) > 1.01f) return 0;
        qlen += e->rot[i] * e->rot[i];
    }
    if (qlen > 1e-6f && (qlen < 0.9f || qlen > 1.1f)) return 0;
    if (!pos_ok(e->pos, 100000.0f)) return 0;
    for (int i = 0; i < 3; i++)
        if (!isfinite(e->vel[i]) || fabsf(e->vel[i]) > 60.0f || e->angvel[i] < -32512 || e->angvel[i] > 32512) return 0;
    return drop_name_ok(e->name, sizeof e->name);
}
S2A_CODEC(s2a_coop_drop, s2a_coop_drop, s2a_coop_drop_ok)

// ---- DROP_GONE 11 ----
int s2a_coop_drop_gone_ok(const s2a_coop_drop_gone *e) {
    return e && (e->id & S2A_COOP_DROP_ID) && (e->reason == S2A_COOP_DROP_PICKED || e->reason == S2A_COOP_DROP_VANISHED) &&
           zeros(e->pad, sizeof e->pad);
}
S2A_CODEC(s2a_coop_drop_gone, s2a_coop_drop_gone, s2a_coop_drop_gone_ok)

// ---- ICE 17 ----
int s2a_coop_ice_ok(const s2a_coop_ice *e) {
    if (!e || !(e->id & S2A_COOP_ICE_ID) || !e->area || !zeros(e->pad, sizeof e->pad)) return 0;
    if (e->kind == S2A_COOP_ICE_GONE) return 1;
    if (e->kind != S2A_COOP_ICE_CREATE) return 0;
    for (int r = 0; r < 3; r++) {
        float l = 0;
        for (int k = 0; k < 3; k++) {
            float v = e->m[4 * r + k];
            if (!isfinite(v) || fabsf(v) > 1.01f) return 0;
            l += v * v;
        }
        if (l < 0.9f || l > 1.1f) return 0;
        if (!isfinite(e->m[4 * r + 3]) || fabsf(e->m[4 * r + 3]) > 100000.0f) return 0;
    }
    return 1;
}
S2A_CODEC(s2a_coop_ice, s2a_coop_ice, s2a_coop_ice_ok)

// ---- TREE 18 ----
int s2a_coop_tree_ok(const s2a_coop_tree *e) {
    if (!e || !e->hash || !e->area || e->instant > 1 || !zeros(e->pad, sizeof e->pad)) return 0;
    return pos_ok(e->dir, 1.01f);
}
S2A_CODEC(s2a_coop_tree, s2a_coop_tree, s2a_coop_tree_ok)

// ---- TRUNK 20 ----
int s2a_coop_trunk_ok(const s2a_coop_trunk *e) {
    if (!e || !e->hash || !e->area || !e->gen || (e->flags & ~(S2A_COOP_TRUNK_REST | S2A_COOP_TRUNK_GONE)) || e->pad)
        return 0;
    if (e->flags & S2A_COOP_TRUNK_GONE) return 1;
    if (!pos_ok(e->pos, 100000.0f)) return 0;
    for (int k = 0; k < 3; k++)
        if (!isfinite(e->vel[k]) || fabsf(e->vel[k]) > 50.0f) return 0;
    float qn = 0;
    for (int k = 0; k < 4; k++) {
        if (!isfinite(e->rot[k])) return 0;
        qn += e->rot[k] * e->rot[k];
    }
    return qn > 0.9f && qn < 1.1f;
}
S2A_CODEC(s2a_coop_trunk, s2a_coop_trunk, s2a_coop_trunk_ok)

// ---- TREE_HIT 21 ----
int s2a_coop_tree_hit_ok(const s2a_coop_tree_hit *e) {
    if (!e || !e->hash || !e->area || e->life <= 0 || e->life > S2A_COOP_TREE_LIFE_MAX) return 0;
    return isfinite(e->from[0]) && fabsf(e->from[0]) <= 100000.0f && isfinite(e->from[1]) && fabsf(e->from[1]) <= 100000.0f;
}
S2A_CODEC(s2a_coop_tree_hit, s2a_coop_tree_hit, s2a_coop_tree_hit_ok)

// ---- FIRE 27 ----
int s2a_coop_fire_ok(const s2a_coop_fire *e) {
    if (!e || !e->area || e->on > 1 || (e->flags & ~S2A_COOP_FIRE_BLUE) || !zeros(e->pad, sizeof e->pad)) return 0;
    return pos_ok(e->pos, 100000.0f);
}
S2A_CODEC(s2a_coop_fire, s2a_coop_fire, s2a_coop_fire_ok)

// ---- GRASSFIRE 28 ----
int s2a_coop_grassfire_ok(const s2a_coop_grassfire *e) { return e && e->area && pos_ok(e->pos, 100000.0f); }
S2A_CODEC(s2a_coop_grassfire, s2a_coop_grassfire, s2a_coop_grassfire_ok)

// ---- TREE_LIVE 52 ----
int s2a_coop_tree_live_ok(const s2a_coop_tree_live *e) {
    if (!e || !e->area || !e->n || e->n > S2A_COOP_TREE_LIVE_N || !zeros(e->pad, sizeof e->pad)) return 0;
    for (int i = 0; i < S2A_COOP_TREE_LIVE_N; i++) {
        if (i >= e->n) {
            if (e->e[i].hash || e->e[i].life) return 0;
        } else if (!e->e[i].hash || e->e[i].life < 0 || e->e[i].life > S2A_COOP_TREE_LIFE_MAX) {
            return 0;
        }
    }
    return 1;
}
S2A_CODEC(s2a_coop_tree_live, s2a_coop_tree_live, s2a_coop_tree_live_ok)

// ---- FRUIT 54 ----
int s2a_coop_fruit_ok(const s2a_coop_fruit *e) {
    if (!e || !e->hash || !e->area || !zeros(e->pad, sizeof e->pad)) return 0;
    for (int k = 0; k < 3; k++) {
        if (!isfinite(e->vel[k]) || !isfinite(e->ang[k])) return 0;
        if (e->kind != S2A_COOP_FRUIT_MOVE ? e->vel[k] || e->ang[k] : fabsf(e->vel[k]) > 60.0f || fabsf(e->ang[k]) > 200.0f)
            return 0;
    }
    if (e->kind == S2A_COOP_FRUIT_TAKEN) {
        for (int k = 0; k < 4; k++)
            if (e->rot[k] || (k < 3 && e->pos[k])) return 0;
        return 1;
    }
    if (e->kind != S2A_COOP_FRUIT_REST && e->kind != S2A_COOP_FRUIT_MOVE && e->kind != S2A_COOP_FRUIT_LIVE) return 0;
    if (!pos_ok(e->pos, 100000.0f)) return 0;
    float n = 0;
    for (int k = 0; k < 4; k++) {
        if (!isfinite(e->rot[k])) return 0;
        n += e->rot[k] * e->rot[k];
    }
    return n >= 0.9f && n <= 1.1f;
}
S2A_CODEC(s2a_coop_fruit, s2a_coop_fruit, s2a_coop_fruit_ok)

// ---- EV_OBJ 8（投放物松手 / 碎掉）----
#define S2A_COOP_OBJ_VEL_MAX 25.0f
int s2a_coop_obj_ev_ok(const s2a_coop_obj_ev *e) {
    // pad 只允许 0（普通）或 1（大世界物件破坏）；其它值按非法丢弃。
    if (!e || !e->hash || (e->kind != S2A_COOP_OBJ_RELEASE && e->kind != S2A_COOP_OBJ_GONE) ||
        (e->pad != 0 && e->pad != S2A_COOP_OBJ_FAR_BREAK))
        return 0;
    if (!pos_ok(e->pos, 100000.0f) || !pos_ok(e->vel, S2A_COOP_OBJ_VEL_MAX)) return 0;
    float n = 0;
    for (int k = 0; k < 4; k++) {
        if (!isfinite(e->rot[k])) return 0;
        n += e->rot[k] * e->rot[k];
    }
    return n >= 0.9f && n <= 1.1f;
}
S2A_CODEC(s2a_coop_obj_ev, s2a_coop_obj_ev, s2a_coop_obj_ev_ok)

int s2a_coop_obj_events_check(uint16_t type, const uint8_t *in, size_t len) {
    if (!in) return 0;
    switch (type) {
    case S2A_COOP_EV_OBJ: { s2a_coop_obj_ev e; return s2a_coop_obj_ev_decode(in, len, &e); }
    case S2A_COOP_EV_DROP: { s2a_coop_drop e; return s2a_coop_drop_decode(in, len, &e); }
    case S2A_COOP_EV_DROP_GONE: { s2a_coop_drop_gone e; return s2a_coop_drop_gone_decode(in, len, &e); }
    case S2A_COOP_EV_ICE: { s2a_coop_ice e; return s2a_coop_ice_decode(in, len, &e); }
    case S2A_COOP_EV_TREE: { s2a_coop_tree e; return s2a_coop_tree_decode(in, len, &e); }
    case S2A_COOP_EV_TRUNK: { s2a_coop_trunk e; return s2a_coop_trunk_decode(in, len, &e); }
    case S2A_COOP_EV_TREE_HIT: { s2a_coop_tree_hit e; return s2a_coop_tree_hit_decode(in, len, &e); }
    case S2A_COOP_EV_FIRE: { s2a_coop_fire e; return s2a_coop_fire_decode(in, len, &e); }
    case S2A_COOP_EV_GRASSFIRE: { s2a_coop_grassfire e; return s2a_coop_grassfire_decode(in, len, &e); }
    case S2A_COOP_EV_TREE_LIVE: { s2a_coop_tree_live e; return s2a_coop_tree_live_decode(in, len, &e); }
    case S2A_COOP_EV_FRUIT: { s2a_coop_fruit e; return s2a_coop_fruit_decode(in, len, &e); }
    default: return 0;
    }
}
