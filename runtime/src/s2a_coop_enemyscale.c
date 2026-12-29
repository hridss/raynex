// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_enemyscale.h"

unsigned s2a_coop_enemy_hp_pct(int per, int players) {
    if (per <= 0 || players <= 1) return 100;
    if (per > S2A_COOP_ENEMY_HP_PER_MAX) per = S2A_COOP_ENEMY_HP_PER_MAX;
    if (players > 8) players = 8;
    return (unsigned)(100 + per * (players - 1));
}

int32_t s2a_coop_enemy_hp_rescale(int32_t raw, int32_t base, int32_t hp, int old_pct, int new_pct) {
    if (raw <= 0 || hp <= 0) return hp;
    if (old_pct <= 0) old_pct = 100;
    if (new_pct <= 0) new_pct = 100;
    if (old_pct == new_pct) return hp;
    int64_t want = (int64_t)raw * new_pct / 100;
    if (want > S2A_COOP_ENEMY_HP_LIFE_MAX) want = S2A_COOP_ENEMY_HP_LIFE_MAX;
    int64_t from = base > 0 ? base : raw;
    int64_t to = (int64_t)hp + (want - from);
    if (to < 1) to = 1;
    if (to > S2A_COOP_ENEMY_HP_LIFE_MAX) to = S2A_COOP_ENEMY_HP_LIFE_MAX;
    return (int32_t)to;
}
