// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// co-op 线协议编解码（与 SavageWind-Coop / BOTWRecompAndroid 同源，MIT）。只做字节与哈希，不碰 socket / 游戏内存，
// 由 s2a_coop_net.c 和 runtime/tests/t_s2a_coop_proto.c 共用。
#include "s2a_coop_proto.h"

#include <string.h>

static inline uint64_t rotl64(uint64_t x, int b) { return (x << b) | (x >> (64 - b)); }

#define SIPROUND do { v0 += v1; v1 = rotl64(v1, 13); v1 ^= v0; v0 = rotl64(v0, 32); v2 += v3; v3 = rotl64(v3, 16); \
    v3 ^= v2; v0 += v3; v3 = rotl64(v3, 21); v3 ^= v0; v2 += v1; v1 = rotl64(v1, 17); v1 ^= v2; v2 = rotl64(v2, 32); } while (0)

uint64_t s2a_coop_siphash24(uint64_t k0, uint64_t k1, const void *in, size_t len) {
    const uint8_t *p = (const uint8_t *)in;
    uint64_t v0 = 0x736f6d6570736575ull ^ k0, v1 = 0x646f72616e646f6dull ^ k1;
    uint64_t v2 = 0x6c7967656e657261ull ^ k0, v3 = 0x7465646279746573ull ^ k1;
    size_t end = len & ~(size_t)7;
    for (size_t i = 0; i < end; i += 8) {
        uint64_t m = 0;
        for (int j = 7; j >= 0; j--) m = (m << 8) | p[i + j];
        v3 ^= m; SIPROUND; SIPROUND; v0 ^= m;
    }
    uint64_t b = (uint64_t)len << 56;
    for (size_t j = 0; j < (len & 7); j++) b |= (uint64_t)p[end + j] << (8 * j);
    v3 ^= b; SIPROUND; SIPROUND; v0 ^= b;
    v2 ^= 0xff; SIPROUND; SIPROUND; SIPROUND; SIPROUND;
    return v0 ^ v1 ^ v2 ^ v3;
}

void s2a_coop_key_from_code(s2a_coop_key *key, const char *code) {
    unsigned char c[64];
    size_t n = 0;
    while (code && (*code == ' ' || *code == '\t')) code++;
    for (; code && *code && n < sizeof c; code++) c[n++] = (unsigned char)(*code >= 'A' && *code <= 'Z' ? *code + 32 : *code);
    while (n && (c[n - 1] == ' ' || c[n - 1] == '\t' || c[n - 1] == '\r' || c[n - 1] == '\n')) n--;
    uint64_t k0 = s2a_coop_siphash24(0x5361766167655769ull, 0x6e64436f6f704b30ull, c, n);
    uint64_t k1 = s2a_coop_siphash24(0x5361766167655769ull, 0x6e64436f6f704b31ull, c, n);
    for (uint32_t i = 0; i < (1u << 20); i++) {   // 协议 100 的拉伸；每次起局只做一次
        uint64_t next = s2a_coop_siphash24(k0, k1, c, n);
        k1 = s2a_coop_siphash24(k1, k0, c, n) ^ i;
        k0 = next;
    }
    key->k0 = k0;
    key->k1 = k1;
}

static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

static uint64_t get64(const uint8_t *p) { return (uint64_t)get32(p) | (uint64_t)get32(p + 4) << 32; }

static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

static void put64(uint8_t *p, uint64_t v) { put32(p, (uint32_t)v); put32(p + 4, (uint32_t)(v >> 32)); }

static void tag_write(const s2a_coop_key *key, uint8_t *packet, size_t payload) {
    put64(packet + payload, s2a_coop_siphash24(key->k0, key->k1, packet, payload));
}

int s2a_coop_tag_check(const s2a_coop_key *key, const uint8_t *packet, size_t len) {
    if (!key || !packet || len < S2A_COOP_TAG_SIZE + 8) return 0;
    size_t payload = len - S2A_COOP_TAG_SIZE;
    return get64(packet + payload) == s2a_coop_siphash24(key->k0, key->k1, packet, payload);
}

