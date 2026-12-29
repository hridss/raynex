// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// B3 对端开箱失败关箱：区域 / 已开 / 正在开 / 未加载 四种不动的判定，以及唯一允许关的分支。
#include "../src/s2a_coop_chest.h"

#include <stdio.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    const uint32_t A = 0x1234abcd, B = 0x4321dcba;

    CHECK(s2a_coop_chest_shut_decide(A, A, 0, 0, 1) == S2A_COOP_CHEST_APPLY, "同区域、没开过、不在开 → 关");
    CHECK(s2a_coop_chest_shut_decide(A, B, 0, 0, 1) == S2A_COOP_CHEST_SKIP_AREA, "跨区域 → 不动");
    CHECK(s2a_coop_chest_shut_decide(0, A, 0, 0, 1) == S2A_COOP_CHEST_SKIP_AREA, "事件区域缺失 → 不动");
    CHECK(s2a_coop_chest_shut_decide(A, 0, 0, 0, 1) == S2A_COOP_CHEST_SKIP_AREA, "本机区域未知 → 不动");
    CHECK(s2a_coop_chest_shut_decide(A, A, 0, 0, 0) == S2A_COOP_CHEST_SKIP_NOT_LOADED, "本机没加载箱子 → 不动");
    CHECK(s2a_coop_chest_shut_decide(A, A, 1, 0, 1) == S2A_COOP_CHEST_SKIP_OPENED, "本机已开 → 保持打开");
    CHECK(s2a_coop_chest_shut_decide(A, A, 0, 1, 1) == S2A_COOP_CHEST_SKIP_SELF, "本机正在开 → 不动");
    CHECK(s2a_coop_chest_shut_decide(A, A, 1, 1, 1) == S2A_COOP_CHEST_SKIP_OPENED, "已开优先于正在开");
    CHECK(s2a_coop_chest_shut_decide(A, A, 1, 1, 0) == S2A_COOP_CHEST_SKIP_NOT_LOADED, "没加载优先于已开");

    if (fails) { printf("✗ t_s2a_coop_chest：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_chest\n");
    return 0;
}
