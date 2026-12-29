// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_death.h"

int s2a_coop_death_step(int *sent_downed, int life_now, int prev_life) {
    if (!sent_downed) return S2A_COOP_DEATH_NONE;
    if (!*sent_downed) {
        // 只有「上一帧还活着、这一帧归零」才算倒地：读档 / 换区时生命本来就是 0。
        if (prev_life > 0 && life_now <= 0) {
            *sent_downed = 1;
            return S2A_COOP_DEATH_DOWNED;
        }
        return S2A_COOP_DEATH_NONE;
    }
    if (life_now > 0) {
        *sent_downed = 0;
        return S2A_COOP_DEATH_UP;
    }
    return S2A_COOP_DEATH_NONE;
}

int s2a_coop_death_event(int revive_mode) {
    switch (revive_mode) {
    case 1:   // 限时救援
    case 3:   // 限时救援（仅本人失败）
        return S2A_COOP_DEATH_EV_DOWNED;
    case 2:   // 共享死亡
        return S2A_COOP_DEATH_EV_DIE;
    default:  // 0 关 / 未收到 / 越界：正常 Game Over，不发
        return S2A_COOP_DEATH_EV_NONE;
    }
}
