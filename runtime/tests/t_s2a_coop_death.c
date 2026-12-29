// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// B7 倒地 / 复活发送时机：归零才算倒地、只发一次、站起发 UP、再倒地再发。
#include "../src/s2a_coop_death.h"

#include <stdio.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    int sent = 0;

    CHECK(s2a_coop_death_step(&sent, 0, 0) == S2A_COOP_DEATH_NONE && sent == 0, "读档中的 0 生命不算倒地");
    CHECK(s2a_coop_death_step(&sent, 12, 12) == S2A_COOP_DEATH_NONE && sent == 0, "活着不动");
    CHECK(s2a_coop_death_step(&sent, 0, 12) == S2A_COOP_DEATH_DOWNED && sent == 1, "生命归零 → DOWNED");
    CHECK(s2a_coop_death_step(&sent, 0, 0) == S2A_COOP_DEATH_NONE && sent == 1, "倒地中不重复发");
    CHECK(s2a_coop_death_step(&sent, 12, 0) == S2A_COOP_DEATH_UP && sent == 0, "站起来 → UP");
    CHECK(s2a_coop_death_step(&sent, 12, 12) == S2A_COOP_DEATH_NONE && sent == 0, "UP 后不重复发");
    CHECK(s2a_coop_death_step(&sent, 0, 12) == S2A_COOP_DEATH_DOWNED && sent == 1, "再次倒地 → 再发 DOWNED");
    CHECK(s2a_coop_death_step(&sent, 0, 0) == S2A_COOP_DEATH_NONE, "重复的 0 仍不发");

    int sent2 = 1;   // 状态错乱时（已标倒地但生命正常）应发 UP 并复位
    CHECK(s2a_coop_death_step(&sent2, 8, 8) == S2A_COOP_DEATH_UP && sent2 == 0, "已标倒地但生命正常 → UP 并复位");
    CHECK(s2a_coop_death_step(NULL, 0, 12) == S2A_COOP_DEATH_NONE, "空状态不崩");

    // A2/B7 房规 → 事件：0 关不发、2 共享发 DIE、1/3 限时发 DOWNED、未知不发
    CHECK(s2a_coop_death_event(0) == S2A_COOP_DEATH_EV_NONE, "房规 0（关闭）不发事件");
    CHECK(s2a_coop_death_event(2) == S2A_COOP_DEATH_EV_DIE, "房规 2（共享）发 DIE");
    CHECK(s2a_coop_death_event(1) == S2A_COOP_DEATH_EV_DOWNED, "房规 1（限时）发 DOWNED");
    CHECK(s2a_coop_death_event(3) == S2A_COOP_DEATH_EV_DOWNED, "房规 3（限时单人）发 DOWNED");
    CHECK(s2a_coop_death_event(-1) == S2A_COOP_DEATH_EV_NONE, "未收到房规不发事件");
    CHECK(s2a_coop_death_event(9) == S2A_COOP_DEATH_EV_NONE, "越界房规不发事件");

    if (fails) { printf("✗ t_s2a_coop_death：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_death\n");
    return 0;
}
