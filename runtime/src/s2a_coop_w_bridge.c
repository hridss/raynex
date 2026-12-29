// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_w_bridge.h"

#include <stdio.h>
#include <string.h>

static int emit(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, uint16_t type, const uint8_t *data, int len) {
    if (!send || !data || len <= 0) {
        if (s) s->failed++;
        return 0;
    }
    if (!send(type, data, len)) {
        if (s) s->failed++;
        return 0;
    }
    if (s) s->sent++;
    return 1;
}

void s2a_coop_w_sender_init(s2a_coop_w_sender *s, uint32_t gen) {
    if (!s) return;
    memset(s, 0, sizeof *s);
    s->gen = gen;
    s->ready = 1;
}

void s2a_coop_w_sender_generation(s2a_coop_w_sender *s, uint32_t gen) {
    if (!s || (s->ready && s->gen == gen)) return;
    uint32_t sent = s->sent, suppressed = s->suppressed, failed = s->failed;
    memset(s, 0, sizeof *s);
    s->gen = gen;
    s->ready = 1;
    s->sent = sent, s->suppressed = suppressed, s->failed = failed;
}

// 键 (hash, area) 的开关状态：变化才发送。
static int pair_update(s2a_coop_w_pair *tab, int *n, int max, uint32_t hash, uint32_t area, uint8_t on, int *is_new) {
    if (is_new) *is_new = 0;
    for (int i = 0; i < *n; i++) {
        if (tab[i].hash == hash && tab[i].area == area) {
            if (tab[i].on == on) return 0;
            tab[i].on = on;
            is_new = 0;
            return 1;
        }
    }
    int k = *n < max ? (*n)++ : (max - 1);
    if (*n > max) *n = max;
    // 表满：覆盖最后一项（有界，不增长）
    k = k < 0 ? 0 : k;
    tab[k].hash = hash, tab[k].area = area, tab[k].on = on;
    if (is_new) *is_new = 1;
    return 1;
}

static int send_switch_like(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, s2a_coop_w_pair *tab, int *n, uint16_t type,
                            uint32_t hash, uint32_t area, int on) {
    if (!s || !send || !area || !hash) return 0;
    int is_new = 0;
    if (!pair_update(tab, n, S2A_COOP_W_SW_MAX, hash, area, (uint8_t)(on ? 1 : 0), &is_new)) {
        s->suppressed++;
        return 0;
    }
    s2a_coop_switch e;
    memset(&e, 0, sizeof e);
    e.hash = hash, e.area = area, e.on = (uint8_t)(on ? 1 : 0);
    uint8_t buf[12];
    if (!s2a_coop_switch_ok(&e) || !s2a_coop_switch_encode(&e, buf)) {
        s->failed++;
        return 0;
    }
    return emit(s, send, type, buf, 12);
}

int s2a_coop_w_send_switch(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, uint32_t hash, uint32_t area, int on) {
    return s ? send_switch_like(s, send, s->sw, &s->sw_n, S2A_COOP_EV_SWITCH, hash, area, on) : 0;
}

int s2a_coop_w_send_switch_hit(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, uint32_t hash, uint32_t area, int on) {
    return s ? send_switch_like(s, send, s->swh, &s->swh_n, S2A_COOP_EV_SWITCH_HIT, hash, area, on) : 0;
}

int s2a_coop_w_send_story(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, const char *flow, const char *entry,
                          const float pos[3], uint32_t area) {
    if (!s || !send || !flow || !entry || !pos) return 0;
    char key[96];
    snprintf(key, sizeof key, "%s|%s", flow, entry);
    for (int i = 0; i < s->story_n; i++) {
        if (!strcmp(s->story[i], key)) {
            s->suppressed++;
            return 0;
        }
    }
    int k = s->story_n < S2A_COOP_W_STORY_MAX ? s->story_n++ : s->story_next;
    if (k >= 0 && k < S2A_COOP_W_STORY_MAX) {
        snprintf(s->story[k], sizeof s->story[k], "%s", key);
        if (s->story_n >= S2A_COOP_W_STORY_MAX) s->story_next = (s->story_next + 1) % S2A_COOP_W_STORY_MAX;
    }
    s2a_coop_story e;
    memset(&e, 0, sizeof e);
    snprintf(e.flow, sizeof e.flow, "%s", flow);
    snprintf(e.entry, sizeof e.entry, "%s", entry);
    memcpy(e.pos, pos, sizeof e.pos);
    e.area = area;
    uint8_t buf[112];
    if (!s2a_coop_story_ok(&e) || !s2a_coop_story_encode(&e, buf)) {
        s->failed++;
        return 0;
    }
    return emit(s, send, S2A_COOP_EV_STORY, buf, 112);
}

