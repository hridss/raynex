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

    // 重建节流（实测：死亡 / Game Over 重载后「建 → 被游戏删」每帧循环，主循环每帧创建一个 Link actor，画面卡死）。
    //   1 s 窗口最多建 1 次、2 s 最多 3 次、4 s 最多 6 次；满了停一个窗口自动恢复
    {
        const uint64_t MS = 1000000ull;
        int drops = 0; uint64_t until = 0;
        CHECK(s2a_coop_avatar_recreate_ok(0, -1, 0, 0, &drops, &until) == 1, "第一次建不节流");
        CHECK(s2a_coop_avatar_recreate_ok(100 * MS, -1, 1, 100 * MS, &drops, &until) == 1, "第 1 次被删：还能建");
        CHECK(s2a_coop_avatar_recreate_ok(200 * MS, -1, 2, 200 * MS, &drops, &until) == 1, "第 2 次：仍在上限内");
        uint64_t last2 = 200 * MS;
        for (int i = 3; i < 6; i++) {
            uint64_t t = (uint64_t)i * 100 * MS;
            CHECK(s2a_coop_avatar_recreate_ok(t, -1, i, last2, &drops, &until) == 1, "第 3～5 次：4 s 窗口上限 6 内，都还放行");
            last2 = t;
        }
        CHECK(s2a_coop_avatar_recreate_ok(600 * MS, -1, 6, last2, &drops, &until) == 0, "第 6 次：到上限 → 先不建");
        CHECK(until == last2 + 4000ull * MS, "暂停到 4 s 窗口末（最后一次被删 + 4 s）");
        drops = 7;
        CHECK(s2a_coop_avatar_recreate_ok(last2 + 4000ull * MS, 2000, 7, last2, &drops, &until) == 1 && drops == 0,
              "窗口过了（上一个活了 2 s、建得住）：放行并重新计数");
        drops = 7;
        CHECK(s2a_coop_avatar_recreate_ok(10000 * MS, -1, 7, 3000 * MS, &drops, &until) == 1 && drops == 0, "离上次被删超过窗口：重新起算");
        // 建完立刻又被删（alive < 1 s）：到 6 次后不再按窗口放行，30 秒里也只建 6 次
        int allowed = 0; drops = 0; uint64_t last = 0;
        for (int i = 1; i <= 300; i++) {   // 每帧 100 ms 被判一次，约 30 秒
            uint64_t t = (uint64_t)i * 100 * MS;
            if (s2a_coop_avatar_recreate_ok(t, 0, drops, last, &drops, &until)) allowed++;
            if (s2a_coop_avatar_recreate_ok(t, 0, 0, last, NULL, NULL)) { drops++; last = t; }   // 建了立刻被删
        }
        CHECK(allowed == 6, "建不住的循环：30 秒里只建 6 次（原先每帧 1 次、约 300 次）");
        // 活了 1 s 以上才被删（建得住）：照窗口放行，不被「建不住」卡死
        drops = 2; last = 1000 * MS;
        CHECK(s2a_coop_avatar_recreate_ok(3000 * MS, 2000, drops, last, &drops, &until) == 1 && drops == 0, "建得住（活了 2 s）的替身被删：过了 1 s 窗口照常重建并重新计数");
    }

    if (fails) { printf("✗ t_s2a_coop_avatar：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_avatar\n");
    return 0;
}
