// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// E1 地图队友标识的纯数学：面板变换投影、区内/区外判定、区外贴边与朝向。
#include "../src/s2a_coop_mapview.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)
static int near_(float a, float b) { return fabsf(a - b) < 1e-3f; }

static void ident(float m[12]) {
    for (int i = 0; i < 12; i++) m[i] = 0;
    m[0] = m[5] = m[10] = 1;
}

int main(void) {
    float m[12], p[2];

    ident(m);
    CHECK(s2a_coop_map_project(m, (const float[3]){3, 4, 5}, p) == 1 && near_(p[0], 3) && near_(p[1], 4),
          "单位变换：x/z 直接落面板（第二行取 y 分量）");
    ident(m);
    m[3] = 100.0f;
    m[7] = -50.0f;
    CHECK(s2a_coop_map_project(m, (const float[3]){1, 2, 3}, p) == 1 && near_(p[0], 101) && near_(p[1], -48),
          "平移参与投影");
    ident(m);
    m[0] = 0; m[2] = 1;      // 绕 y 轴 90°：(x,z) → (z,−x)
    m[4] = -1; m[5] = 0;
    CHECK(s2a_coop_map_project(m, (const float[3]){2, 0, 9}, p) == 1 && near_(p[0], 9) && near_(p[1], -2),
          "旋转矩阵：(x,z) → (z,−x)");
    ident(m);
    m[2] = NAN;
    CHECK(s2a_coop_map_project(m, (const float[3]){1, 2, 3}, p) == 0, "矩阵含 NaN 拒绝");
    ident(m);
    CHECK(s2a_coop_map_project(m, (const float[3]){1, 2, NAN}, p) == 0, "世界坐标含 NaN 拒绝");
    CHECK(s2a_coop_map_project(NULL, (const float[3]){1, 2, 3}, p) == 0, "空指针拒绝");

    // 区内：目标原样返回
    {
        float x = 0, y = 0, ang = 0, d = 0;
        CHECK(s2a_coop_map_arrow(0, 0, 2, -3, 10, 10, &x, &y, &ang, &d) == 1 && near_(x, 2) && near_(y, -3) &&
                  near_(d, sqrtf(13)),
              "区内：坐标与距离");
        CHECK(near_(ang, atan2f(-3, 2)), "区内：朝向按 atan2");
    }
    // 区外：贴到边缘，方向不变
    {
        float x = 0, y = 0, ang = 0, d = 0;
        CHECK(s2a_coop_map_arrow(0, 0, 20, 0, 10, 5, &x, &y, &ang, &d) == 0 && near_(x, 9.6f) && near_(y, 0),
              "区外向右：贴右边并内缩");
        CHECK(near_(ang, 0) && near_(d, 20), "区外：朝向与距离仍指向目标");
        CHECK(s2a_coop_map_arrow(0, 0, 3, 40, 10, 5, &x, &y, NULL, NULL) == 0 && near_(y, 4.8f) && near_(x, 0.36f),
              "区外向上：按长边比例贴边");
        CHECK(s2a_coop_map_arrow(0, 0, 0, 0, 10, 5, &x, &y, &ang, &d) == 1 && near_(d, 0) && ang == 0,
              "同一位置：距离 0、朝向 0");
    }
    // 无效输入
    {
        float x = 0, y = 0;
        CHECK(s2a_coop_map_arrow(0, 0, 1, 1, 0, 5, &x, &y, NULL, NULL) == -1, "半宽 0 拒绝");
        CHECK(s2a_coop_map_arrow(0, 0, 1, 1, 10, -1, &x, &y, NULL, NULL) == -1, "半高负值拒绝");
        CHECK(s2a_coop_map_arrow(NAN, 0, 1, 1, 10, 10, &x, &y, NULL, NULL) == -1, "本机坐标 NaN 拒绝");
        CHECK(s2a_coop_map_arrow(0, 0, 1, 1, 10, 10, NULL, &y, NULL, NULL) == -1, "空输出拒绝");
    }

    if (fails) { printf("✗ t_s2a_coop_mapview：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_mapview\n");
    return 0;
}
