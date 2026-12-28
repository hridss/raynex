// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_duel_clock.h"

#include <string.h>

void s2a_coop_duel_clock_init(s2a_coop_duel_clock *c) {
    if (!c) return;
    memset(c, 0, sizeof *c);
}

int s2a_coop_duel_clock_sample(s2a_coop_duel_clock *c, uint64_t t1, uint64_t t2, uint64_t t3, uint64_t t4) {
    if (!c || t1 > t4 || t2 > t3) return 0;   // 本机往返顺序 / 房主处理顺序；两钟不要求同序
    uint64_t rtt = (t4 - t1) - (t3 - t2);
    int64_t offset = ((int64_t)(t2 - t1) + (int64_t)(t3 - t4)) / 2;
    if (c->valid && rtt > c->rtt_ms) return 0;   // 只保留往返更小（更可信）的样本
    c->valid = 1;
    c->offset_ms = offset;
    c->rtt_ms = rtt;
    c->samples++;
    return 1;
}

uint64_t s2a_coop_duel_clock_host_ms(const s2a_coop_duel_clock *c, uint64_t local_ms) {
    if (!c || !c->valid) return local_ms;
    int64_t v = (int64_t)local_ms + c->offset_ms;
    return v < 0 ? 0 : (uint64_t)v;
}

uint32_t s2a_coop_duel_clock_tick(const s2a_coop_duel_clock *c, uint64_t local_ms, uint32_t tick_hz) {
    if (!tick_hz) return 0;
    uint64_t ms = s2a_coop_duel_clock_host_ms(c, local_ms);
    return (uint32_t)((ms * tick_hz) / 1000ull);
}
