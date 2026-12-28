// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// co-op 发送调度单测：虚拟时钟按 30/60/120 Hz 帧推进 10 秒，核对发送次数、间隔和暂停恢复。
#include "../src/s2a_coop_sched.h"

#include <stdint.h>
#include <stdio.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

static void run(uint64_t hz, unsigned *states, unsigned *names, uint64_t *min_gap, uint64_t *max_gap) {
    s2a_coop_sched sched;
    s2a_coop_sched_reset(&sched, 0);
    *states = *names = 0;
    *min_gap = UINT64_MAX;
    *max_gap = 0;
    uint64_t last = 0;
    int have_last = 0;
    for (uint64_t f = 0; f < 10 * hz; f++) {
        uint64_t now = f * 1000000000ull / hz;
        unsigned due = s2a_coop_sched_due(&sched, now);
        if (due & S2A_COOP_DUE_STATE) {
            (*states)++;
            if (have_last) {
                uint64_t gap = now - last;
                if (gap < *min_gap) *min_gap = gap;
                if (gap > *max_gap) *max_gap = gap;
            }
            last = now;
            have_last = 1;
        }
        if (due & S2A_COOP_DUE_NAME) (*names)++;
    }
}

int main(void) {
    unsigned states, names;
    uint64_t min_gap, max_gap;

    // t=0 首发状态与名册；之后按 50 ms / 500 ms 到点，一帧最多各一份。
    {
        s2a_coop_sched s;
        s2a_coop_sched_reset(&s, 0);
        CHECK(s2a_coop_sched_due(&s, 0) == (S2A_COOP_DUE_STATE | S2A_COOP_DUE_NAME), "t=0 首发状态和名册");
        CHECK(s2a_coop_sched_due(&s, 0) == 0, "同一时刻不重复发送");
        CHECK(s2a_coop_sched_due(&s, 49999999ull) == 0, "50 ms 前不发送");
        CHECK(s2a_coop_sched_due(&s, 50000000ull) == S2A_COOP_DUE_STATE, "50 ms 发状态");
        CHECK(s2a_coop_sched_due(&s, 500000000ull) == (S2A_COOP_DUE_STATE | S2A_COOP_DUE_NAME),
              "500 ms 发状态和名册");
    }

    // 起局 / 重连从当前时刻重新计时，首帧立即发一份。
    {
        s2a_coop_sched s;
        s2a_coop_sched_reset(&s, 5000000000ull);
        CHECK(s2a_coop_sched_due(&s, 5000000000ull) == (S2A_COOP_DUE_STATE | S2A_COOP_DUE_NAME), "reset 到指定时刻后首帧发送");
        CHECK(s2a_coop_sched_due(&s, 5000000000ull) == 0, "reset 后同一时刻不重复");
    }

    // 暂停 2 秒后恢复：只发一次当前样本，不追补错过的 40 个周期。
    {
        s2a_coop_sched s;
        s2a_coop_sched_reset(&s, 0);
        CHECK(s2a_coop_sched_due(&s, 0) == (S2A_COOP_DUE_STATE | S2A_COOP_DUE_NAME), "暂停前首发");
        CHECK(s2a_coop_sched_due(&s, 2000000000ull) == (S2A_COOP_DUE_STATE | S2A_COOP_DUE_NAME), "2 秒后恢复只发一份");
        CHECK(s2a_coop_sched_due(&s, 2000000001ull) == 0, "恢复后不突发");
        CHECK(s2a_coop_sched_due(&s, 2050000000ull) == S2A_COOP_DUE_STATE, "恢复后按 50 ms 继续状态");
    }

    // 10 秒窗口：状态目标 20 Hz，名册 2 Hz；30 Hz 帧下 50 ms 周期只能隔帧发。
    {
        run(30, &states, &names, &min_gap, &max_gap);
        CHECK(states == 150, "30 Hz：10 秒 150 个状态（每帧 33.3 ms，50 ms 周期隔帧）");
        CHECK(names == 20, "30 Hz：10 秒 20 个名册");
        CHECK(min_gap >= 66000000ull && max_gap <= 67000000ull, "30 Hz：状态间隔约 66.7 ms，无突发");
    }
    {
        run(60, &states, &names, &min_gap, &max_gap);
        CHECK(states == 200, "60 Hz：10 秒 200 个状态");
        CHECK(names == 20, "60 Hz：10 秒 20 个名册");
        CHECK(min_gap >= 49000000ull && max_gap <= 51000000ull, "60 Hz：状态间隔约 50 ms");
    }
    {
        run(120, &states, &names, &min_gap, &max_gap);
        CHECK(states == 200, "120 Hz：10 秒 200 个状态");
        CHECK(names == 20, "120 Hz：10 秒 20 个名册");
        CHECK(min_gap >= 49000000ull && max_gap <= 51000000ull, "120 Hz：状态间隔约 50 ms");
    }

    if (fails) { printf("✗ t_s2a_coop_sched：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_sched\n");
    return 0;
}
