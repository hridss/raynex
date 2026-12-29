// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_enemy.h"

#include <string.h>

int s2a_coop_enemy_parse(const uint8_t *body, size_t n, uint8_t version, s2a_coop_enemy_packet *out) {
    if (!body || !out || n != S2A_COOP_ENEMY_BODY_SIZE) return 0;
    uint32_t magic;
    memcpy(&magic, body, 4);
    if (magic != S2A_COOP_ENEMY_MAGIC) return 0;
    if (body[4] != version) return 0;
    if (body[5] > S2A_COOP_ENEMY_MAX) return 0;
    s2a_coop_enemy_packet p;
    memset(&p, 0, sizeof p);
    memcpy(&p, body, sizeof p);
    for (int i = 0; i < S2A_COOP_ENEMY_MAX; i++) p.e[i].as[sizeof p.e[i].as - 1] = 0;
    for (int i = 0; i < S2A_COOP_ENEMY_SPAWN_NAMES; i++)
        p.names[i].name[sizeof p.names[i].name - 1] = 0;
    *out = p;
    return 1;
}

size_t s2a_coop_enemy_pack(const s2a_coop_enemy_packet *p, uint8_t *out, size_t cap) {
    if (!p || !out || cap < S2A_COOP_ENEMY_BODY_SIZE) return 0;
    if (p->count > S2A_COOP_ENEMY_MAX) return 0;
    s2a_coop_enemy_packet q = *p;
    q.magic = S2A_COOP_ENEMY_MAGIC;
    for (int i = 0; i < S2A_COOP_ENEMY_MAX; i++) q.e[i].as[sizeof q.e[i].as - 1] = 0;
    for (int i = 0; i < S2A_COOP_ENEMY_SPAWN_NAMES; i++)
        q.names[i].name[sizeof q.names[i].name - 1] = 0;
    memcpy(out, &q, sizeof q);
    return sizeof q;
}

int s2a_coop_enemy_share_target(int base, uint32_t own, uint32_t own_base, uint32_t remote, uint32_t remote_base,
                                int *target_out) {
    if (target_out) *target_out = 0;
    if (base <= 1) return 0;
    uint32_t own_rel = own >= own_base ? own - own_base : own;
    uint32_t rem_rel = remote >= remote_base ? remote - remote_base : remote;
    int64_t target = (int64_t)base - (int64_t)own_rel - (int64_t)rem_rel;
    if (target < 0) target = 0;
    if (target_out) *target_out = (int)target;
    return 1;
}

uint32_t s2a_coop_enemy_spawn_id(uint32_t tag, uint32_t counter) {
    return 0x80000000u | (tag & 0x5c000000u) | (counter & 0x03ffffffu);
}

#define DAMAGE_MAX 1000000u   // SW129 参考端 damage_sum 的上限

void s2a_coop_enemy_reset(s2a_coop_enemy_world *w, uint32_t area, uint16_t generation) {
    if (!w) return;
    memset(w, 0, sizeof *w);
    w->area = area;
    w->generation = generation;
}

void s2a_coop_enemy_bind(s2a_coop_enemy_world *w, int src, uint64_t session) {
    if (!w || src < 0 || src >= S2A_COOP_ENEMY_PLAYERS || w->session[src] == session) return;
    w->session[src] = session;
    if (!w->seq_session[src] || w->seq_session[src] == session) return;
    for (int i = 0; i < w->count; i++) {
        s2a_coop_enemy_record *r = &w->records[i];
        s2a_coop_enemy_sample *s = &r->source[src];
        if (r->name_source == src) {
            r->name.id = 0;
            if (session) r->name_source = -1;
        }
        if (!session) {
            // 超时后原会话可能再次确认。撤掉报告，保留序号和累计值，重发不能再次扣血。
            s->entry = (s2a_coop_enemy_entry){.damage = s->entry.damage};
            s->at = 0;
        } else {
            r->settled += s->entry.damage;
            if (r->settled > DAMAGE_MAX) r->settled = DAMAGE_MAX;
            *s = (s2a_coop_enemy_sample){0};
        }
    }
    if (session) w->seq_session[src] = 0;
}

static int find_index(const s2a_coop_enemy_world *w, uint32_t hash) {
    for (int i = 0; i < w->count; i++)
        if (w->records[i].hash == hash) return i;
    return -1;
}

const s2a_coop_enemy_record *s2a_coop_enemy_find(const s2a_coop_enemy_world *w, uint32_t hash) {
    if (!w || !hash) return NULL;
    int i = find_index(w, hash);
    return i < 0 ? NULL : &w->records[i];
}

static s2a_coop_enemy_record *record_for(s2a_coop_enemy_world *w, uint32_t hash) {
    int i = find_index(w, hash);
    if (i >= 0) return &w->records[i];
    if (w->count < S2A_COOP_ENEMY_RECORDS) {
        i = w->count++;
    } else {
        i = 0;
        for (int j = 1; j < w->count; j++)
            if (w->records[j].last_update < w->records[i].last_update) i = j;
    }
    s2a_coop_enemy_record *r = &w->records[i];
    memset(r, 0, sizeof *r);
    r->hash = hash;
    r->name_source = -1;
    return r;
}

