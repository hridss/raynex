// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// B8 望远镜指点标记表：每人一处（新点替换）、按 owner+id 撤销、到点过期、表满不覆盖别人。
#include "../src/s2a_coop_ping.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

static s2a_coop_ping mk(int what, int owner, int id, int secs, float x) {
    s2a_coop_ping e;
    memset(&e, 0, sizeof e);
    e.what = (uint8_t)what;
    e.owner = (uint8_t)owner;
    e.id = (uint16_t)id;
    e.area = 0x1234;
    if (what == S2A_COOP_PING_ADD) {
        e.pos[0] = x;
        e.pos[1] = 1;
        e.pos[2] = 2;
        e.secs = (uint16_t)secs;
    }
    return e;
}

int main(void) {
    s2a_coop_pings p;
    s2a_coop_pings_init(&p);
    const uint64_t T = 1000000000ull;

    s2a_coop_ping a = mk(S2A_COOP_PING_ADD, 1, 10, 60, 5.0f);
    CHECK(s2a_coop_pings_apply(&p, &a, T) == 1 && s2a_coop_pings_count(&p) == 1, "ADD 一处");
    CHECK(s2a_coop_pings_at(&p, 0) && s2a_coop_pings_at(&p, 0)->owner == 1 && s2a_coop_pings_at(&p, 0)->pos[0] == 5.0f,
          "取到标记");
    CHECK(s2a_coop_pings_at(&p, 1) == NULL, "越界返回空");

    s2a_coop_ping b = mk(S2A_COOP_PING_ADD, 1, 11, 60, 9.0f);
    CHECK(s2a_coop_pings_apply(&p, &b, T + 1) == 1 && s2a_coop_pings_count(&p) == 1 &&
              s2a_coop_pings_at(&p, 0)->id == 11 && s2a_coop_pings_at(&p, 0)->pos[0] == 9.0f,
          "同一玩家新点替换旧点");

    s2a_coop_ping c = mk(S2A_COOP_PING_ADD, 2, 20, 30, -3.0f);
    CHECK(s2a_coop_pings_apply(&p, &c, T + 2) == 1 && s2a_coop_pings_count(&p) == 2, "另一个玩家各一处");

    s2a_coop_ping del_wrong = mk(S2A_COOP_PING_DEL, 1, 99, 0, 0);
    CHECK(s2a_coop_pings_apply(&p, &del_wrong, T + 3) == 0 && s2a_coop_pings_count(&p) == 2, "撤销 id 不符不删");

    s2a_coop_ping del = mk(S2A_COOP_PING_DEL, 1, 11, 0, 0);
    CHECK(s2a_coop_pings_apply(&p, &del, T + 4) == 1 && s2a_coop_pings_count(&p) == 1, "撤销本人的点");
    CHECK(s2a_coop_pings_apply(&p, &del, T + 5) == 0, "重复撤销不报变化");

    // 过期：owner 2 的 30 秒点
    CHECK(s2a_coop_pings_expire(&p, T + 2 + 30000000000ull) == 1 && s2a_coop_pings_count(&p) == 0, "到点自动消失");
    CHECK(s2a_coop_pings_expire(&p, T + 99999999999ull) == 0, "已空再清为 0");

    // 非法包
    s2a_coop_ping bad = mk(S2A_COOP_PING_ADD, 1, 0, 60, 1.0f);
    CHECK(s2a_coop_pings_apply(&p, &bad, T) == 0, "id=0 的 ADD 拒绝");
    bad = mk(S2A_COOP_PING_ADD, 1, 5, 0, 1.0f);
    CHECK(s2a_coop_pings_apply(&p, &bad, T) == 0, "secs=0 的 ADD 拒绝");

    // 表满：8 个玩家各一处后第 9 个（越界 owner 被 ok 拒掉，这里改用同 owner 替换验证不挤占）
    s2a_coop_pings_init(&p);
    for (int i = 0; i < S2A_COOP_PING_MAX; i++) {
        s2a_coop_ping e = mk(S2A_COOP_PING_ADD, i, 100 + i, 60, (float)i);
        CHECK(s2a_coop_pings_apply(&p, &e, T) == 1, "8 人逐个加入");
    }
    CHECK(s2a_coop_pings_count(&p) == 8, "表正好放满 8 个");
    s2a_coop_ping again = mk(S2A_COOP_PING_ADD, 3, 200, 60, 33.0f);
    CHECK(s2a_coop_pings_apply(&p, &again, T + 1) == 1 && s2a_coop_pings_count(&p) == 8, "满表时本人新点仍替换");

    if (fails) { printf("✗ t_s2a_coop_ping：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_ping\n");
    return 0;
}