int s2a_coop_w_send_story_req(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, const char *flow, const float m[12]) {
    if (!s || !send || !flow || !*flow || !m) return 0;
    s2a_coop_story_req q;
    memset(&q, 0, sizeof q);
    snprintf(q.flow, sizeof q.flow, "%s", flow);
    memcpy(q.m, m, sizeof q.m);
    uint8_t buf[96];
    if (!s2a_coop_story_req_ok(&q) || !s2a_coop_story_req_encode(&q, buf)) {
        s->failed++;
        return 0;
    }
    return emit(s, send, S2A_COOP_EV_STORYREQ, buf, 96);
}

int s2a_coop_w_send_story_ack(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, const char *flow, const char *entry,
                              int started) {
    if (!s || !send || !flow || !entry) return 0;
    s2a_coop_story_ack a;
    memset(&a, 0, sizeof a);
    snprintf(a.flow, sizeof a.flow, "%s", flow);
    snprintf(a.entry, sizeof a.entry, "%s", entry);
    a.started = started ? 1u : 0u;
    uint8_t buf[100];
    if (!s2a_coop_story_ack_ok(&a) || !s2a_coop_story_ack_encode(&a, buf)) {
        s->failed++;
        return 0;
    }
    return emit(s, send, S2A_COOP_EV_STORY_ACK, buf, 100);
}

int s2a_coop_w_send_chest_shut(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, uint32_t hash, uint32_t area,
                               const float pos[3], uint32_t flags) {    if (!s || !send || !hash || !area || !pos) return 0;
    for (int i = 0; i < s->chest_n; i++)
        if (s->chest[i].hash == hash && s->chest[i].area == area) {
            s->suppressed++;
            return 0;
        }
    int k = s->chest_n < S2A_COOP_W_CHEST_MAX ? s->chest_n++ : S2A_COOP_W_CHEST_MAX - 1;
    s->chest[k].hash = hash, s->chest[k].area = area, s->chest[k].on = (uint8_t)(flags ? 1 : 0);
    s2a_coop_chest_shut e;
    memset(&e, 0, sizeof e);
    e.hash = hash, e.area = area, e.flags = flags;
    memcpy(e.pos, pos, sizeof e.pos);
    uint8_t buf[24];
    if (!s2a_coop_chest_shut_ok(&e) || !s2a_coop_chest_shut_encode(&e, buf)) {
        s->failed++;
        return 0;
    }
    return emit(s, send, S2A_COOP_EV_CHEST_SHUT, buf, 24);
}

int s2a_coop_w_send_gate_ride(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, const float pos[3], const char *event) {
    if (!send || !pos || !event) return 0;
    s2a_coop_gate_ride e;
    memset(&e, 0, sizeof e);
    memcpy(e.pos, pos, sizeof e.pos);
    snprintf(e.event, sizeof e.event, "%s", event);
    uint8_t buf[44];
    if (!s2a_coop_gate_ride_ok(&e) || !s2a_coop_gate_ride_encode(&e, buf)) {
        if (s) s->failed++;
        return 0;
    }
    return emit(s, send, S2A_COOP_EV_GATE_RIDE, buf, 44);
}

int s2a_coop_w_send_gate_leave(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, uint32_t area, const char *name) {
    if (!send || !area || !name) return 0;
    s2a_coop_gate_leave e;
    memset(&e, 0, sizeof e);
    e.area = area;
    snprintf(e.name, sizeof e.name, "%s", name);
    uint8_t buf[68];
    if (!s2a_coop_gate_leave_ok(&e) || !s2a_coop_gate_leave_encode(&e, buf)) {
        if (s) s->failed++;
        return 0;
    }
    return emit(s, send, S2A_COOP_EV_GATE_LEAVE, buf, 68);
}

