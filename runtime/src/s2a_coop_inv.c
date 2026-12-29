// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_inv.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void putf(uint8_t *p, float f) { uint32_t u; memcpy(&u, &f, 4); put32(p, u); }
static float getf(const uint8_t *p) { uint32_t u = get32(p); float f; memcpy(&f, &u, 4); return f; }
static void put64(uint8_t *p, uint64_t v) { put32(p, (uint32_t)v); put32(p + 4, (uint32_t)(v >> 32)); }
static uint64_t get64(const uint8_t *p) { return (uint64_t)get32(p) | ((uint64_t)get32(p + 4) << 32); }

static int name_ok(const char *n, size_t cap) {
    for (size_t i = 0; i < cap; i++) {
        char ch = n[i];
        if (!ch) return i > 0;
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_'))
            return 0;
    }
    return 0;
}

int s2a_coop_sharedinv_ok(const s2a_coop_sharedinv *e) {
    if (!e || e->pad[0] || e->pad[1]) return 0;
    if (e->kind == S2A_COOP_SINV_ITEM || e->kind == S2A_COOP_SINV_ITEM_FLOOR) {
        if (e->orb_delta != 0 || e->val2 != 0) return 0;
        if (e->kind == S2A_COOP_SINV_ITEM) {
            if (e->delta == 0 || e->delta < -999 || e->delta > 999) return 0;
        } else if (e->delta < 1 || e->delta > 999) {
            return 0;
        }
        return name_ok(e->name, sizeof e->name);
    }
    if (e->kind == S2A_COOP_SINV_PROG) {
        if (e->orb_delta < -4 || e->orb_delta > 0) return 0;
        if (e->delta < 12 || e->delta > 120 || (e->delta % 4) != 0) return 0;
        if (e->val2 < 1000 || e->val2 > 3000 || (e->val2 % 200) != 0) return 0;
        return e->name[0] == 0;
    }
    if (e->kind == S2A_COOP_SINV_SYNC_REQ) {
        if (e->orb_delta != 0 || e->val2 != 0 || e->name[0] != 0) return 0;
        return e->delta >= 1 && e->delta <= 7;
    }
    if (e->kind == S2A_COOP_SINV_KOROK_COUNT) {
        if (e->orb_delta != 0 || e->val2 != 0 || e->name[0] != 0) return 0;
        return e->delta >= 0 && e->delta <= 900;
    }
    if (e->kind == S2A_COOP_SINV_RUPEE_DELTA) {
        if (e->orb_delta != 0 || e->val2 != 0 || e->name[0] != 0) return 0;
        return e->delta >= -999 && e->delta <= 999 && e->delta != 0;
    }
    if (e->kind == S2A_COOP_SINV_RUPEE_FLOOR) {
        if (e->orb_delta != 0 || e->val2 != 0 || e->name[0] != 0) return 0;
        return e->delta >= 0 && e->delta <= 999999;
    }
    if (e->kind == S2A_COOP_SINV_POUCH) {
        if (e->orb_delta < -127 || e->orb_delta > 0 || e->name[0] != 0) return 0;
        int32_t bow = e->val2 & 0xff, shield = (e->val2 >> 8) & 0xff;
        return e->delta >= 8 && e->delta <= 20 && bow >= 5 && bow <= 14 && shield >= 4 && shield <= 20 &&
               (e->val2 >> 16) == 0;
    }
    return 0;
}

void s2a_coop_sharedinv_encode(const s2a_coop_sharedinv *e, uint8_t out[S2A_COOP_SHAREDINV_SIZE]) {
    if (!e || !out) return;
    memset(out, 0, S2A_COOP_SHAREDINV_SIZE);
    out[0] = e->kind;
    out[1] = (uint8_t)e->orb_delta;
    put32(out + 4, (uint32_t)e->delta);
    put32(out + 8, (uint32_t)e->val2);
    memcpy(out + 12, e->name, 48);
}

int s2a_coop_sharedinv_decode(const uint8_t *in, size_t len, s2a_coop_sharedinv *out) {
    if (!in || !out || len != S2A_COOP_SHAREDINV_SIZE) return 0;
    s2a_coop_sharedinv e;
    memset(&e, 0, sizeof e);
    e.kind = in[0];
    e.orb_delta = (int8_t)in[1];
    e.pad[0] = in[2], e.pad[1] = in[3];
    e.delta = (int32_t)get32(in + 4);
    e.val2 = (int32_t)get32(in + 8);
    memcpy(e.name, in + 12, 48);
    e.name[47] = 0;
    if (!s2a_coop_sharedinv_ok(&e)) return 0;
    *out = e;
    return 1;
}

static s2a_coop_dish_name_validator g_dish_name_fn;
void s2a_coop_inv_set_dish_name_validator(s2a_coop_dish_name_validator fn) { g_dish_name_fn = fn; }

