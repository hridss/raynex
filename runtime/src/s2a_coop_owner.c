// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_owner.h"

#include <math.h>

int s2a_coop_owner_pick(const s2a_coop_owner_player p[S2A_COOP_OWNER_PLAYERS], uint32_t enemy_area,
                        const float enemy_pos[3]) {
    if (!p || !enemy_pos || !enemy_area) return -1;
    int best = -1;
    float best_d = 0;
    for (int i = 0; i < S2A_COOP_OWNER_PLAYERS; i++) {
        if (!p[i].present || p[i].area != enemy_area) continue;
        float dx = p[i].pos[0] - enemy_pos[0], dy = p[i].pos[1] - enemy_pos[1], dz = p[i].pos[2] - enemy_pos[2];
        float d = dx * dx + dy * dy + dz * dz;
        if (!isfinite(d)) continue;
        if (best < 0 || d < best_d - 1e-4f) {
            best = i;
            best_d = d;
        }
        // 同距离（含浮点近邻）保持更小席位：循环从 0 往上，best 只在明显更近时替换
    }
    return best;
}
