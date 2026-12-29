// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// B3 对端开箱失败把箱子关回去（COOP_EV_CHEST_SHUT 23）的落地判定。纯逻辑：不读游戏内存。
// 参考 gate.inc chest_shut_ev 的取舍：
//   区域不符 → 不动；本机这个箱子已经开了 → 保持打开；本机正在开它 → 不动；
//   本机没加载这个箱子 → 不动；其余才关（清跳 AI 位 + 播 Close）。
#ifndef S2A_COOP_CHEST_H
#define S2A_COOP_CHEST_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    S2A_COOP_CHEST_APPLY = 0,        // 可以关
    S2A_COOP_CHEST_SKIP_AREA,        // 不在同一区域
    S2A_COOP_CHEST_SKIP_OPENED,      // 本机已开，保持打开
    S2A_COOP_CHEST_SKIP_SELF,        // 本机正在开这个箱子
    S2A_COOP_CHEST_SKIP_NOT_LOADED,  // 本机没加载这个箱子
};

// event_area/local_area 为区域 CRC；flag_open = 世界旗标已置位；self_opening = 本机正在开它；
// actor_loaded = 按 HashId 找到了 actor。返回 S2A_COOP_CHEST_*。
int s2a_coop_chest_shut_decide(uint32_t event_area, uint32_t local_area, int flag_open, int self_opening,
                               int actor_loaded);

#ifdef __cplusplus
}
#endif

#endif
