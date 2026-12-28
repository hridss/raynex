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