size_t s2a_coop_build_state(const s2a_coop_key *key, const s2a_coop_state *st, uint8_t *out) {
    if (!key || !st || !out) return 0;
    memset(out, 0, S2A_COOP_STATE_SIZE + S2A_COOP_TAG_SIZE);
    put32(out + 0, S2A_COOP_MAGIC_STATE);
    out[4] = (uint8_t)S2A_COOP_VERSION;
    out[5] = (uint8_t)st->flags;                   // flags：调用方给（世界内才置 COOP_FLAG_IN_WORLD）
    put16(out + 6, st->anim);
    put32(out + 8, st->seq);
    memcpy(out + 12, st->pos, sizeof st->pos);
    memcpy(out + 24, &st->yaw, sizeof st->yaw);
    memcpy(out + 28, &st->speed, sizeof st->speed);
    put32(out + 32, st->area);
    out[36] = st->anim_seq;
    out[37] = st->anim_upper_seq;
    put16(out + 38, st->anim_upper);
    put64(out + 40, st->session);
    put64(out + 48, st->echo);
    memcpy(out + 56, st->weapon, sizeof st->weapon);
    for (unsigned i = 0; i < S2A_COOP_GEAR_COUNT; i++) {
        uint8_t *g = out + 88 + i * 84;
        memcpy(g, st->gear[i].name, sizeof st->gear[i].name);
        g[32] = st->gear[i].bone;
        memcpy(g + 36, st->gear[i].rel, sizeof st->gear[i].rel);
    }
    for (unsigned i = 0; i < S2A_COOP_ARMOR_SLOTS; i++) memcpy(out + 592 + i * 32, st->armor[i], 32);
    out[688] = st->face;
    for (unsigned i = 0; i < S2A_COOP_HELD_ITEMS; i++) {
        uint8_t *h = out + 1120 + i * 44;
        memcpy(h, st->held[i].name, sizeof st->held[i].name);
        memcpy(h + 24, st->held[i].pos, sizeof st->held[i].pos);
        memcpy(h + 36, st->held[i].rot, sizeof st->held[i].rot);
    }
    out[1424] = (uint8_t)st->origin;
    out[1425] = (uint8_t)st->your_id;
    out[1426] = (uint8_t)st->role;
    out[1427] = (uint8_t)st->players;
    out[1428] = st->weather;
    out[1429] = st->moon_day;
    out[1430] = st->bloodmoon;
    out[1431] = 0;
    out[689] = (uint8_t)st->aim_pitch;
    out[690] = (uint8_t)st->aim_yaw;
    out[691] = st->aim_flags;
    put64(out + 1432, st->cookie);
    tag_write(key, out, S2A_COOP_STATE_SIZE);
    return S2A_COOP_STATE_SIZE + S2A_COOP_TAG_SIZE;
}

size_t s2a_coop_build_name(const s2a_coop_key *key, const s2a_coop_name *nm, uint8_t *out) {
    if (!key || !nm || !out) return 0;
    memset(out, 0, S2A_COOP_NAME_SIZE + S2A_COOP_TAG_SIZE);
    put32(out + 0, S2A_COOP_MAGIC_NAME);
    out[4] = (uint8_t)S2A_COOP_VERSION;
    out[5] = nm->count > S2A_COOP_MAX_PLAYERS ? (uint8_t)S2A_COOP_MAX_PLAYERS : nm->count;
    out[6] = nm->respawn;
    out[7] = nm->share_opts;
    put64(out + 8, nm->session);
    put64(out + 16, nm->echo);
    put64(out + 24, nm->t_ns);
    put64(out + 32, nm->echo_t_ns);
    put32(out + 40, nm->echo_hold_us);
    put32(out + 44, ((uint32_t)nm->enemy_hp) | ((uint32_t)nm->revive << 16));
    uint8_t n = out[5];
    for (uint8_t i = 0; i < n; i++) {
        uint8_t *e = out + 48 + S2A_COOP_NAME_ENTRY * i;
        e[0] = nm->e[i].pid;
        e[1] = nm->e[i].tint;
        e[2] = (uint8_t)nm->e[i].ping_ms;
        e[3] = (uint8_t)(nm->e[i].ping_ms >> 8);
        memcpy(e + 4, nm->e[i].name, S2A_COOP_NAME_LEN);
        e[4 + S2A_COOP_NAME_LEN - 1] = 0;
    }
    tag_write(key, out, S2A_COOP_NAME_SIZE);
    return S2A_COOP_NAME_SIZE + S2A_COOP_TAG_SIZE;
}

