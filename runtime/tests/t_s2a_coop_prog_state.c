// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W6 进度幂等键表：新键去重、空/过长/满表拒绝、代次变化清空、同代次不清。
#include "../src/s2a_coop_prog_state.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    static s2a_coop_prog_state s;
    s2a_coop_prog_state_init(&s, 7);
    CHECK(s.gen == 7 && s.n == 0, "初始化");
    CHECK(s2a_coop_prog_state_mark(&s, "chest:Main:01") == 1, "新键记入");
    CHECK(s2a_coop_prog_state_mark(&s, "chest:Main:01") == 0 && s.n == 1, "重复键不再记入");
    CHECK(s2a_coop_prog_state_has(&s, "chest:Main:01") && !s2a_coop_prog_state_has(&s, "chest:Main:02"), "has 查询");
    CHECK(s2a_coop_prog_state_mark(&s, "") == 0 && s2a_coop_prog_state_mark(&s, NULL) == 0, "空键拒绝");

    char longkey[S2A_COOP_PROG_KEY + 8];
    memset(longkey, 'a', sizeof longkey - 1);
    longkey[sizeof longkey - 1] = 0;
    CHECK(s2a_coop_prog_state_mark(&s, longkey) == 0, "超长键拒绝");
    memset(longkey, 'b', S2A_COOP_PROG_KEY - 1);
    longkey[S2A_COOP_PROG_KEY - 1] = 0;
    CHECK(s2a_coop_prog_state_mark(&s, longkey) == 1 && s2a_coop_prog_state_has(&s, longkey), "最长边界键接受");

    s2a_coop_prog_state_generation(&s, 7);
    CHECK(s.n == 2 && s2a_coop_prog_state_has(&s, "chest:Main:01"), "同代次不清空");
    s2a_coop_prog_state_generation(&s, 8);
    CHECK(s.gen == 8 && s.n == 0 && !s2a_coop_prog_state_has(&s, "chest:Main:01"), "换代次清空");

    static s2a_coop_prog_state full;
    s2a_coop_prog_state_init(&full, 1);
    char k[32];
    for (int i = 0; i < S2A_COOP_PROG_MAX; i++) {
        snprintf(k, sizeof k, "switch:%d", i);
        CHECK(s2a_coop_prog_state_mark(&full, k) == 1, "填满表");
    }
    CHECK(full.n == S2A_COOP_PROG_MAX, "满表计数");
    CHECK(s2a_coop_prog_state_mark(&full, "overflow") == 0, "满表后新键拒绝");
    CHECK(s2a_coop_prog_state_mark(&full, "switch:0") == 0 && s2a_coop_prog_state_has(&full, "switch:0"), "满表仍可查到旧键");
    s2a_coop_prog_state_generation(&full, 2);
    CHECK(full.n == 0 && s2a_coop_prog_state_mark(&full, "overflow") == 1, "换代后重新可写");

    if (fails) { printf("✗ t_s2a_coop_prog_state：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_prog_state\n");
    return 0;
}
