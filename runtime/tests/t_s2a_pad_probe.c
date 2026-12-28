// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// v3 面键定位：宿主按玩家按下的四颗键推进，排在 pad.c 面键排列里；步骤 / 作废 / 读回的边界按需求手写期望。
#include "s2a_pad_probe.h"

#include <stdio.h>
#include <string.h>

#include "s2a_pad.h"

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

static const uint64_t MS = 1000000ull;

int main(void) {
    s2a_pad_face_order_set(NULL);
    s2a_face_probe_cancel();
    int o[4] = {9, 9, 9, 9};
    CHECK(!s2a_face_probe_state(NULL, NULL) && !s2a_pad_face_order(o) && o[0] == 9, "取消后没有定位、也没有排好的顺序");

    // Xbox 排法：上 = Y(3)、右 = B(1)、下 = A(0)、左 = X(2) → 任天堂 A 读 B(1)、B 读 A(0)、X 读 Y(3)、Y 读 X(2)
    s2a_face_probe_begin();
    int step = -1, edges[4];
    CHECK(s2a_face_probe_state(&step, edges) && step == 0 && edges[0] == -1, "开始：停在第 0 步（上）");
    uint64_t t = 1000 * MS;
    int y = 3;
    CHECK(s2a_face_probe_step(t, &y, 1) == 1, "上：按 Button Y 被记下");
    CHECK(s2a_face_probe_step(t + 10 * MS, &y, 1) == 0, "按住不放不算第二次");
    int none[1] = {-1};
    s2a_face_probe_step(t + 20 * MS, none, 0);
    int b = 1;
    CHECK(s2a_face_probe_step(t + 200 * MS, &b, 1) == 1, "松开后按 Button B：记为第 1 步（右）");
    int a = 0;
    s2a_face_probe_step(t + 400 * MS, &a, 1);
    int x = 2;
    s2a_face_probe_step(t + 600 * MS, &x, 1);
    CHECK(!s2a_face_probe_state(NULL, NULL), "四步读完：定位结束");
    CHECK(s2a_pad_face_order(o) && o[0] == 1 && o[1] == 0 && o[2] == 3 && o[3] == 2, "Xbox：A/B/X/Y 读 1/0/3/2");
    int back[4];
    s2a_pad_abxy_order(S2A_PAD_KIND_NINTENDO, S2A_PAD_LAYOUT_AUTO, back);
    CHECK(back[0] == 1 && back[1] == 0 && back[2] == 3 && back[3] == 2, "量到的排列优先于按类型的 v2 规则（同一只 Nintendo 手柄也照量到的读）");

    // Switch 排法：上 = X(2)、右 = A(0)、下 = B(1)、左 = Y(3) → 0/1/2/3
    s2a_pad_face_order_set(NULL);
    s2a_face_probe_cancel();
    s2a_face_probe_begin();
    int seq[4] = {2, 0, 1, 3};
    for (int i = 0; i < 4; i++) s2a_face_probe_step((uint64_t)(2000 + i * 200) * MS, &seq[i], 1);
    CHECK(s2a_pad_face_order(o) && o[0] == 0 && o[1] == 1 && o[2] == 2 && o[3] == 3, "Switch：A/B/X/Y 读 0/1/2/3");

    // 同一颗键占两格：作废，退回 v2
    s2a_pad_face_order_set(NULL);
    s2a_face_probe_cancel();
    s2a_face_probe_begin();
    int dup[4] = {0, 0, 1, 2};
    for (int i = 0; i < 4; i++) s2a_face_probe_step((uint64_t)(3000 + i * 200) * MS, &dup[i], 1);
    CHECK(!s2a_face_probe_state(NULL, NULL) && !s2a_pad_face_order(o), "同一颗键占两格：定位作废");
    s2a_pad_abxy_order(S2A_PAD_KIND_XBOX, S2A_PAD_LAYOUT_AUTO, back);
    CHECK(back[0] == 0 && back[1] == 1, "作废后回退到按类型的规则");
    // 同时按两颗不算
    s2a_face_probe_begin();
    int two[2] = {0, 1};
    CHECK(s2a_face_probe_step(5000 * MS, two, 2) == 0, "同时按两颗不算读数");

    // 启动器写的 face-probe.json 读回来：第 2 步、已读 [3, 1, -1, -1]
    s2a_pad_face_order_set(NULL);
    CHECK(s2a_face_probe_load(5500, "{\"schema\":1,\"on\":true,\"step\":2,\"edges\":[3,1,-1,-1]}") == 1, "读回：on 的定位");
    CHECK(s2a_face_probe_state(&step, edges) && step == 2 && edges[0] == 3 && edges[1] == 1 && edges[2] == -1, "读回：第 2 步、上 = Y、右 = B");
    CHECK(s2a_face_probe_step(6000 * MS, &a, 1) && s2a_face_probe_step(6200 * MS, &x, 1), "读回后接着按：第 3、4 步");
    CHECK(s2a_pad_face_order(o) && o[0] == 1 && o[1] == 0 && o[2] == 3 && o[3] == 2, "读回 + 补按完 = Xbox 排列");
    CHECK(s2a_face_probe_load(0, "{\"schema\":1,\"on\":false,\"step\":0}") == 0, "读回：on 为假 = 不在定位");
    CHECK(s2a_face_probe_load(0, "garbage") == 0, "读回：读不懂 = 不在定位");
    CHECK(!s2a_pad_face_order(o), "on 为假 / 读不懂时不采用存着的排列");

    if (fails) { printf("✗ t_s2a_pad_probe：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_pad_probe（面键定位：四步推进 / 按住不算 / 重复作废 / 读回续做 / 排列优先于类型规则）\n");
    return 0;
}
