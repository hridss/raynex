// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "../src/s2a_coop_roster.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    s2a_coop_roster r;
    s2a_coop_roster_init(&r, 0x1234);
    CHECK(s2a_coop_roster_count(&r) == 0, "初始空名册");
    CHECK(s2a_coop_roster_join(&r, 0, 1, "Host", 100) == 1, "房主席位");
    CHECK(s2a_coop_roster_join(&r, 1, 2, "Guest", 100) == 1, "访客席位");
    CHECK(s2a_coop_roster_join(&r, 1, 3, "Dup", 100) == 0, "重复 id 拒绝");
    CHECK(s2a_coop_roster_join(&r, 8, 4, "Bad", 100) == 0, "越界 id 拒绝");
    CHECK(s2a_coop_roster_join(&r, 2, 0, "NoSession", 100) == 0, "session 0 拒绝");
    CHECK(s2a_coop_roster_count(&r) == 2, "两人");
    s2a_coop_roster_player *g = (s2a_coop_roster_player *)s2a_coop_roster_find(&r, 1);
    CHECK(g && g->used && g->session == 2 && !strcmp(g->name, "Guest"), "访客内容");
    float pos[3] = {1, 2, 3};
    CHECK(s2a_coop_roster_update(&r, 1, 2, 0xa553aa86u, pos, 1, 0, 200) == 1 && g->in_world && g->area == 0xa553aa86u &&
          g->pos[2] == 3, "更新区域/位置");
    CHECK(s2a_coop_roster_update(&r, 1, 99, 0, NULL, 0, 0, 200) == 0, "session 不符拒绝");
    CHECK(s2a_coop_roster_update(&r, 9, 2, 0, NULL, 0, 0, 200) == 0, "未知 id 拒绝");
    g->last_ns = 0;
    CHECK(s2a_coop_roster_expire(&r, 0, 5) == 0, "时间回拨不回收");
    CHECK(s2a_coop_roster_expire(&r, 1000, 500) == 1, "超时回收");
    CHECK(s2a_coop_roster_find(&r, 1) == NULL && s2a_coop_roster_count(&r) == 1, "回收后名额释放");
    CHECK(s2a_coop_roster_join(&r, 1, 5, "Again", 1000) == 1, "席位可复用");
    // 满员 8
    for (int id = 2; id < 8; id++) CHECK(s2a_coop_roster_join(&r, (uint8_t)id, (uint64_t)id + 10, "P", 0) == 1, "填满");
    CHECK(s2a_coop_roster_count(&r) == 8, "满员 8");
    CHECK(s2a_coop_roster_join(&r, 7, 99, "Over", 0) == 0, "满员拒绝");
    CHECK(s2a_coop_roster_leave(&r, 0) == 1 && s2a_coop_roster_find(&r, 0) == NULL, "房主也可离房（由上层结束会话）");
    CHECK(s2a_coop_roster_leave(&r, 9) == 0, "越界席位离房忽略");
    CHECK(s2a_coop_roster_leave(&r, 1) == 1 && !s2a_coop_roster_find(&r, 1), "释放席位");
    CHECK(s2a_coop_roster_join(&r, 1, 5, "Again", 2500) == 1, "名额可复用");
    for (int id = 2; id < 8; id++) {
        s2a_coop_roster_player *q = (s2a_coop_roster_player *)s2a_coop_roster_find(&r, (uint8_t)id);
        if (q) q->last_ns = 2500;
    }
    s2a_coop_roster_player *dead = (s2a_coop_roster_player *)s2a_coop_roster_find(&r, 2);
    if (dead) dead->last_ns = 0;
    CHECK(s2a_coop_roster_expire(&r, 3000, 500) == 1, "超时回收 1");
    CHECK(s2a_coop_roster_expire(&r, 3000, 500) == 0, "重复回收 0");
    // 名字截断
    char longname[64];
    memset(longname, 'A', sizeof longname);
    longname[sizeof longname - 1] = 0;
    s2a_coop_roster_init(&r, 1);
    CHECK(s2a_coop_roster_join(&r, 1, 1, longname, 0) == 1, "长名可入");
    const s2a_coop_roster_player *p = s2a_coop_roster_find(&r, 1);
    CHECK(p && strlen(p->name) == S2A_COOP_ROSTER_NAME - 1, "名字截断到上限");

    if (fails) { printf("✗ t_s2a_coop_roster：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_roster\n");
    return 0;
}
