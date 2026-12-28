// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "../src/s2a_coop_owner.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

static void set(s2a_coop_owner_player p[8], int i, int present, uint32_t area, float x, float z) {
    p[i].present = present; p[i].area = area; p[i].pos[0] = x; p[i].pos[1] = 0; p[i].pos[2] = z;
}

int main(void) {
    s2a_coop_owner_player p[8];
    memset(p, 0, sizeof p);
    float e[3] = {0, 0, 0};
    CHECK(s2a_coop_owner_pick(p, 7, e) == -1, "无玩家不归属");
    set(p, 0, 1, 7, 100, 0);
    set(p, 1, 1, 7, 10, 0);
    set(p, 2, 1, 8, 1, 0);   // 不同区，更近也不选
    set(p, 7, 1, 7, 20, 0);
    CHECK(s2a_coop_owner_pick(p, 7, e) == 1, "同区最近玩家");
    e[2] = 25;
    set(p, 7, 1, 7, 0, 25);
    CHECK(s2a_coop_owner_pick(p, 7, e) == 7, "位置移动后换最近");
    set(p, 1, 1, 7, 0, 20);
    set(p, 7, 1, 7, 0, 20);
    CHECK(s2a_coop_owner_pick(p, 7, e) == 1, "同距离取更小席位");
    set(p, 1, 0, 7, 0, 0);
    CHECK(s2a_coop_owner_pick(p, 7, e) == 7, "离房后换人");
    set(p, 7, 1, 8, 20, 0);
    CHECK(s2a_coop_owner_pick(p, 7, e) == 0, "剩房主同区");
    set(p, 0, 1, 8, 100, 0);
    CHECK(s2a_coop_owner_pick(p, 7, e) == -1, "都不同区不归属");
    e[0] = NAN;
    set(p, 0, 1, 7, 100, 0);
    CHECK(s2a_coop_owner_pick(p, 7, e) == -1, "敌人位置非有限不归属");
    CHECK(s2a_coop_owner_pick(p, 0, (float[3]){0, 0, 0}) == -1, "area 0 不归属");

    if (fails) { printf("✗ t_s2a_coop_owner：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_owner\n");
    return 0;
}
