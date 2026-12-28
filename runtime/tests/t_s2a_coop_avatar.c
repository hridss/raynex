// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// co-op 对端替身运动平滑单测（runtime/src/s2a_coop_avatar.c）。
#include "../src/s2a_coop_avatar.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)
static int nearf(float a, float b, float e) { return fabsf(a - b) <= e; }

int main(void) {
    s2a_coop_avatar a;
    s2a_coop_avatar_reset(&a);
    float p[3], y;

    // 首样本直接落到目标
    float t1[3] = {10, 2, -3};
    s2a_coop_avatar_step(&a, t1, 350.0f, 1000000000ull, p, &y);
    CHECK(nearf(p[0], 10, 1e-4f) && nearf(p[1], 2, 1e-4f) && nearf(p[2], -3, 1e-4f), "首样本落位");
    CHECK(nearf(y, 350, 1e-4f), "首样本朝向");

    // dt = 1/30 s → k = 0.4；普通移动部分靠近
    float t2[3] = {11, 2, -3};
    s2a_coop_avatar_step(&a, t2, 350.0f, 1000000000ull + 33333333ull, p, &y);
    CHECK(nearf(p[0], 10.4f, 1e-3f), "普通移动按 dt*12 平滑（0.4）");
    s2a_coop_avatar_step(&a, t2, 350.0f, 1000000000ull + 66666666ull, p, &y);
    CHECK(nearf(p[0], 10.64f, 1e-3f), "连续两帧继续收敛");

    // 朝向最短角：350 → 10 应往上走（+20 度方向）
    float t3[3] = {10.64f, 2, -3};
    s2a_coop_avatar_step(&a, t3, 10.0f, 1000000000ull + 100000000ull, p, &y);
    CHECK(y > 350 || y < 10, "朝向走最短角（跨 0）");
    CHECK(nearf(y, 358.0f, 0.01f), "350 → 10 一帧 k=0.4 到 358");

    // 大跳变：> 20 m 直接落位
    float t4[3] = {100, 50, -50};
    s2a_coop_avatar_step(&a, t4, 90.0f, 1000000000ull + 133333333ull, p, &y);
    CHECK(nearf(p[0], 100, 1e-3f) && nearf(p[1], 50, 1e-3f) && nearf(p[2], -50, 1e-3f), ">20m 跳变直接落位");
    CHECK(nearf(y, 90, 1e-3f), "跳变时朝向直接到目标");

    // 间隔 > 0.3s 直接落位
    float t5[3] = {101, 50, -50};
    s2a_coop_avatar_step(&a, t5, 91.0f, 1000000000ull + 133333333ull + 500000000ull, p, &y);
    CHECK(nearf(p[0], 101, 1e-3f) && nearf(y, 91, 1e-3f), "间隔 >0.3s 直接落位");

    // 非有限目标不污染状态
    float bad[3] = {NAN, 0, 0};
    s2a_coop_avatar_step(&a, bad, 0, 1000000000ull + 1500000000ull, p, &y);
    CHECK(nearf(p[0], 101, 1e-3f) && nearf(y, 91, 1e-3f), "非有限目标保持上次值");

    // 复位后重新开始
    s2a_coop_avatar_reset(&a);
    CHECK(!a.have, "reset 清空历史");
    // W1：替身显示条件（区域 / 年龄 / IN_WORLD / 原点）
    {
        float okp[3] = {100, 50, 100};
        CHECK(s2a_coop_avatar_visible(1, 1, 100, 1, okp, 0xa553aa86u, 0xa553aa86u) == 1, "同区且新鲜 → 显示");
        CHECK(s2a_coop_avatar_visible(0, 1, 100, 1, okp, 0xa553aa86u, 0xa553aa86u) == 0, "本机不在世界 → 不显示");
        CHECK(s2a_coop_avatar_visible(1, 0, 100, 1, okp, 0xa553aa86u, 0xa553aa86u) == 0, "没收到对端状态 → 不显示");
        CHECK(s2a_coop_avatar_visible(1, 1, 3000, 1, okp, 0xa553aa86u, 0xa553aa86u) == 0, "超过 3 秒 → 不显示");
        CHECK(s2a_coop_avatar_visible(1, 1, 2999, 1, okp, 0xa553aa86u, 0xa553aa86u) == 1, "3 秒内 → 显示");
        CHECK(s2a_coop_avatar_visible(1, 1, 100, 0, okp, 0xa553aa86u, 0xa553aa86u) == 0, "对端不在世界内 → 不显示");
        float org[3] = {0, 0, 0};
        CHECK(s2a_coop_avatar_visible(1, 1, 100, 1, org, 0xa553aa86u, 0xa553aa86u) == 0, "对端在原點 → 不显示");
        CHECK(s2a_coop_avatar_visible(1, 1, 100, 1, okp, 0xa553aa86u, 0x19bb6c22u) == 0, "不同区域（错区同坐标）→ 不显示");
        CHECK(s2a_coop_avatar_visible(1, 1, 100, 1, okp, 0, 0) == 0, "区域未知 → 不显示");
    }

    if (fails) { printf("✗ t_s2a_coop_avatar：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_avatar\n");
    return 0;
}
