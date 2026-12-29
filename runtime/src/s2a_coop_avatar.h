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

// W1 对端替身重建节流（参考 avatar.inc show 条件之后的再建判断）：
// 游戏删掉替身（死亡 / Game Over 重载 / 区域加载）后可以再建，但重建出来的替身要是马上又被删，就是这里建不住 ——
// 实测：死一次之后「建 → 被删」每帧循环，主循环里每帧创建一个 Link actor，画面卡死。
// 按 1 s / 2 s / 4 s 的窗口限次（1 次 / 3 次 / 6 次），满了停一个窗口再自动恢复；首次建不节流。
// 建出来活了不到 1 s 又被删（建不住）时，过了 6 次就不再按窗口放行 —— 否则每秒放行一次、游戏那批 Actor 一秒即回收，又会转成慢速循环。
// 调用方在对端不可见 / 切区时清零计数，恢复显示后重新从第一次起算。
// 参数：drops = 本窗口内已被删次数（跨窗口时由本函数清 0，drops_out 回写）；alive_ms = 上一个替身活了多久（-1 = 不知道，< 0 按「建得住」）。
// 返回 1 = 可以建；0 = 这次先不建（until_ns 给出暂停到什么时候）。纯函数，t_s2a_coop_avatar 覆盖。
#define S2A_AVATAR_RECREATE_FAST 1
#define S2A_AVATAR_RECREATE_MID 3
#define S2A_AVATAR_RECREATE_SLOW 6
#define S2A_AVATAR_RECREATE_WINDOW_1 1000
#define S2A_AVATAR_RECREATE_WINDOW_2 2000
#define S2A_AVATAR_RECREATE_WINDOW_3 4000
#define S2A_AVATAR_RECREATE_MAX 6
int s2a_coop_avatar_recreate_ok(uint64_t now_ns, int alive_ms, int drops, uint64_t last_drop_ns, int *drops_out,
                                uint64_t *until_ns);

#endif
