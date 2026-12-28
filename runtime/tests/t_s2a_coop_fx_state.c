// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W5 敌方效果状态：光束/掉落更新与容量淘汰、非法值拒绝、闪电同 at_ns 只应用一次。
#include "../src/s2a_coop_fx_state.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    s2a_coop_fx_state s;
    s2a_coop_fx_init(&s);
    CHECK(s.beam_n == 0 && s.drop_n == 0 && !s.have_lightning, "初始为空");

    s2a_coop_fx_beam b;
    memset(&b, 0, sizeof b);
    b.hash = 0x11; b.area = 1; b.what = 1; b.kind = 0; b.target = 0; b.speed = 3.0f;
    CHECK(s2a_coop_fx_beam_apply(&s, &b) == 1 && s.beam_n == 1, "合法光束应用");
    b.pos[0] = 1; b.aim[2] = 1;
    CHECK(s2a_coop_fx_beam_apply(&s, &b) == 1 && s.beam_n == 1 && s.beam[0].pos[0] == 1, "同 hash+area 更新不新增");
    s2a_coop_fx_beam bad = b;
    bad.what = 0;
    CHECK(s2a_coop_fx_beam_apply(&s, &bad) == 0, "what 越界拒绝");
    bad = b; bad.kind = 3;
    CHECK(s2a_coop_fx_beam_apply(&s, &bad) == 0, "kind 越界拒绝");
    bad = b; bad.target = 8;
    CHECK(s2a_coop_fx_beam_apply(&s, &bad) == 0, "target 越界拒绝");
    bad = b; bad.area = 0;
    CHECK(s2a_coop_fx_beam_apply(&s, &bad) == 0, "area 0 拒绝");
    bad = b; bad.pos[1] = NAN;
    CHECK(s2a_coop_fx_beam_apply(&s, &bad) == 0, "非有限位置拒绝");
    bad = b; bad.speed = INFINITY;
    CHECK(s2a_coop_fx_beam_apply(&s, &bad) == 0, "非有限速度拒绝");
    CHECK(s2a_coop_fx_beam_apply(&s, NULL) == 0 && s2a_coop_fx_beam_apply(NULL, &b) == 0, "空指针拒绝");

    s2a_coop_fx_init(&s);
    for (int i = 0; i < S2A_COOP_FX_BEAMS + 2; i++) {
        s2a_coop_fx_beam x = b;
        x.hash = (uint32_t)(100 + i);
        CHECK(s2a_coop_fx_beam_apply(&s, &x) == 1, "填充光束");
    }
    CHECK(s.beam_n == S2A_COOP_FX_BEAMS && s.beam[0].hash == 102, "光束满后淘汰最旧");

    s2a_coop_fx_drop d;
    memset(&d, 0, sizeof d);
    d.id = 0x80000001u; d.area = 2; d.what = 1; d.warn = 1.5f;
    s2a_coop_fx_init(&s);
    CHECK(s2a_coop_fx_drop_apply(&s, &d) == 1 && s.drop_n == 1, "合法掉落应用");
    s2a_coop_fx_drop d2 = d;
    d2.warn = 0.5f;
    CHECK(s2a_coop_fx_drop_apply(&s, &d2) == 1 && s.drop_n == 1 && s.drop[0].warn == 0.5f, "同 id 更新");
    d2 = d; d2.id = 0x1;
    CHECK(s2a_coop_fx_drop_apply(&s, &d2) == 0, "缺 bit31 拒绝");
    d2 = d; d2.area = 0;
    CHECK(s2a_coop_fx_drop_apply(&s, &d2) == 0, "掉落 area 0 拒绝");
    d2 = d; d2.what = 3;
    CHECK(s2a_coop_fx_drop_apply(&s, &d2) == 0, "掉落 what 越界拒绝");
    d2 = d; d2.warn = NAN;
    CHECK(s2a_coop_fx_drop_apply(&s, &d2) == 0, "掉落非有限警告拒绝");
    for (int i = 0; i < S2A_COOP_FX_DROPS + 2; i++) {
        s2a_coop_fx_drop x = d;
        x.id = 0x80000000u | (uint32_t)(10 + i);
        CHECK(s2a_coop_fx_drop_apply(&s, &x) == 1, "填充掉落");
    }
    CHECK(s.drop_n == S2A_COOP_FX_DROPS && s.drop[0].id == (0x80000000u | 12u), "掉落满后淘汰最旧");

    s2a_coop_fx_lightning l;
    memset(&l, 0, sizeof l);
    l.at_ns = 1234; l.area = 1; l.pos[2] = 5;
    CHECK(s2a_coop_fx_lightning_apply(&s, &l) == 1 && s.have_lightning && s.lightning.at_ns == 1234, "新闪电应用");
    CHECK(s2a_coop_fx_lightning_apply(&s, &l) == 0, "同 at_ns 重复不应用");
    l.at_ns = 1235;
    CHECK(s2a_coop_fx_lightning_apply(&s, &l) == 1 && s.lightning.at_ns == 1235, "新 at_ns 应用");
    l.area = 0;
    CHECK(s2a_coop_fx_lightning_apply(&s, &l) == 0, "闪电 area 0 拒绝");
    l.area = 1; l.at_ns = 0;
    CHECK(s2a_coop_fx_lightning_apply(&s, &l) == 0, "闪电 at_ns 0 拒绝");
    l.at_ns = 9; l.pos[0] = NAN;
    CHECK(s2a_coop_fx_lightning_apply(&s, &l) == 0, "闪电非有限位置拒绝");

    if (fails) { printf("✗ t_s2a_coop_fx_state：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_fx_state\n");
    return 0;
}