int s2a_coop_shared_dish_ok(const s2a_coop_shared_dish *e) {
    if (!e || e->kind < S2A_COOP_SDISH_ADD || e->kind > S2A_COOP_SDISH_FLOOR || e->pad[0] || e->pad[1]) return 0;
    if (e->count > 9) return 0;
    if (e->kind != S2A_COOP_SDISH_FLOOR && e->count < 1) return 0;
    const s2a_coop_dish *d = &e->dish;
    const char *end = memchr(d->name, 0, sizeof d->name);
    if (!end || end == d->name) return 0;
    for (const char *p = d->name; p < end; p++) {
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_'))
            return 0;
    }
    if (g_dish_name_fn && !g_dish_name_fn(d->name, sizeof d->name)) return 0;
    return d->hearts >= 0 && d->hearts <= 120 && d->seconds >= 0 && d->seconds <= 1800 && d->price >= 0 &&
           d->price <= 99999 && d->effect >= -1 && d->effect <= 32 && isfinite(d->level) && d->level >= 0 &&
           d->level <= 120 && d->level == truncf(d->level);
}

void s2a_coop_shared_dish_encode(const s2a_coop_shared_dish *e, uint8_t out[S2A_COOP_SHAREDINV_DISH_SIZE]) {
    if (!e || !out) return;
    memset(out, 0, S2A_COOP_SHAREDINV_DISH_SIZE);
    out[0] = e->kind, out[1] = e->count;
    memcpy(out + 4, e->dish.name, 24);
    put32(out + 28, (uint32_t)e->dish.hearts);
    put32(out + 32, (uint32_t)e->dish.seconds);
    put32(out + 36, (uint32_t)e->dish.price);
    put32(out + 40, (uint32_t)e->dish.effect);
    putf(out + 44, e->dish.level);
    for (int i = 0; i < S2A_COOP_DISH_INGREDIENTS; i++) put32(out + 48 + i * 4, e->dish.ingredient[i]);
}

int s2a_coop_shared_dish_decode(const uint8_t *in, size_t len, s2a_coop_shared_dish *out) {
    if (!in || !out || len != S2A_COOP_SHAREDINV_DISH_SIZE) return 0;
    s2a_coop_shared_dish e;
    memset(&e, 0, sizeof e);
    e.kind = in[0], e.count = in[1], e.pad[0] = in[2], e.pad[1] = in[3];
    memcpy(e.dish.name, in + 4, 24);
    e.dish.name[23] = 0;
    e.dish.hearts = (int32_t)get32(in + 28);
    e.dish.seconds = (int32_t)get32(in + 32);
    e.dish.price = (int32_t)get32(in + 36);
    e.dish.effect = (int32_t)get32(in + 40);
    e.dish.level = getf(in + 44);
    for (int i = 0; i < S2A_COOP_DISH_INGREDIENTS; i++) e.dish.ingredient[i] = get32(in + 48 + i * 4);
    if (!s2a_coop_shared_dish_ok(&e)) return 0;
    *out = e;
    return 1;
}

// ---- B5 赠送料理 35 / 36 ----
static int dish_ok(const s2a_coop_dish *d) {
    const char *end = memchr(d->name, 0, sizeof d->name);
    if (!end || end == d->name + 10 || strncmp(d->name, "Item_Cook_", 10)) return 0;
    for (const char *p = d->name + 10; p < end; p++) {
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_'))
            return 0;
    }
    return d->hearts >= 0 && d->hearts <= 120 && d->seconds >= 0 && d->seconds <= 1800 && d->price >= 0 &&
           d->price <= 99999 && d->effect >= -1 && d->effect <= 32 && isfinite(d->level) && d->level >= 0 &&
           d->level <= 120 && d->level == truncf(d->level);
}

int s2a_coop_dish_offer_ok(const s2a_coop_dish_offer *e) {
    if (!e || !e->from || e->from == e->to || !e->id || !e->area || e->pad[0] || e->pad[1]) return 0;
    if (e->from_pid >= 8 || e->to_pid >= 8 || e->from_pid == e->to_pid) return 0;
    return dish_ok(&e->dish);
}

void s2a_coop_dish_offer_encode(const s2a_coop_dish_offer *e, uint8_t out[S2A_COOP_DISH_OFFER_SIZE]) {
    if (!e || !out) return;
    memset(out, 0, S2A_COOP_DISH_OFFER_SIZE);
    put64(out + 0, e->from);
    put64(out + 8, e->to);
    put64(out + 16, e->id);
    put32(out + 24, e->area);
    out[28] = e->from_pid, out[29] = e->to_pid;
    memcpy(out + 32, e->dish.name, 24);
    put32(out + 56, (uint32_t)e->dish.hearts);
    put32(out + 60, (uint32_t)e->dish.seconds);
    put32(out + 64, (uint32_t)e->dish.price);
    put32(out + 68, (uint32_t)e->dish.effect);
    putf(out + 72, e->dish.level);
    for (int i = 0; i < S2A_COOP_DISH_INGREDIENTS; i++) put32(out + 76 + i * 4, e->dish.ingredient[i]);
}

