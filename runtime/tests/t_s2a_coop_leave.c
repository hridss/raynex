// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// B2 跟随对端离开副本：目标点选择（神兽入口 / 已通过神庙的出口台 / 出口电梯）。
#include "../src/s2a_coop_leave.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    float out[3] = {0, 0, 0};

    CHECK(s2a_coop_leave_target("CDungeon/Dungeon001", 0, 0, NULL, 1, (const float[3]){10, 20, 30}, out) ==
              S2A_COOP_LEAVE_LIFT && out[0] == 10 && out[1] == 21.5f && out[2] == 30,
          "未通过的神庙 → 出口电梯上方 1.5 m");

    CHECK(s2a_coop_leave_target("MainField/foo", 0, 0, NULL, 1, (const float[3]){1, 2, 3}, out) ==
              S2A_COOP_LEAVE_LIFT && out[1] == 3.5f,
          "野外副本 → 出口电梯");

    CHECK(s2a_coop_leave_target("CDungeon/Dungeon042", 1, 1, (const float[3]){4, 5, 6}, 1,
                                (const float[3]){9, 9, 9}, out) == S2A_COOP_LEAVE_EXIT &&
              out[0] == 4 && out[1] == 5.5f && out[2] == 6,
          "已通过的神庙 → 出口台（优先于电梯）");

    CHECK(s2a_coop_leave_target("CDungeon/Dungeon042", 1, 0, NULL, 1, (const float[3]){9, 9, 9}, out) ==
              S2A_COOP_LEAVE_NONE,
          "已通过但出口台未加载 → 不动（不退到电梯）");

    CHECK(s2a_coop_leave_target("MainFieldDungeon/RemainsWater", 0, 0, NULL, 0, NULL, out) ==
              S2A_COOP_LEAVE_BEAST && out[0] == 48.0f && out[1] == 6.3f && out[2] == 3.0f,
          "神兽 Water → 入口点");
    CHECK(s2a_coop_leave_target("MainFieldDungeon/RemainsFire", 0, 0, NULL, 0, NULL, out) ==
              S2A_COOP_LEAVE_BEAST && out[1] == 16.8f,
          "神兽 Fire → 入口点");
    CHECK(s2a_coop_leave_target("MainFieldDungeon/RemainsNaboris", 0, 0, NULL, 1, (const float[3]){1, 1, 1}, out) ==
              S2A_COOP_LEAVE_NONE,
          "未列出的神兽 → 不动（不猜位置，也不退回电梯）");

    CHECK(s2a_coop_leave_target(NULL, 0, 1, (const float[3]){1, 1, 1}, 1, (const float[3]){1, 1, 1}, out) ==
              S2A_COOP_LEAVE_NONE,
          "空区域名 → 不动");
    CHECK(s2a_coop_leave_target("CDungeon/Dungeon001", 0, 0, NULL, 0, NULL, out) == S2A_COOP_LEAVE_NONE,
          "电梯未加载 → 不动");
    CHECK(s2a_coop_leave_target("CDungeon/Dungeon001", 0, 0, NULL, 1, (const float[3]){1, 2, 3}, NULL) ==
              S2A_COOP_LEAVE_NONE,
          "没有输出缓冲 → 不动");

    // 名字里的 Dungeon 必须出现在最后一段，别把 MainFieldDungeon 当成神庙
    CHECK(s2a_coop_leave_target("MainFieldDungeon/Foo", 1, 1, (const float[3]){2, 2, 2}, 1,
                                (const float[3]){3, 3, 3}, out) == S2A_COOP_LEAVE_LIFT,
          "MainFieldDungeon 非神庙名不走出柜台");

    if (fails) { printf("✗ t_s2a_coop_leave：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_leave\n");
    return 0;
}
