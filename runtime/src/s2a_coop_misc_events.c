// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_misc_events.h"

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

static const char *const *g_wild_names;
static uint32_t g_wild_n;
static const char *const *g_fauna_names;
static uint32_t g_fauna_n;

void s2a_coop_species_set_tables(const char *const *wild, uint32_t wild_n, const char *const *fauna, uint32_t fauna_n) {
    g_wild_names = wild;
    g_wild_n = wild ? wild_n : 0;
    g_fauna_names = fauna;
    g_fauna_n = fauna ? fauna_n : 0;
}
const char *s2a_coop_wild_name(uint32_t species) { return g_wild_names && species < g_wild_n ? g_wild_names[species] : NULL; }
uint32_t s2a_coop_wild_species(const char *name) {
    if (!name || !name[0] || !g_wild_names) return 0;
    for (uint32_t i = 1; i < g_wild_n; i++)
        if (g_wild_names[i] && !strcmp(name, g_wild_names[i])) return i;
    return 0;
}
const char *s2a_coop_fauna_name(uint32_t species) { return g_fauna_names && species < g_fauna_n ? g_fauna_names[species] : NULL; }
uint32_t s2a_coop_fauna_species(const char *name) {
    if (!name || !name[0] || !g_fauna_names) return 0;
    for (uint32_t i = 1; i < g_fauna_n; i++)
        if (g_fauna_names[i] && !strcmp(name, g_fauna_names[i])) return i;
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

// ---- WORLD 1 ----
int s2a_coop_world_ok(const s2a_coop_world *e) {
    if (!e || !pos_ok(e->pos, 100000.0f)) return 0;
    size_t n = 0;
    while (n < sizeof e->flag && e->flag[n]) {
        unsigned char ch = (unsigned char)e->flag[n];
        if (ch < 0x21 || ch > 0x7e) return 0;
        n++;
    }
    if (n == 0 || n >= sizeof e->flag) return 0;
    for (size_t i = n; i < sizeof e->flag; i++)
        if (e->flag[i]) return 0;
    return 1;
}
S2A_CODEC(s2a_coop_world, s2a_coop_world, s2a_coop_world_ok)

// ---- ITEM 2 ----
int s2a_coop_item_ok(const s2a_coop_item *e) {
    if (!e || e->count < 1 || e->count > 999) return 0;
    size_t n = 0;
    while (n < sizeof e->name && e->name[n]) {
        unsigned char ch = (unsigned char)e->name[n];
        if (ch < 0x21 || ch > 0x7e) return 0;
        n++;
    }
    return n > 0 && n < sizeof e->name;
}
S2A_CODEC(s2a_coop_item, s2a_coop_item, s2a_coop_item_ok)

// ---- CRITTER 19 ----
int s2a_coop_critter_ok(const s2a_coop_critter *e) { return e && e->hash && e->area && pos_ok(e->pos, 100000.0f); }
S2A_CODEC(s2a_coop_critter, s2a_coop_critter, s2a_coop_critter_ok)

// ---- WILD_POLL 24 ----
int s2a_coop_wild_poll_ok(const s2a_coop_wild_poll *e) {
    if (!e || !e->area || !e->token) return 0;
    for (int i = 0; i < S2A_COOP_WILD_MAX; i++) {
        if (!e->caught[i]) continue;
        if (!e->previous) return 0;
        for (int j = 0; j < i; j++)
            if (e->caught[i] == e->caught[j]) return 0;
    }
    return 1;
}
S2A_CODEC(s2a_coop_wild_poll, s2a_coop_wild_poll, s2a_coop_wild_poll_ok)

// ---- WILD_ROSTER 25 ----
int s2a_coop_wild_roster_ok(const s2a_coop_wild_roster *e) {
    if (!e || !e->area || !e->token || !pos_ok(e->center, 100000.0f)) return 0;
    float last = 0;
    for (int i = 0; i < S2A_COOP_WILD_MAX; i++) {
        const s2a_coop_wild_animal *a = &e->animals[i];
        if (!a->id) {
            static const s2a_coop_wild_animal zero;
            if (memcmp(a, &zero, sizeof zero)) return 0;
            continue;
        }
        if (!s2a_coop_wild_name(a->species) || !isfinite(a->yaw) || fabsf(a->yaw) > 3.142f) return 0;
        if (i && !e->animals[i - 1].id) return 0;
        for (int j = 0; j < i; j++)
            if (e->animals[j].id == a->id) return 0;
        float d = 0;
        for (int k = 0; k < 3; k++) {
            float delta = a->pos[k] - e->center[k];
            if (!isfinite(a->pos[k]) || fabsf(a->pos[k]) > 100000.0f) return 0;
            d += delta * delta;
        }
        if (d > 24.0f * 24.0f || d < last) return 0;
        last = d;
    }
    return 1;
}
S2A_CODEC(s2a_coop_wild_roster, s2a_coop_wild_roster, s2a_coop_wild_roster_ok)

// ---- FAUNA_GONE 26 ----
int s2a_coop_fauna_gone_ok(const s2a_coop_fauna_gone *e) {
    if (!e || !e->area || !e->id || !s2a_coop_fauna_name(e->species) || (e->flags & ~S2A_COOP_FAUNA_PLACED) ||
        e->pad || (e->why != S2A_COOP_FAUNA_CAUGHT && e->why != S2A_COOP_FAUNA_KILLED))
        return 0;
    return pos_ok(e->pos, 100000.0f);
}
S2A_CODEC(s2a_coop_fauna_gone, s2a_coop_fauna_gone, s2a_coop_fauna_gone_ok)

// ---- LIGHTNING 30 ----
int s2a_coop_lightning_ok(const s2a_coop_lightning *e) { return e && e->area && e->at_ns && pos_ok(e->pos, 100000.0f); }
S2A_CODEC(s2a_coop_lightning, s2a_coop_lightning, s2a_coop_lightning_ok)

// ---- BEAM 33 ----
int s2a_coop_beam_ok(const s2a_coop_beam *e) {
    if (!e || !e->area || e->what < S2A_COOP_BEAM_SHOT || e->what > S2A_COOP_BEAM_AIM_END || e->kind >= S2A_COOP_BEAM_KINDS ||
        e->pad || e->target < -1 || e->target >= (int8_t)S2A_COOP_MAX_PLAYERS)
        return 0;
    if (!pos_ok(e->pos, 100000.0f)) return 0;
    float alim = e->target >= 0 ? 20.0f : 100000.0f;
    if (!pos_ok(e->aim, alim)) return 0;
    if (!isfinite(e->speed)) return 0;
    return e->what == S2A_COOP_BEAM_SHOT ? e->speed >= 1.0f && e->speed <= 1000.0f : e->speed == 0.0f;
}
S2A_CODEC(s2a_coop_beam, s2a_coop_beam, s2a_coop_beam_ok)

// ---- REVIVE 39 ----
int s2a_coop_revive_ok(const s2a_coop_revive *e) {
    if (!e || e->what < S2A_COOP_REVIVE_EV_DOWNED || e->what > S2A_COOP_REVIVE_EV_DIE || e->pad) return 0;
    if (e->what == S2A_COOP_REVIVE_EV_REVIVE ? e->target >= S2A_COOP_MAX_PLAYERS : e->target != 0) return 0;
    if (e->what == S2A_COOP_REVIVE_EV_DOWNED ? e->seconds < 1 || e->seconds > 60 : e->seconds != 0) return 0;
    return pos_ok(e->pos, 10000.0f);
}
S2A_CODEC(s2a_coop_revive, s2a_coop_revive, s2a_coop_revive_ok)

// ---- REST 41 ----
int s2a_coop_rest_ok(const s2a_coop_rest *e) {
    if (!e || e->what < S2A_COOP_REST_EV_PROPOSE || e->what > S2A_COOP_REST_EV_CANCEL) return 0;
    if (e->proposer >= S2A_COOP_MAX_PLAYERS || !e->vote_id) return 0;
    return e->target_hour == 5 || e->target_hour == 12 || e->target_hour == 21;
}
S2A_CODEC(s2a_coop_rest, s2a_coop_rest, s2a_coop_rest_ok)

// ---- BULLET 44 ----
int s2a_coop_bullet_ok(const s2a_coop_bullet *e) {
    if (!e || !e->area || !zeros(e->pad, sizeof e->pad) || !isfinite(e->speed) || e->speed < 0.02f || e->speed > 1.0f) return 0;
    return pos_ok(e->pos, 10000.0f);
}
S2A_CODEC(s2a_coop_bullet, s2a_coop_bullet, s2a_coop_bullet_ok)

// ---- HOSTSAVE 48 ----
int s2a_coop_hostsave_ok(const s2a_coop_hostsave *e) {
    if (!e || e->kind < S2A_COOP_HOSTSAVE_MANUAL || e->kind > S2A_COOP_HOSTSAVE_LOAD || !zeros(e->pad, sizeof e->pad)) return 0;
    return e->kind == S2A_COOP_HOSTSAVE_LOAD || e->id != 0;
}
S2A_CODEC(s2a_coop_hostsave, s2a_coop_hostsave, s2a_coop_hostsave_ok)

// ---- DROPBOLT 49 ----
int s2a_coop_dropbolt_ok(const s2a_coop_dropbolt *e) {
    if (!e || !(e->id & S2A_COOP_DROPBOLT_ID) || !e->area || !zeros(e->pad, sizeof e->pad) || !isfinite(e->warn)) return 0;
    if (e->what == S2A_COOP_DROPBOLT_WARN) return e->warn >= 0.0f && e->warn <= 64.0f;
    return e->what == S2A_COOP_DROPBOLT_STRIKE && e->warn == 0.0f;
}
S2A_CODEC(s2a_coop_dropbolt, s2a_coop_dropbolt, s2a_coop_dropbolt_ok)

int s2a_coop_misc_events_check(uint16_t type, const uint8_t *in, size_t len) {
    if (!in) return 0;
    switch (type) {
    case S2A_COOP_EV_WORLD: { s2a_coop_world e; return s2a_coop_world_decode(in, len, &e); }
    case S2A_COOP_EV_ITEM: { s2a_coop_item e; return s2a_coop_item_decode(in, len, &e); }
    case S2A_COOP_EV_CRITTER: { s2a_coop_critter e; return s2a_coop_critter_decode(in, len, &e); }
    case S2A_COOP_EV_WILD_POLL: { s2a_coop_wild_poll e; return s2a_coop_wild_poll_decode(in, len, &e); }
    case S2A_COOP_EV_WILD_ROSTER: { s2a_coop_wild_roster e; return s2a_coop_wild_roster_decode(in, len, &e); }
    case S2A_COOP_EV_FAUNA_GONE: { s2a_coop_fauna_gone e; return s2a_coop_fauna_gone_decode(in, len, &e); }
    case S2A_COOP_EV_LIGHTNING: { s2a_coop_lightning e; return s2a_coop_lightning_decode(in, len, &e); }
    case S2A_COOP_EV_BEAM: { s2a_coop_beam e; return s2a_coop_beam_decode(in, len, &e); }
    case S2A_COOP_EV_REVIVE: { s2a_coop_revive e; return s2a_coop_revive_decode(in, len, &e); }
    case S2A_COOP_EV_REST: { s2a_coop_rest e; return s2a_coop_rest_decode(in, len, &e); }
    case S2A_COOP_EV_BULLET: { s2a_coop_bullet e; return s2a_coop_bullet_decode(in, len, &e); }
    case S2A_COOP_EV_HOSTSAVE: { s2a_coop_hostsave e; return s2a_coop_hostsave_decode(in, len, &e); }
    case S2A_COOP_EV_DROPBOLT: { s2a_coop_dropbolt e; return s2a_coop_dropbolt_decode(in, len, &e); }
    default: return 0;
    }
}
