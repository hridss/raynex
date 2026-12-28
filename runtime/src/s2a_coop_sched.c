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
    *next_ns = now_ns + interval_ns;   // 从当前时刻重新计时：只发最新样本，不追补错过的周期
    return 1;
}

unsigned s2a_coop_sched_due(s2a_coop_sched *s, uint64_t now_ns) {
    unsigned due_bits = 0;
    if (due(&s->next_state_ns, now_ns, S2A_COOP_STATE_INTERVAL_NS)) due_bits |= S2A_COOP_DUE_STATE;
    if (due(&s->next_name_ns, now_ns, S2A_COOP_NAME_INTERVAL_NS)) due_bits |= S2A_COOP_DUE_NAME;
    return due_bits;
}
