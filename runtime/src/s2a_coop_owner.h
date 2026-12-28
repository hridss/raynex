// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W2/W8 AI 归属（纯逻辑）：按同区域 + 最近玩家选择敌人执行端；同距离取更小席位（房主 0 优先）。
// 玩家离区/离房后重新归属；没有同区玩家时不归任何人。不写游戏内存，供适配层在取得敌人位置后调用。
#ifndef S2A_COOP_OWNER_H
#define S2A_COOP_OWNER_H

#include <stdint.h>

#define S2A_COOP_OWNER_PLAYERS 8

typedef struct {
    int present;
    uint32_t area;
    float pos[3];
} s2a_coop_owner_player;

// 返回 0..7 = 最近同区玩家；-1 = 没有可归属玩家（无人 / 都不同区）。
int s2a_coop_owner_pick(const s2a_coop_owner_player p[S2A_COOP_OWNER_PLAYERS], uint32_t enemy_area,
                        const float enemy_pos[3]);

#endif