int s2a_coop_w_send_tree(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, uint32_t hash, uint32_t area,
                         const float dir[3], int instant) {
    if (!s || !send || !hash || !area || !dir) return 0;
    for (int i = 0; i < s->tree_n; i++)
        if (s->tree[i] == hash) {
            s->suppressed++;
            return 0;
        }
    int k = s->tree_n < S2A_COOP_W_SW_MAX ? s->tree_n++ : S2A_COOP_W_SW_MAX - 1;
    s->tree[k] = hash;
    s2a_coop_tree e;
    memset(&e, 0, sizeof e);
    e.hash = hash, e.area = area, e.instant = (uint8_t)(instant ? 1 : 0);
    memcpy(e.dir, dir, sizeof e.dir);
    uint8_t buf[24];
    if (!s2a_coop_tree_ok(&e) || !s2a_coop_tree_encode(&e, buf)) {
        s->failed++;
        return 0;
    }
    return emit(s, send, S2A_COOP_EV_TREE, buf, 24);
}

int s2a_coop_w_send_tree_hit(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, uint32_t hash, uint32_t area, int32_t life,
                             const float from[2]) {
    if (!send || !hash || !area || !from) return 0;
    s2a_coop_tree_hit e;
    memset(&e, 0, sizeof e);
    e.hash = hash, e.area = area, e.life = life;
    memcpy(e.from, from, sizeof e.from);
    uint8_t buf[20];
    if (!s2a_coop_tree_hit_ok(&e) || !s2a_coop_tree_hit_encode(&e, buf)) {
        if (s) s->failed++;
        return 0;
    }
    return emit(s, send, S2A_COOP_EV_TREE_HIT, buf, 20);
}

int s2a_coop_w_send_fire(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, uint32_t hash, uint32_t area,
                         const float pos[3], int on, uint8_t flags) {
    if (!s || !send || !hash || !area || !pos) return 0;
    int is_new = 0;
    if (!pair_update(s->fire, &s->fire_n, S2A_COOP_W_SW_MAX, hash, area, (uint8_t)(on ? 1 : 0), &is_new)) {
        s->suppressed++;
        return 0;
    }
    s2a_coop_fire e;
    memset(&e, 0, sizeof e);
    e.hash = hash, e.area = area, e.on = (uint8_t)(on ? 1 : 0), e.flags = flags;
    memcpy(e.pos, pos, sizeof e.pos);
    uint8_t buf[24];
    if (!s2a_coop_fire_ok(&e) || !s2a_coop_fire_encode(&e, buf)) {
        s->failed++;
        return 0;
    }
    return emit(s, send, S2A_COOP_EV_FIRE, buf, 24);
}

int s2a_coop_w_send_drop(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, const s2a_coop_drop *d) {
    if (!s || !send || !d) return 0;
    for (int i = 0; i < s->drop_n; i++)
        if (s->drop[i] == d->id) {
            s->suppressed++;
            return 0;
        }
    uint8_t buf[112];
    if (!s2a_coop_drop_ok(d) || !s2a_coop_drop_encode(d, buf)) {
        s->failed++;
        return 0;
    }
    // 可靠队列满时尚未发出，保留同一 id 的重试机会。
    if (!emit(s, send, S2A_COOP_EV_DROP, buf, 112)) return 0;
    int k = s->drop_n < S2A_COOP_W_DROP_MAX ? s->drop_n++ : s->drop_next;
    s->drop[k] = d->id;
    if (s->drop_n >= S2A_COOP_W_DROP_MAX) s->drop_next = (s->drop_next + 1) % S2A_COOP_W_DROP_MAX;
    return 1;
}

int s2a_coop_w_send_drop_gone(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, uint32_t id, uint8_t reason) {
    if (!send || !id) return 0;
    s2a_coop_drop_gone e;
    memset(&e, 0, sizeof e);
    e.id = id, e.reason = reason;
    uint8_t buf[8];
    if (!s2a_coop_drop_gone_ok(&e) || !s2a_coop_drop_gone_encode(&e, buf)) {
        if (s) s->failed++;
        return 0;
    }
    return emit(s, send, S2A_COOP_EV_DROP_GONE, buf, 8);
}

