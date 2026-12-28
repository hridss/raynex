// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// co-op 对端替身的平滑运动（参考 SavageWind-Coop runtime/coop/avatar.inc）：
// 20 Hz 收到的位置 / 朝向下每帧按 k = min(1, dt * 12) 平滑；朝向走最短角度；
// 距离 > 20 m 或间隔 > 0.3 s 视为跳变，直接落到目标并重置历史。
#ifndef S2A_COOP_AVATAR_H
#define S2A_COOP_AVATAR_H

#include <stdint.h>

typedef struct {
    float pos[3], yaw;
    uint64_t last_ns;
    int have;
} s2a_coop_avatar;

void s2a_coop_avatar_reset(s2a_coop_avatar *a);

// target 必须有限；out_pos/out_yaw 为平滑后的本帧值（可为 NULL）。
void s2a_coop_avatar_step(s2a_coop_avatar *a, const float target[3], float target_yaw,
                          uint64_t now_ns, float out_pos[3], float *out_yaw);

// W1：对端替身是否应显示（参考 avatar.inc show 条件）：
// 本机在世界内、收到对端状态且年龄 < 3 s、对端 IN_WORLD（flags bit0）、位置非原点（|x|+|y|+|z| > 1）、
// 本机区域 CRC 与对端区域 CRC 相等且非 0。不满足时调用方应删除/隐藏替身并清掉战斗轨迹。
int s2a_coop_avatar_visible(int local_in_world, int got_remote, int age_ms, uint32_t remote_flags,
                            const float remote_pos[3], uint32_t local_area, uint32_t remote_area);

#endif
