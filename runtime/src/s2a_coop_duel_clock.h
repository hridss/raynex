// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D2/D3 决斗时钟探测（RXD1 CLOCK 12）：客户端 t1 发、房主 t2 收 / t3 回、客户端 t4 收；
// 取往返最小的一次样本估算本机→房主时钟偏移，把本机毫秒映射到房主 tick。纯逻辑，不发包。
#ifndef S2A_COOP_DUEL_CLOCK_H
#define S2A_COOP_DUEL_CLOCK_H

#include <stdint.h>

typedef struct {
    int valid;
    int64_t offset_ms;   // host_ms - local_ms
    uint64_t rtt_ms;
    uint32_t samples;
} s2a_coop_duel_clock;

void s2a_coop_duel_clock_init(s2a_coop_duel_clock *c);
// 一次样本：t1/t2/t3/t4 毫秒；t1<=t2<=t3<=t4 且往返非负才接受。返回 1 接受，0 拒绝。
int s2a_coop_duel_clock_sample(s2a_coop_duel_clock *c, uint64_t t1, uint64_t t2, uint64_t t3, uint64_t t4);
// 本机毫秒 → 房主毫秒（未校时返回本机值）。
uint64_t s2a_coop_duel_clock_host_ms(const s2a_coop_duel_clock *c, uint64_t local_ms);
// 本机毫秒 → 房主 tick（tick_hz 非 0）；未校时按本机时间。
uint32_t s2a_coop_duel_clock_tick(const s2a_coop_duel_clock *c, uint64_t local_ms, uint32_t tick_hz);

#endif