int s2a_coop_enemy_update(s2a_coop_enemy_world *w, int src, uint32_t area,
                          const s2a_coop_enemy_packet *p, uint64_t now) {
    if (!w || !p || p->count > S2A_COOP_ENEMY_MAX || src < 0 || src >= S2A_COOP_ENEMY_PLAYERS ||
        !p->session || w->session[src] != p->session ||
        (w->area && area && area != w->area) || p->generation != w->generation) return 0;
    int changed = 0;
    if (!w->seq_session[src] || (int32_t)(p->seq - w->last_seq[src]) > 0) {
        w->seq_session[src] = p->session;
        w->last_seq[src] = p->seq;
        changed |= S2A_COOP_ENEMY_NEW_HEADER;
    }
    for (int i = 0; i < p->count; i++) {
        const s2a_coop_enemy_entry *e = &p->e[i];
        if (!e->hash || e->damage > DAMAGE_MAX) continue;
        s2a_coop_enemy_record *r = record_for(w, e->hash);
        s2a_coop_enemy_sample *s = &r->source[src];
        // 同一包中的其他敌人可能来自尚未见过的一页，不能在包头按 seq 丢弃整包。
        if (s->seen && (int32_t)(p->seq - s->seq) <= 0) continue;
        uint32_t damage = s->entry.damage;
        s->entry = *e;
        if (damage > e->damage) s->entry.damage = damage;
        s->seen = 1;
        s->seq = p->seq;
        s->at = now;
        r->last_update = ++w->updates;
        changed |= S2A_COOP_ENEMY_NEW_SAMPLE;
    }
    for (int i = 0; i < S2A_COOP_ENEMY_SPAWN_NAMES; i++) {
        const s2a_coop_spawn_name *name = &p->names[i];
        if (!name->id || !name->name[0]) continue;
        s2a_coop_enemy_record *r = record_for(w, name->id);
        if (r->name.id && r->name_source != src) continue;
        if (r->name_source == src && (int32_t)(p->seq - r->name_seq) <= 0) continue;
        r->name = *name;
        r->name_source = (int8_t)src;
        r->name_seq = p->seq;
        r->name_at = now;
        r->last_update = ++w->updates;
        changed |= S2A_COOP_ENEMY_NEW_SAMPLE;
    }
    return changed;
}

// 动态怪只认生成端（包括明确卸载）。固定怪优先有新鲜位置的主控，同分按房主、席位号。
static int sample_priority(const s2a_coop_enemy_sample *s, uint64_t now) {
    uint32_t flags = s->entry.flags;
    if (flags & S2A_COOP_ENEMY_SPAWNED) return 5;
    if (now - s->at >= S2A_COOP_ENEMY_FRESH_NS) return 1;
    if (flags & S2A_COOP_ENEMY_POS) return 4;
    if (flags & S2A_COOP_ENEMY_LOADED) return 3;
    return 2;
}

int s2a_coop_enemy_view(const s2a_coop_enemy_record *r, int receiver, uint64_t now,
                        s2a_coop_enemy_entry *out, uint64_t *at) {
    if (!r || !out || receiver < 0 || receiver >= S2A_COOP_ENEMY_PLAYERS) return 0;
    uint32_t damage = r->settled;
    const s2a_coop_enemy_sample *best = NULL;
    int rank = 0, driver = -1;
    for (int i = 0; i < S2A_COOP_ENEMY_PLAYERS; i++) {
        const s2a_coop_enemy_sample *s = &r->source[i];
        if (i != receiver) damage += s->entry.damage;
        if (!s->entry.hash) continue;
        if (driver < 0 && (s->entry.flags & S2A_COOP_ENEMY_POS) && now - s->at < S2A_COOP_ENEMY_FRESH_NS)
            driver = i;
        if (i == receiver) continue;
        int priority = sample_priority(s, now);
        if (priority > rank || (priority == 1 && rank == 1 && s->at > best->at)) {
            best = s;
            rank = priority;
        }
    }
    if (!best && !damage) return 0;
    *out = best ? best->entry : (s2a_coop_enemy_entry){.hash = r->hash};
    if (best && now - best->at >= S2A_COOP_ENEMY_FRESH_NS) out->flags &= ~S2A_COOP_ENEMY_POS;
    // 主控自己也要收其他人的伤害。不能让观察者的 LOADED 使主控反过来等待观察者。
    if (receiver && driver == receiver && !(out->flags & S2A_COOP_ENEMY_SPAWNED)) {
        *out = (s2a_coop_enemy_entry){.hash = r->hash, .flags = S2A_COOP_ENEMY_GUEST_RUNS | S2A_COOP_ENEMY_LOADED};
    }
    out->damage = damage > DAMAGE_MAX ? DAMAGE_MAX : damage;
    if (at) *at = best ? best->at : 0;
    return 1;
}
