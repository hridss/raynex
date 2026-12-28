// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D3 房主姿态裁决：接收双方 POSE（RXD1 type 5 负载字段），按 F2 胶囊几何（足点 +0.25..1.50 m，r 0.45）做
// 上帧→本帧 4 步扫掠，只判普通挥砍（anim=1、刀有效 bit0）、区域/装备集匹配；盾牌正面（bit1 + 面向点积 > 0.26）
// 判格挡；同一扩展动作实例只产生一次接触；缺失/过期/跨区/装备不符不判分。结果交给房主裁决队列。
#ifndef S2A_COOP_DUEL_ARBITER_H
#define S2A_COOP_DUEL_ARBITER_H

#include <stdint.h>
#include "s2a_coop_duel_host.h"

typedef struct {
    int valid;
    uint32_t tick, sample_seq, ext_instance, area;
    uint16_t equip_set, anim, flags;
    float foot[3], root[3], tip[3], facing[3];
    uint8_t seat;
} s2a_duel_pose;

typedef struct {
    s2a_coop_duel_host *host;
    s2a_duel_pose last[2];
    int have[2];
    uint32_t judged_instance[2];
    int judged_valid[2];
    int contacts, blocks, misses, dropped_invalid, dropped_gap, dropped_stale;
} s2a_coop_duel_arbiter;

void s2a_coop_duel_arbiter_init(s2a_coop_duel_arbiter *a, s2a_coop_duel_host *host);
// 喂一帧 POSE（来自 seat；帧头 tick/seat 已拆出）：返回 0 无接触/未判定，1 已入队格挡，2 已入队命中，-1 数据无效丢弃。
int s2a_coop_duel_arbiter_pose(s2a_coop_duel_arbiter *a, uint8_t seat, const s2a_duel_msg *pose, uint32_t tick,
                               uint64_t now_ms);

#endif
