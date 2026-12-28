// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W7 倒地 / 复活 / 共享死亡状态（COOP_EV_REVIVE 39 的离线语义，参考 downed.inc / revive 事件）：
// DOWNED 给发送者一个倒计时；UP 让发送者站起；REVIVE 让目标站起；DIE 是共享命运（所有席位死亡）。
// 倒计时到点仍未复活即死亡；状态按席位保存，不触碰游戏生命，游戏写入由适配层后续接。
#ifndef S2A_COOP_REVIVE_STATE_H
#define S2A_COOP_REVIVE_STATE_H

#include <stdint.h>
#include "s2a_coop_misc_events.h"

#define S2A_COOP_DOWN_MAX S2A_COOP_MAX_PLAYERS

typedef struct {
    uint8_t downed;      // 倒地等待复活
    uint8_t dead;        // 已死亡（倒计时超时或共享死亡）
    uint8_t seconds;     // 本次倒地允许复活的秒数
    uint64_t deadline_ms;
} s2a_coop_down_slot;

typedef struct {
    s2a_coop_down_slot p[S2A_COOP_DOWN_MAX];
    int n;
    uint32_t expired;    // 累计倒计时超时次数
} s2a_coop_down;

void s2a_coop_down_init(s2a_coop_down *d, int players);
// 应用一条 REVIVE 事件；from 是事件发送席位。返回 1 已应用，0 忽略（非法 / 席位越界 / 重复的终态）。
int s2a_coop_down_apply(s2a_coop_down *d, const s2a_coop_revive *e, uint8_t from, uint64_t now_ms);
// 推进倒计时：到点仍未复活的倒地者标为死亡；返回本次死亡人数。
int s2a_coop_down_tick(s2a_coop_down *d, uint64_t now_ms);
int s2a_coop_down_can_revive(const s2a_coop_down *d, uint8_t target);
// 剩余毫秒；非倒地返回 0。
uint64_t s2a_coop_down_remaining_ms(const s2a_coop_down *d, uint8_t target, uint64_t now_ms);

#endif
