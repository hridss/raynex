// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// co-op 发送调度：纯值，便于用虚拟时钟单测。
#include "s2a_coop_sched.h"

void s2a_coop_sched_reset(s2a_coop_sched *s, uint64_t now_ns) {
    s->next_state_ns = now_ns;
    s->next_name_ns = now_ns;
}

static int due(uint64_t *next_ns, uint64_t now_ns, uint64_t interval_ns) {
    if (now_ns < *next_ns) return 0;
    // 30 fps 下从实际发送帧起算会把每个 50 ms 周期都延长到两帧。
    // 保留起局相位，跳到当前时刻之后的第一个周期，只发送最新样本。
    uint64_t late_ns = (now_ns - *next_ns) % interval_ns;
    *next_ns = now_ns + (interval_ns - late_ns);
    return 1;
}

unsigned s2a_coop_sched_due(s2a_coop_sched *s, uint64_t now_ns) {
    unsigned due_bits = 0;
    if (due(&s->next_state_ns, now_ns, S2A_COOP_STATE_INTERVAL_NS)) due_bits |= S2A_COOP_DUE_STATE;
    if (due(&s->next_name_ns, now_ns, S2A_COOP_NAME_INTERVAL_NS)) due_bits |= S2A_COOP_DUE_NAME;
    return due_bits;
}
