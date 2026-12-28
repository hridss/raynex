// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W4 世界时间 / 天气 / 月相 / 血月 / 休息权威模型。
#include "../src/s2a_coop_world_state.h"

#include <math.h>
#include <stdio.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    s2a_coop_world w;
    s2a_coop_world_init(&w);
    CHECK(w.hour == -1.0f && !w.host_valid, "初始未收到房主状态");
    CHECK(s2a_coop_world_apply_host(&w, 10.5f, 2, 7, 0, 5, 0) == 0 && !w.host_valid, "非房主状态忽略");
    CHECK(s2a_coop_world_apply_host(&w, 10.5f, 2, 7, 0, 5, 1) == 1 && w.host_valid && w.rev == 5 &&
          w.hour == 10.5f && w.weather == 2 && w.moon_day == 7, "应用房主状态");
    CHECK(s2a_coop_world_apply_host(&w, 11.0f, 3, 8, 0, 4, 1) == 0 && w.hour == 10.5f, "旧修订不回退");
    CHECK(s2a_coop_world_apply_host(&w, 11.0f, 3, 8, 0, 5, 1) == 0, "同修订不重复改");
    CHECK(s2a_coop_world_apply_host(&w, NAN, 0, 0, 0, 6, 1) == 0, "非有限小时拒绝");
    CHECK(s2a_coop_world_apply_host(&w, 25, 0, 0, 0, 6, 1) == 0, "小时越界拒绝");
    CHECK(s2a_coop_world_apply_host(&w, 12.0f, 1, 8, 2, 6, 1) == 0, "血月标记非 0/1 拒绝");

    // 血月只结算一次
    CHECK(s2a_coop_world_apply_host(&w, 23.0f, 1, 8, 1, 6, 1) == 1, "血月修订 6");
    CHECK(s2a_coop_world_bloodmoon_new(&w) == 1, "修订 6 血月首次结算");
    CHECK(s2a_coop_world_bloodmoon_new(&w) == 0, "同修订不重复结算");
    CHECK(s2a_coop_world_apply_host(&w, 23.5f, 1, 8, 0, 7, 1) == 1 &&
          s2a_coop_world_bloodmoon_new(&w) == 0, "血月结束不结算");
    CHECK(s2a_coop_world_apply_host(&w, 0.5f, 1, 9, 1, 8, 1) == 1 &&
          s2a_coop_world_bloodmoon_new(&w) == 1, "下一次血月新修订再次结算");

    // 休息提交
    CHECK(s2a_coop_world_rest_commit(&w, 6, 9, 1) == 0, "非法休息目标拒绝");
    CHECK(s2a_coop_world_rest_commit(&w, 12, 8, 1) == 0, "旧修订休息拒绝");
    CHECK(s2a_coop_world_rest_commit(&w, 21, 9, 0) == 0, "非房主休息拒绝");
    CHECK(s2a_coop_world_rest_commit(&w, 5, 9, 1) == 1 && w.hour == 5.0f && w.rev == 9, "休息到 5 点");
    CHECK(s2a_coop_world_rest_commit(&w, 21, 10, 1) == 1 && w.hour == 21.0f && w.rev == 10, "休息到 21 点");
    CHECK(s2a_coop_world_rest_commit(&w, 12, 11, 1) == 1 && w.hour == 12.0f, "休息到 12 点");

    if (fails) { printf("✗ t_s2a_coop_world_state：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_world_state\n");
    return 0;
}