int s2a_coop_dish_offer_decode(const uint8_t *in, size_t len, s2a_coop_dish_offer *out) {
    if (!in || !out || len != S2A_COOP_DISH_OFFER_SIZE) return 0;
    s2a_coop_dish_offer e;
    memset(&e, 0, sizeof e);
    e.from = get64(in + 0);
    e.to = get64(in + 8);
    e.id = get64(in + 16);
    e.area = get32(in + 24);
    e.from_pid = in[28], e.to_pid = in[29], e.pad[0] = in[30], e.pad[1] = in[31];
    memcpy(e.dish.name, in + 32, 24);
    e.dish.name[23] = 0;
    e.dish.hearts = (int32_t)get32(in + 56);
    e.dish.seconds = (int32_t)get32(in + 60);
    e.dish.price = (int32_t)get32(in + 64);
    e.dish.effect = (int32_t)get32(in + 68);
    e.dish.level = getf(in + 72);
    for (int i = 0; i < S2A_COOP_DISH_INGREDIENTS; i++) e.dish.ingredient[i] = get32(in + 76 + i * 4);
    if (!s2a_coop_dish_offer_ok(&e)) return 0;
    *out = e;
    return 1;
}

int s2a_coop_dish_result_ok(const s2a_coop_dish_result *e) {
    return e && e->from && e->to && e->from != e->to && e->id && e->accepted <= 1 && !e->pad[0] && !e->pad[1] &&
           e->from_pid < 8 && e->to_pid < 8 && e->from_pid != e->to_pid;
}

void s2a_coop_dish_result_encode(const s2a_coop_dish_result *e, uint8_t out[S2A_COOP_DISH_RESULT_SIZE]) {
    if (!e || !out) return;
    memset(out, 0, S2A_COOP_DISH_RESULT_SIZE);
    put64(out + 0, e->from);
    put64(out + 8, e->to);
    put64(out + 16, e->id);
    put32(out + 24, e->accepted);
    out[28] = e->from_pid, out[29] = e->to_pid;
}

int s2a_coop_dish_result_decode(const uint8_t *in, size_t len, s2a_coop_dish_result *out) {
    if (!in || !out || len != S2A_COOP_DISH_RESULT_SIZE) return 0;
    s2a_coop_dish_result e;
    memset(&e, 0, sizeof e);
    e.from = get64(in + 0);
    e.to = get64(in + 8);
    e.id = get64(in + 16);
    e.accepted = get32(in + 24);
    e.from_pid = in[28], e.to_pid = in[29], e.pad[0] = in[30], e.pad[1] = in[31];
    if (!s2a_coop_dish_result_ok(&e)) return 0;
    *out = e;
    return 1;
}

int s2a_coop_dish_wants(const s2a_coop_dish_offer *o, uint8_t me_pid, uint64_t my_session, uint64_t giver_session,
                        uint8_t origin_pid, uint64_t last_id, int near, int room) {
    if (!o || !my_session || !o->from || !o->id) return 0;
    if (o->to != my_session || o->to_pid != me_pid) return 0;
    if (o->from_pid != origin_pid || o->from == my_session) return 0;
    if (giver_session && o->from != giver_session) return 0;
    if (last_id && o->id <= last_id) return 0;   // 迟到或重复的老请求
    return near && room;
}

int s2a_coop_dish_result_matches(const s2a_coop_dish_result *r, const s2a_coop_dish_offer *o, uint64_t my_session,
                                 uint8_t me_pid) {
    if (!r || !o || !my_session) return 0;
    if (r->id != o->id || r->to != o->from || r->from != o->to) return 0;
    if (o->to && r->from != o->to) return 0;
    return r->to_pid == o->from_pid && r->from_pid == o->to_pid && o->from_pid == me_pid;
}

int s2a_coop_inv_apply(s2a_coop_inv_slot *slots, int *n, int max, const s2a_coop_sharedinv *e) {    if (!slots || !n || !e || *n < 0 || *n > max) return 0;
    if (!s2a_coop_sharedinv_ok(e)) return 0;
    if (e->kind != S2A_COOP_SINV_ITEM && e->kind != S2A_COOP_SINV_ITEM_FLOOR) return 0;
    int k = -1;
    for (int i = 0; i < *n; i++)
        if (!strcmp(slots[i].name, e->name)) { k = i; break; }
    if (k < 0) {
        if (e->kind == S2A_COOP_SINV_ITEM && e->delta <= 0) return 0;   // 扣减不存在的物品：忽略
        if (*n >= max) return 0;
        k = (*n)++;
        memset(&slots[k], 0, sizeof slots[k]);
        snprintf(slots[k].name, sizeof slots[k].name, "%s", e->name);
        slots[k].count = 0;
    }
    if (e->kind == S2A_COOP_SINV_ITEM) {
        int64_t v = (int64_t)slots[k].count + e->delta;
        slots[k].count = v < 0 ? 0 : (int32_t)v;
    } else if (e->delta > slots[k].count) {
        slots[k].count = e->delta;
    }
    return 1;
}
