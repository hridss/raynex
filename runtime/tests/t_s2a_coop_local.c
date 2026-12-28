// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// co-op 本机快照单测：参考矩阵 yaw 与速度平滑 / 瞬移归零。
#include "../src/s2a_coop_local.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)
#define NEAR(a, b, eps) (fabsf((a) - (b)) <= (eps))

int main(void) {
    // 参考布局：m[2]/m[0] 决定 yaw（顺时针 0..180 / -180..0）。
    {
        float m[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        CHECK(NEAR(s2a_coop_yaw_from_matrix(m), 0.0f, 0.01f), "yaw 0°");
        float a[12] = {0, 0, 1, 0, 0, 1, 0, 0, -1, 0, 0, 0};
        CHECK(NEAR(s2a_coop_yaw_from_matrix(a), 90.0f, 0.01f), "yaw 90°");
        float b[12] = {-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0};
        CHECK(NEAR(fabsf(s2a_coop_yaw_from_matrix(b)), 180.0f, 0.05f), "yaw ±180°");
        float c[12] = {0, 0, -1, 0, 0, 1, 0, 0, 1, 0, 0, 0};
        CHECK(NEAR(s2a_coop_yaw_from_matrix(c), -90.0f, 0.01f), "yaw -90°");
    }

    // 速度：首样本 0；0.1 s 走 0.5 m → 原始 5，首步平滑 1.25。
    {
        s2a_coop_track t;
        s2a_coop_track_reset(&t);
        float p0[3] = {0, 0, 0}, p1[3] = {0.5f, 0, 0}, p2[3] = {0.5f, 0, 0};
        CHECK(NEAR(s2a_coop_track_update(&t, p0, 0), 0.0f, 1e-6f), "首样本速度 0");
        CHECK(NEAR(s2a_coop_track_update(&t, p1, 100000000ull), 1.25f, 0.001f), "0.1 s 走 0.5 m → 5 平滑为 1.25");
        CHECK(NEAR(s2a_coop_track_update(&t, p2, 200000000ull), 0.9375f, 0.001f), "停下后按 0.25 衰减");
    }

    // 瞬移（>40 m/s）不产生速度；垂直 >60 m/s 同样归零。
    {
        s2a_coop_track t;
        s2a_coop_track_reset(&t);
        float p0[3] = {0, 0, 0}, far[3] = {100, 0, 0}, up[3] = {100, 10, 0};
        s2a_coop_track_update(&t, p0, 0);
        CHECK(NEAR(s2a_coop_track_update(&t, far, 100000000ull), 0.0f, 1e-6f), "水平瞬移归零");
        s2a_coop_track_update(&t, far, 200000000ull);
        CHECK(NEAR(s2a_coop_track_update(&t, up, 300000000ull), 0.0f, 1e-6f), "垂直瞬移归零");
    }

    // dt<=0 重置历史；非有限值归零。
    {
        s2a_coop_track t;
        s2a_coop_track_reset(&t);
        float p0[3] = {0, 0, 0}, p1[3] = {0.5f, 0, 0}, bad[3] = {NAN, 0, 0};
        s2a_coop_track_update(&t, p0, 100000000ull);
        CHECK(NEAR(s2a_coop_track_update(&t, p1, 100000000ull), 0.0f, 1e-6f), "dt≤0 重置速度");
        s2a_coop_track_update(&t, p0, 200000000ull);
        CHECK(NEAR(s2a_coop_track_update(&t, bad, 300000000ull), 0.0f, 1e-6f), "非有限值归零");
    }

    // 本地区域哈希：MainField 各区段同名同哈希；地牢按类型/名字区分。
    {
        char txt[96];
        CHECK(s2a_coop_area_hash("MainField", "I-4", txt, sizeof txt) == 0xa553aa86u && !strcmp(txt, "MainField"),
              "MainField 哈希 0xa553aa86");
        CHECK(s2a_coop_area_hash("MainField", "F-7", NULL, 0) == 0xa553aa86u, "MainField 不同区段同哈希");
        CHECK(s2a_coop_area_hash("CDungeon", "Dungeon126", txt, sizeof txt) == 0x19bb6c22u &&
              !strcmp(txt, "CDungeon/Dungeon126"), "地牢按类型/名字");
        CHECK(s2a_coop_area_hash("MainFieldDungeon", "RemainsWater", txt, sizeof txt) == 0xd201c853u,
              "主线地牢哈希");
        CHECK(s2a_coop_area_hash("CDungeon", "Dungeon126", NULL, 0) != s2a_coop_area_hash("CDungeon", "Dungeon125", NULL, 0),
              "不同地牢不同哈希");
    }

    if (fails) { printf("✗ t_s2a_coop_local：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_local\n");
    return 0;
}