int s2a_coop_w_send_sharedinv(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, const s2a_coop_sharedinv *e) {
    if (!send || !e) return 0;
    uint8_t buf[S2A_COOP_SHAREDINV_SIZE];
    if (!s2a_coop_sharedinv_ok(e)) {
        if (s) s->failed++;
        return 0;
    }
    s2a_coop_sharedinv_encode(e, buf);
    return emit(s, send, S2A_COOP_EV_SHAREDINV, buf, (int)S2A_COOP_SHAREDINV_SIZE);
}

// ---- 落地读取 ----

void s2a_coop_w_land_init(s2a_coop_w_land *l, uint32_t gen) {
    if (!l) return;
    memset(l, 0, sizeof *l);
    l->gen = gen;
    l->ready = 1;
}

void s2a_coop_w_land_generation(s2a_coop_w_land *l, uint32_t gen) {
    if (!l || (l->ready && l->gen == gen)) return;
    memset(l, 0, sizeof *l);
    l->gen = gen;
    l->ready = 1;
}

static int land_sync_gen(s2a_coop_w_land *l, const s2a_coop_events_apply *a) {
    if (!l || !a) return 0;
    if (!l->ready) {
        s2a_coop_w_land_init(l, a->gen);
    } else if (l->gen != a->gen) {
        s2a_coop_w_land_generation(l, a->gen);
    }
    return 1;
}

int s2a_coop_w_land_take_gone(s2a_coop_w_land *l, const s2a_coop_events_apply *a, s2a_coop_gone *out, int cap) {
    if (!land_sync_gen(l, a) || !out || cap <= 0) return 0;
    int n = 0;
    int total = a->gone.n;
    if (total > S2A_COOP_GONE_MAX) total = S2A_COOP_GONE_MAX;
    if (l->gone_seen > total) l->gone_seen = 0;
    while (l->gone_seen < total && n < cap) {
        memset(&out[n], 0, sizeof out[n]);
        memcpy(out[n].flag, a->gone.flag[l->gone_seen], sizeof out[n].flag);
        out[n].flag[sizeof out[n].flag - 1] = 0;
        l->gone_seen++;
        n++;
    }
    return n;
}

int s2a_coop_w_land_take_prog(s2a_coop_w_land *l, const s2a_coop_events_apply *a, char keys[][S2A_COOP_PROG_KEY], int cap) {
    if (!land_sync_gen(l, a) || !keys || cap <= 0) return 0;
    int n = 0;
    int total = a->prog.n;
    if (total > S2A_COOP_PROG_MAX) total = S2A_COOP_PROG_MAX;
    if (l->prog_seen > total) l->prog_seen = 0;
    while (l->prog_seen < total && n < cap) {
        memcpy(keys[n], a->prog.key[l->prog_seen], S2A_COOP_PROG_KEY);
        keys[n][S2A_COOP_PROG_KEY - 1] = 0;
        l->prog_seen++;
        n++;
    }
    return n;
}

int s2a_coop_w_land_sync_inv(s2a_coop_w_land *l, const s2a_coop_events_apply *a, s2a_coop_inv_slot *out, int cap,
                             int *n_out) {
    if (n_out) *n_out = 0;
    if (!land_sync_gen(l, a) || !out || cap <= 0) return 0;
    int n = a->inv_n;
    if (n < 0) n = 0;
    if (n > cap) n = cap;
    int changed = !l->have_inv_seen || n != l->inv_seen_n || (n && memcmp(l->inv_seen, a->inv, sizeof a->inv[0] * (size_t)n));
    if (!changed) return 0;
    if (n) memcpy(l->inv_seen, a->inv, sizeof a->inv[0] * (size_t)n);
    l->inv_seen_n = n;
    l->have_inv_seen = 1;
    if (n) memcpy(out, a->inv, sizeof a->inv[0] * (size_t)n);
    if (n_out) *n_out = n;
    return 1;
}
