// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W4 世界时间 / 天气 / 月相 / 血月 / 休息的离线权威模型（参考 state 的 weather / moon_day / bloodmoon / hour 与 REST 41）：
// 只接受房主状态；修订号只增不回退；血月按修订号只结算一次；休息只接受 5 / 12 / 21 点，且旧修订不能把时间拨回去。
#ifndef S2A_COOP_WORLD_STATE_H
#define S2A_COOP_WORLD_STATE_H

#include <stdint.h>

typedef struct {
    int host_valid;
    uint32_t rev;
    float hour;          // 0..24
    uint8_t weather, moon_day, bloodmoon;
    uint32_t bloodmoon_rev;   // 已结算过血月的修订号；0 = 还没结算
} s2a_coop_world;

void s2a_coop_world_init(s2a_coop_world *w);
// 房主状态：1 应用（修订更新），0 忽略（非房主 / 非有限小时 / 旧修订）。
int s2a_coop_world_apply_host(s2a_coop_world *w, float hour, uint8_t weather, uint8_t moon_day, uint8_t bloodmoon,
                              uint32_t rev, int from_host);
// 休息提交：1 应用（时间跳到 target_hour），0 忽略（非房主 / 非 5、12、21 / 旧修订）。
int s2a_coop_world_rest_commit(s2a_coop_world *w, uint8_t target_hour, uint32_t rev, int from_host);
// 当前修订的血月是否需要结算一次；1 = 本次首次，0 = 没有血月 / 同修订已结算 / 未收到房主状态。
int s2a_coop_world_bloodmoon_new(s2a_coop_world *w);

#endif
