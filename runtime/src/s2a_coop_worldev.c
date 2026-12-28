// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_worldev.h"

#include <math.h>
#include <string.h>

static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void putf(uint8_t *p, float f) { uint32_t u; memcpy(&u, &f, 4); put32(p, u); }
static float getf(const uint8_t *p) { uint32_t u = get32(p); float f; memcpy(&f, &u, 4); return f; }

static int ident_ok(char ch) {
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_';
}

static s2a_coop_name_validator g_gone_fn, g_weapon_fn;
void s2a_coop_worldev_set_name_validators(s2a_coop_name_validator gone_flag, s2a_coop_name_validator weapon_name) {
    g_gone_fn = gone_flag;
    g_weapon_fn = weapon_name;
}

// 定长字符串：NUL 结尾、非空、只含标识符字符，NUL 之后全 0；前缀规则由 Mod 校验器附加。
static int name_ok(const char *s, size_t cap, s2a_coop_name_validator fn) {
    size_t n = 0;
    while (n < cap && s[n]) n++;
    if (n == 0 || n >= cap) return 0;
    for (size_t i = 0; i < n; i++)
        if (!ident_ok(s[i])) return 0;
    for (size_t i = n; i < cap; i++)
        if (s[i]) return 0;
    return !fn || fn(s, cap);
}

int s2a_coop_gone_ok(const s2a_coop_gone *e) { return e && name_ok(e->flag, sizeof e->flag, g_gone_fn); }

int s2a_coop_gone_encode(const s2a_coop_gone *e, uint8_t out[S2A_COOP_GONE_SIZE]) {
    if (!e || !out) return 0;
    memset(out, 0, S2A_COOP_GONE_SIZE);
    memcpy(out, e->flag, sizeof e->flag);
    return 1;
}

int s2a_coop_gone_decode(const uint8_t *in, size_t len, s2a_coop_gone *out) {
    if (!in || !out || len != S2A_COOP_GONE_SIZE) return 0;
    s2a_coop_gone e;
    memset(&e, 0, sizeof e);
    memcpy(e.flag, in, sizeof e.flag);
    if (!s2a_coop_gone_ok(&e)) return 0;
    *out = e;
    return 1;
}

int s2a_coop_enemy_weapon_ok(const s2a_coop_enemy_weapon *e) {
    if (!e || !e->hash || e->slot >= 2 || e->pad[0] || e->pad[1] || e->pad[2]) return 0;
    if (!name_ok(e->name, sizeof e->name, g_weapon_fn)) return e->name[0] == 0 && e->taken == 0;
    return 1;
}

int s2a_coop_enemy_weapon_encode(const s2a_coop_enemy_weapon *e, uint8_t out[S2A_COOP_ENEMY_WEAPON_SIZE]) {
    if (!e || !out) return 0;
    memset(out, 0, S2A_COOP_ENEMY_WEAPON_SIZE);
    put32(out + 0, e->hash);
    out[4] = e->slot;
    memcpy(out + 8, e->name, sizeof e->name);
    put32(out + 40, e->taken);
    return 1;
}

int s2a_coop_enemy_weapon_decode(const uint8_t *in, size_t len, s2a_coop_enemy_weapon *out) {
    if (!in || !out || len != S2A_COOP_ENEMY_WEAPON_SIZE) return 0;
    s2a_coop_enemy_weapon e;
    memset(&e, 0, sizeof e);
    e.hash = get32(in + 0);
    e.slot = in[4];
    e.pad[0] = in[5], e.pad[1] = in[6], e.pad[2] = in[7];
    memcpy(e.name, in + 8, sizeof e.name);
    e.taken = get32(in + 40);
    if (!s2a_coop_enemy_weapon_ok(&e)) return 0;
    *out = e;
    return 1;
}

int s2a_coop_enemy_weapon_rest_ok(const s2a_coop_enemy_weapon_rest *e) {
    if (!e || !e->hash || e->slot != 0 || e->held > 1 || e->pad[0] || e->pad[1]) return 0;
    if (!name_ok(e->name, sizeof e->name, g_weapon_fn)) return 0;
    float q2 = 0.0f;
    for (int i = 0; i < 3; i++) {
        if (!isfinite(e->pos[i]) || fabsf(e->pos[i]) >= 100000.0f || (e->held && e->pos[i] != 0.0f)) return 0;
    }
    for (int i = 0; i < 4; i++) {
        if (!isfinite(e->rot[i]) || (e->held && e->rot[i] != 0.0f)) return 0;
        q2 += e->rot[i] * e->rot[i];
    }
    return e->held || (q2 >= 0.81f && q2 <= 1.21f);
}

int s2a_coop_enemy_weapon_rest_encode(const s2a_coop_enemy_weapon_rest *e,
                                      uint8_t out[S2A_COOP_ENEMY_WEAPON_REST_SIZE]) {
    if (!e || !out) return 0;
    memset(out, 0, S2A_COOP_ENEMY_WEAPON_REST_SIZE);
    put32(out + 0, e->hash);
    out[4] = e->slot;
    out[5] = e->held;
    memcpy(out + 8, e->name, sizeof e->name);
    for (int i = 0; i < 3; i++) putf(out + 40 + (size_t)i * 4, e->pos[i]);
    for (int i = 0; i < 4; i++) putf(out + 52 + (size_t)i * 4, e->rot[i]);
    return 1;
}

