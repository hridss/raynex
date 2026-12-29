// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// B4 共享过场起始矩阵（STORYREQ 51）：同名、未过期、矩阵有限才采用；其余一律用本机矩阵。
#include "../src/s2a_coop_storyspot.h"

#include <math.h>
#include <stdio.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

static void ident(float m[12]) {
    for (int i = 0; i < 12; i++) m[i] = 0;
    m[0] = m[5] = m[10] = 1;
}

int main(void) {
    float req[12], out[12];
    ident(req);
    req[3] = 10.0f;
    req[11] = 20.0f;
    const uint64_t T = 5000000000ull;

    CHECK(s2a_coop_story_matrix("Demo001_0", "Demo001_0", req, T, T + 1000000ull, out) == 1 && out[3] == 10.0f &&
              out[11] == 20.0f,
          "同名且新鲜 → 用对端矩阵");
    CHECK(s2a_coop_story_matrix("Demo002_0", "Demo001_0", req, T, T + 1000000ull, out) == 0, "不同过场 → 用本机矩阵");
    CHECK(s2a_coop_story_matrix("Demo001_0", "Demo001_0", req, T, T + S2A_COOP_STORY_REQ_TTL_NS + 1, out) == 0,
          "超过 10 秒 → 用本机矩阵");
    CHECK(s2a_coop_story_matrix("Demo001_0", "Demo001_0", req, 0, T, out) == 0, "没收到过 → 用本机矩阵");
    CHECK(s2a_coop_story_matrix("Demo001_0", "Demo001_0", req, T + 10, T, out) == 0, "时间倒流 → 用本机矩阵");

    float bad[12];
    ident(bad);
    bad[3] = NAN;
    CHECK(s2a_coop_story_matrix("Demo001_0", "Demo001_0", bad, T, T + 1, out) == 0, "矩阵含 NaN → 用本机矩阵");
    ident(bad);
    bad[7] = 1e9f;
    CHECK(s2a_coop_story_matrix("Demo001_0", "Demo001_0", bad, T, T + 1, out) == 0, "矩阵超范围 → 用本机矩阵");

    CHECK(s2a_coop_story_matrix("", "Demo001_0", req, T, T + 1, out) == 0, "空过场名 → 用本机矩阵");
    CHECK(s2a_coop_story_matrix("Demo001_0", NULL, req, T, T + 1, out) == 0, "没有对端矩阵 → 用本机矩阵");
    CHECK(s2a_coop_story_matrix("Demo001_0", "Demo001_0", req, T, T, out) == 1, "恰好同一时刻 → 采用");

    if (fails) { printf("✗ t_s2a_coop_storyspot：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_storyspot\n");
    return 0;
}
