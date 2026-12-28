// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "../src/s2a_coop_fauna.h"
#include "../src/s2a_coop_misc_events.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    static const char *wild[] = {NULL, "A1"};
    static const char *fauna[54];
    for (int i = 0; i < 54; i++) fauna[i] = i ? "A1" : NULL;
    s2a_coop_species_set_tables(wild, 2, fauna, 54);
    s2a_coop_fauna_packet p;
    memset(&p, 0, sizeof p);
    p.version = 129; p.seq = 1; p.session = 2; p.echo = 3;
    p.f.area = 7;
    p.f.count = 2;
    p.f.a[0].id = 0x11; p.f.a[0].species = 1; p.f.a[0].flags = S2A_COOP_FAUNA_PLACED; p.f.a[0].pos[0] = 1;
    p.f.a[1].id = 0x22; p.f.a[1].species = 53; p.f.a[1].flags = S2A_COOP_FAUNA_FLED; p.f.a[1].pos[1] = 2;
    CHECK(s2a_coop_fauna_ok(&p.f) == 1, "FAUNA 合法");
    uint8_t b[sizeof p];
    CHECK(s2a_coop_fauna_pack(&p, b, sizeof b) == sizeof p, "FAUNA 打包");
    CHECK(b[0] == 'S' && b[1] == 'W' && b[2] == 'C' && b[3] == 'F', "magic SWCF");
    s2a_coop_fauna_packet q;
    CHECK(s2a_coop_fauna_parse(b, sizeof b, 129, &q) == 1 && q.f.count == 2 && q.f.a[1].species == 53 &&
          q.seq == 1, "FAUNA 回读");
    CHECK(s2a_coop_fauna_parse(b, sizeof b - 1, 129, &q) == 0, "长度不符拒绝");
    CHECK(s2a_coop_fauna_parse(b, sizeof b, 128, &q) == 0, "版本不符拒绝");
    p.f.count = 33; CHECK(s2a_coop_fauna_ok(&p.f) == 0, "count 越界拒绝"); p.f.count = 2;
    p.f.area = 0; CHECK(s2a_coop_fauna_ok(&p.f) == 0, "area 0 拒绝"); p.f.area = 7;
    p.f.a[0].species = 0; CHECK(s2a_coop_fauna_ok(&p.f) == 0, "物种 0 拒绝"); p.f.a[0].species = 1;
    p.f.a[0].species = 54; CHECK(s2a_coop_fauna_ok(&p.f) == 0, "物种越界拒绝"); p.f.a[0].species = 1;
    p.f.a[0].flags = 4; CHECK(s2a_coop_fauna_ok(&p.f) == 0, "flags 未定义位拒绝"); p.f.a[0].flags = 0;
    p.f.a[0].pos[0] = S2A_COOP_FAUNA_R + 1;
    CHECK(s2a_coop_fauna_ok(&p.f) == 0, "超出范围拒绝"); p.f.a[0].pos[0] = 1;
    p.f.a[1].id = p.f.a[0].id; p.f.a[1].flags = p.f.a[0].flags;
    CHECK(s2a_coop_fauna_ok(&p.f) == 0, "重复 id+flags 拒绝"); p.f.a[1].id = 0x22; p.f.a[1].flags = S2A_COOP_FAUNA_FLED;
    p.f.a[2].id = 1; CHECK(s2a_coop_fauna_ok(&p.f) == 0, "未用项非 0 拒绝"); p.f.a[2].id = 0;
    p.f.pad[0] = 1; CHECK(s2a_coop_fauna_ok(&p.f) == 0, "pad 非 0 拒绝"); p.f.pad[0] = 0;
    p.f.center[0] = NAN; CHECK(s2a_coop_fauna_ok(&p.f) == 0, "中心非有限拒绝");

    if (fails) { printf("✗ t_s2a_coop_fauna：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_fauna\n");
    return 0;
}