int s2a_coop_enemy_weapon_rest_decode(const uint8_t *in, size_t len, s2a_coop_enemy_weapon_rest *out) {
    if (!in || !out || len != S2A_COOP_ENEMY_WEAPON_REST_SIZE) return 0;
    s2a_coop_enemy_weapon_rest e;
    memset(&e, 0, sizeof e);
    e.hash = get32(in + 0);
    e.slot = in[4];
    e.held = in[5];
    e.pad[0] = in[6], e.pad[1] = in[7];
    memcpy(e.name, in + 8, sizeof e.name);
    for (int i = 0; i < 3; i++) e.pos[i] = getf(in + 40 + (size_t)i * 4);
    for (int i = 0; i < 4; i++) e.rot[i] = getf(in + 52 + (size_t)i * 4);
    if (!s2a_coop_enemy_weapon_rest_ok(&e)) return 0;
    *out = e;
    return 1;
}

void s2a_coop_gone_set_init(s2a_coop_gone_set *s, uint32_t gen) {
    if (!s) return;
    memset(s, 0, sizeof *s);
    s->gen = gen;
}

void s2a_coop_gone_set_generation(s2a_coop_gone_set *s, uint32_t gen) {
    if (!s || s->gen == gen) return;
    memset(s, 0, sizeof *s);
    s->gen = gen;
}

int s2a_coop_gone_set_has(const s2a_coop_gone_set *s, const char *flag) {
    if (!s || !flag) return 0;
    for (int i = 0; i < s->n; i++)
        if (!strcmp(s->flag[i], flag)) return 1;
    return 0;
}

int s2a_coop_gone_set_apply(s2a_coop_gone_set *s, uint32_t gen, const s2a_coop_gone *e) {
    if (!s || !e || s->gen != gen || gen == 0 || !s2a_coop_gone_ok(e)) return 0;
    if (s2a_coop_gone_set_has(s, e->flag)) return 0;
    if (s->n >= S2A_COOP_GONE_MAX) return 0;
    memcpy(s->flag[s->n], e->flag, sizeof e->flag);
    s->n++;
    return 1;
}

void s2a_coop_weapon_state_init(s2a_coop_weapon_state *s, uint32_t gen) {
    if (!s) return;
    memset(s, 0, sizeof *s);
    s->gen = gen;
}

void s2a_coop_weapon_state_generation(s2a_coop_weapon_state *s, uint32_t gen) {
    if (!s || s->gen == gen) return;
    memset(s, 0, sizeof *s);
    s->gen = gen;
}

const s2a_coop_enemy_weapon_slot *s2a_coop_weapon_state_find(const s2a_coop_weapon_state *s, uint32_t hash) {
    if (!s || !hash) return NULL;
    for (int i = 0; i < s->n; i++)
        if (s->e[i].hash == hash) return &s->e[i];
    return NULL;
}

int s2a_coop_weapon_state_apply_weapon(s2a_coop_weapon_state *s, uint32_t gen,
                                       const s2a_coop_enemy_weapon *e) {
    if (!s || !e || s->gen != gen || gen == 0 || !s2a_coop_enemy_weapon_ok(e)) return 0;
    s2a_coop_enemy_weapon_slot *slot = NULL;
    for (int i = 0; i < s->n; i++)
        if (s->e[i].hash == e->hash) { slot = &s->e[i]; break; }
    if (!slot) {
        if (s->n >= S2A_COOP_ENEMY_WEAPON_MAX) return 0;
        slot = &s->e[s->n++];
        memset(slot, 0, sizeof *slot);
        slot->hash = e->hash;
    }
    memset(slot->name[e->slot], 0, sizeof slot->name[e->slot]);
    memcpy(slot->name[e->slot], e->name, sizeof e->name);
    slot->taken[e->slot] = e->taken;
    if (e->slot == 0) {
        slot->loose = 0;
        memset(slot->loose_pos, 0, sizeof slot->loose_pos);
        memset(slot->loose_rot, 0, sizeof slot->loose_rot);
    }
    return 1;
}

int s2a_coop_weapon_state_apply_rest(s2a_coop_weapon_state *s, uint32_t gen,
                                     const s2a_coop_enemy_weapon_rest *e) {
    if (!s || !e || s->gen != gen || gen == 0 || !s2a_coop_enemy_weapon_rest_ok(e)) return 0;
    s2a_coop_enemy_weapon_slot *slot = NULL;
    for (int i = 0; i < s->n; i++)
        if (s->e[i].hash == e->hash) { slot = &s->e[i]; break; }
    if (!slot || strcmp(slot->name[0], e->name) != 0) return 0;
    if (e->held) {
        slot->loose = 0;
        memset(slot->loose_pos, 0, sizeof slot->loose_pos);
        memset(slot->loose_rot, 0, sizeof slot->loose_rot);
    } else {
        slot->loose = 1;
        memcpy(slot->loose_pos, e->pos, sizeof slot->loose_pos);
        memcpy(slot->loose_rot, e->rot, sizeof slot->loose_rot);
    }
    return 1;
}
