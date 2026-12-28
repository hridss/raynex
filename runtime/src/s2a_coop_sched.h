// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// co-op 发送调度：纯值、单调时间、只发最新样本。由 s2a_coop_net.c 在帧回调里驱动。
#ifndef S2A_COOP_SCHED_H
#define S2A_COOP_SCHED_H

#include <stdint.h>

#define S2A_COOP_STATE_INTERVAL_NS 50000000ull    // 状态 50 ms（20 Hz）
#define S2A_COOP_NAME_INTERVAL_NS 500000000ull    // 名册 500 ms（2 Hz）

enum { S2A_COOP_DUE_STATE = 1, S2A_COOP_DUE_NAME = 2 };

typedef struct {
    uint64_t next_state_ns, next_name_ns;
} s2a_coop_sched;

// 起局 / 重连时调用：下一帧立即发一次状态和名册。
void s2a_coop_sched_reset(s2a_coop_sched *s, uint64_t now_ns);

// 到点返回 S2A_COOP_DUE_* 位；每次最多各发一份，错过的周期不追补。
unsigned s2a_coop_sched_due(s2a_coop_sched *s, uint64_t now_ns);

#endif