s2a_coop_kind s2a_coop_parse(const s2a_coop_key *key, const uint8_t *packet, size_t len, s2a_coop_packet *out) {
    if (!key || !packet || len < S2A_COOP_TAG_SIZE + 8) return S2A_COOP_KIND_NONE;
    if (!s2a_coop_tag_check(key, packet, len)) return S2A_COOP_KIND_NONE;
    size_t payload = len - S2A_COOP_TAG_SIZE;
    uint32_t magic = get32(packet);
    if (magic == S2A_COOP_MAGIC_EVENT && payload == S2A_COOP_CHALLENGE_SIZE && packet[4] == S2A_COOP_VERSION) {
        if (out) {
            memset(out, 0, sizeof *out);
            out->kind = S2A_COOP_KIND_CHALLENGE;
            out->challenge_session = get64(packet + 8);
            out->cookie = get64(packet + 16);
        }
        return S2A_COOP_KIND_CHALLENGE;
    }
    if (magic == S2A_COOP_MAGIC_NAME) {
        if (packet[4] != S2A_COOP_VERSION || payload != S2A_COOP_NAME_SIZE || packet[5] > S2A_COOP_MAX_PLAYERS) return S2A_COOP_KIND_NONE;
        if (out) {
            memset(out, 0, sizeof *out);
            out->kind = S2A_COOP_KIND_NAME;
            s2a_coop_name *nm = &out->name;
            nm->count = packet[5]; nm->respawn = packet[6]; nm->share_opts = packet[7];
            nm->session = get64(packet + 8); nm->echo = get64(packet + 16);
            nm->t_ns = get64(packet + 24); nm->echo_t_ns = get64(packet + 32);
            nm->echo_hold_us = get32(packet + 40);
            uint32_t hp = get32(packet + 44); nm->enemy_hp = (uint16_t)hp; nm->revive = (uint16_t)(hp >> 16);
            for (uint8_t i = 0; i < nm->count; i++) {
                const uint8_t *e = packet + 48 + S2A_COOP_NAME_ENTRY * i;
                nm->e[i].pid = e[0]; nm->e[i].tint = e[1];
                nm->e[i].ping_ms = (uint16_t)(e[2] | (e[3] << 8));
                memcpy(nm->e[i].name, e + 4, S2A_COOP_NAME_LEN);
                nm->e[i].name[S2A_COOP_NAME_LEN - 1] = 0;
            }
        }
        return S2A_COOP_KIND_NAME;
    }
    if (magic != S2A_COOP_MAGIC_STATE || packet[4] != S2A_COOP_VERSION || payload < S2A_COOP_STATE_MIN) return S2A_COOP_KIND_NONE;
    if (out) {
        memset(out, 0, sizeof *out);
        out->kind = S2A_COOP_KIND_STATE;
        s2a_coop_state *st = &out->state;
        st->anim = get16(packet + 6);
        st->seq = get32(packet + 8);
        st->flags = packet[5];
        memcpy(st->pos, packet + 12, sizeof st->pos);
        memcpy(&st->yaw, packet + 24, sizeof st->yaw);
        memcpy(&st->speed, packet + 28, sizeof st->speed);
        st->area = get32(packet + 32);
        st->anim_seq = packet[36];
        st->anim_upper_seq = packet[37];
        st->anim_upper = get16(packet + 38);
        st->session = get64(packet + 40);
        st->echo = get64(packet + 48);
        memcpy(st->weapon, packet + 56, sizeof st->weapon);
        for (unsigned i = 0; i < S2A_COOP_GEAR_COUNT; i++) {
            const uint8_t *g = packet + 88 + i * 84;
            memcpy(st->gear[i].name, g, sizeof st->gear[i].name);
            st->gear[i].bone = g[32];
            memcpy(st->gear[i].rel, g + 36, sizeof st->gear[i].rel);
        }
        for (unsigned i = 0; i < S2A_COOP_ARMOR_SLOTS; i++) {
            memcpy(st->armor[i], packet + 592 + i * 32, 32);
            st->armor[i][31] = 0;                    // 名字必须 NUL 结尾
            s2a_coop_armor_stain_mask(st->armor[i]); // E2：名字太长或染色值越界 → 第 30 字节清零
        }
        st->face = packet[688];
        for (unsigned i = 0; i < S2A_COOP_HELD_ITEMS; i++) {
            const uint8_t *h = packet + 1120 + i * 44;
            memcpy(st->held[i].name, h, sizeof st->held[i].name);
            memcpy(st->held[i].pos, h + 24, sizeof st->held[i].pos);
            memcpy(st->held[i].rot, h + 36, sizeof st->held[i].rot);
        }
        st->origin = packet[1424];
        st->your_id = packet[1425];
        st->role = packet[1426];
        st->weather = packet[1428];
        st->moon_day = packet[1429];
        st->bloodmoon = packet[1430];
        st->players = packet[1427];
        st->aim_pitch = (int8_t)packet[689];
        st->aim_yaw = (int8_t)packet[690];
        st->aim_flags = packet[691];
        st->cookie = get64(packet + 1432);
    }
    return S2A_COOP_KIND_STATE;
}

// ---- E2 染色字节（护甲槽第 30 字节）----
int s2a_coop_armor_dye(const char entry[32]) {
    if (!entry || !entry[0] || strnlen(entry, S2A_COOP_ARMOR_STAIN + 1) >= S2A_COOP_ARMOR_STAIN) return -1;
    int v = (uint8_t)entry[S2A_COOP_ARMOR_STAIN];
    return v >= 1 && v <= 16 ? v - 1 : -1;
}

int s2a_coop_armor_set_dye(char entry[32], int dye) {
    if (!entry) return 0;
    if (dye < 0 || dye > 15 || !entry[0] || strnlen(entry, S2A_COOP_ARMOR_STAIN + 1) >= S2A_COOP_ARMOR_STAIN) {
        if (entry) entry[S2A_COOP_ARMOR_STAIN] = 0;
        return 0;
    }
    entry[S2A_COOP_ARMOR_STAIN] = (char)(dye + 1);
    return 1;
}

int s2a_coop_armor_stain_mask(char entry[32]) {
    if (!entry) return 0;
    int bad = strnlen(entry, S2A_COOP_ARMOR_STAIN + 1) >= S2A_COOP_ARMOR_STAIN || (uint8_t)entry[S2A_COOP_ARMOR_STAIN] > 16;
    if (!bad || !entry[S2A_COOP_ARMOR_STAIN]) return 0;
    entry[S2A_COOP_ARMOR_STAIN] = 0;
    return 1;
}
