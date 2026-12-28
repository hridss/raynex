// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "../src/s2a_coop_duel_clock.h"

#include <stdio.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    s2a_coop_duel_clock c;
    s2a_coop_duel_clock_init(&c);
    CHECK(!c.valid && s2a_coop_duel_clock_host_ms(&c, 100) == 100, "未校时按本机时间");
    // 对称 10 ms 单程：t1=1000 t2=1010 t3=1010 t4=1020
    CHECK(s2a_coop_duel_clock_sample(&c, 1000, 1010, 1010, 1020) == 1 && c.valid && c.offset_ms == 0 &&
          c.rtt_ms == 20 && c.samples == 1, "对称样本 offset 0 / rtt 20");
    // 房主时钟快 100 ms：t1=2000 t2=2110 t3=2110 t4=2020 → offset 100
    CHECK(s2a_coop_duel_clock_sample(&c, 2000, 2110, 2110, 2020) == 1 && c.offset_ms == 100 &&
          s2a_coop_duel_clock_host_ms(&c, 2000) == 2100, "房主快 100 ms");
    // 更差的 RTT 不接受
    CHECK(s2a_coop_duel_clock_sample(&c, 3000, 3110, 3110, 3320) == 0 && c.offset_ms == 100, "更差样本拒绝");
    // 更小 RTT 可更新
    CHECK(s2a_coop_duel_clock_sample(&c, 4000, 4105, 4105, 4010) == 1 && c.offset_ms == 100 && c.rtt_ms == 10,
          "更小 RTT 更新");
    // 非法顺序 / 负往返
    CHECK(s2a_coop_duel_clock_sample(&c, 10, 10, 9, 20) == 0, "t3<t2 拒绝");
    CHECK(s2a_coop_duel_clock_sample(&c, 10, 20, 20, 9) == 0, "t4<t1 拒绝");
    CHECK(s2a_coop_duel_clock_sample(&c, 10, 30, 20, 40) == 0, "t3<t2 拒绝（乱序）");
    CHECK(s2a_coop_duel_clock_sample(&c, 10, 20, 30, 15) == 0, "负往返拒绝");
    // tick 映射
    CHECK(s2a_coop_duel_clock_tick(&c, 1000, 30) == ((1000 + 100) * 30 / 1000), "tick 映射");
    CHECK(s2a_coop_duel_clock_tick(&c, 1000, 0) == 0, "tick_hz 0");
    s2a_coop_duel_clock_init(&c);
    CHECK(s2a_coop_duel_clock_tick(&c, 1000, 30) == 30, "未校时按本机 tick");

    if (fails) { printf("✗ t_s2a_coop_duel_clock：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_duel_clock\n");
    return 0;
}
