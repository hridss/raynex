// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W7 倒地 / 复活 / 共享死亡状态（COOP_EV_REVIVE 39）。
#include "../src/s2a_coop_revive_state.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

static s2a_coop_revive ev(uint8_t what, uint8_t target, uint8_t seconds) {
    s2a_coop_revive e;
    memset(&e, 0, sizeof e);
    e.what = what; e.target = target; e.seconds = seconds;
    return e;
}

int main(void) {
    s2a_coop_down d;
    s2a_coop_down_init(&d, 4);
    CHECK(d.n == 4, "初始化 4 席位");
    s2a_coop_revive e = ev(S2A_COOP_REVIVE_EV_DOWNED, 0, 10);
    CHECK(s2a_coop_down_apply(&d, &e, 1, 1000) == 1 && d.p[1].downed && !d.p[1].dead &&
          s2a_coop_down_remaining_ms(&d, 1, 1000) == 10000 && s2a_coop_down_can_revive(&d, 1),
          "DOWNED 开始 10 s 倒计时");
    CHECK(s2a_coop_down_apply(&d, &e, 1, 2000) == 0, "重复 DOWNED 不重启倒计时");
    CHECK(s2a_coop_down_tick(&d, 10999) == 0 && d.p[1].downed, "未到点不倒");
    CHECK(s2a_coop_down_tick(&d, 11000) == 1 && d.p[1].dead && !d.p[1].downed && d.expired == 1,
          "到点死亡并计数");
    CHECK(s2a_coop_down_can_revive(&d, 1) == 0, "死亡后不可复活");
    CHECK(s2a_coop_down_apply(&d, &e, 1, 12000) == 1 && d.p[1].downed && !d.p[1].dead,
          "倒地的席位可再次倒地");
    s2a_coop_revive up = ev(S2A_COOP_REVIVE_EV_UP, 0, 0);
    CHECK(s2a_coop_down_apply(&d, &up, 1, 13000) == 1 && !d.p[1].downed && !d.p[1].dead,
          "UP 站起");
    CHECK(s2a_coop_down_apply(&d, &up, 1, 14000) == 0, "健康席位重复 UP 忽略");

    // 队友复活：目标必须倒地/死亡
    s2a_coop_revive e2 = ev(S2A_COOP_REVIVE_EV_DOWNED, 0, 5);
    CHECK(s2a_coop_down_apply(&d, &e2, 2, 20000) == 1, "席位 2 倒地");
    s2a_coop_revive rev = ev(S2A_COOP_REVIVE_EV_REVIVE, 2, 0);
    CHECK(s2a_coop_down_apply(&d, &rev, 0, 21000) == 1 && !d.p[2].downed && !d.p[2].dead,
          "席位 0 复活席位 2");
    CHECK(s2a_coop_down_apply(&d, &rev, 0, 22000) == 0, "已站起的目标重复复活忽略");
    rev.target = 9;
    CHECK(s2a_coop_down_apply(&d, &rev, 0, 23000) == 0, "目标越界忽略");

    // 共享死亡
    s2a_coop_down_init(&d, 3);
    s2a_coop_revive down = ev(S2A_COOP_REVIVE_EV_DOWNED, 0, 30);
    s2a_coop_down_apply(&d, &down, 0, 0);
    s2a_coop_down_apply(&d, &down, 1, 0);
    s2a_coop_revive die = ev(S2A_COOP_REVIVE_EV_DIE, 0, 0);
    CHECK(s2a_coop_down_apply(&d, &die, 2, 5000) == 1, "DIE 共享命运");
    CHECK(d.p[0].dead && d.p[1].dead && d.p[2].dead && !d.p[0].downed && !d.p[1].downed, "全部席位死亡、倒地清空");
    CHECK(s2a_coop_down_can_revive(&d, 1) == 0, "共享死亡后不可复活");

    // 非法 / 越界
    CHECK(s2a_coop_down_apply(&d, &die, 9, 6000) == 0, "发送席位越界忽略");
    s2a_coop_revive bad = ev(9, 0, 0);
    CHECK(s2a_coop_down_apply(&d, &bad, 0, 6000) == 0, "非法事件忽略");
    s2a_coop_down_init(&d, 0);
    CHECK(d.n == 1, "至少 1 席位");
    s2a_coop_down_init(&d, 99);
    CHECK(d.n == (int)S2A_COOP_DOWN_MAX, "席位数钳到上限");

    if (fails) { printf("✗ t_s2a_coop_revive_state：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_revive_state\n");
    return 0;
}
