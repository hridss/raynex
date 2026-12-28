// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W6 过场请求单测：按参考 story.inc event_start_args 的字段排布逐字节核对（离线，不碰游戏内存）。
#include "../src/s2a_coop_story_start.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

static uint64_t ld64(const uint8_t *p) {
    uint64_t v;
    memcpy(&v, p, 8);
    return v;
}
static uint32_t ld32(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

int main(void) {
    uint8_t mem[S2A_COOP_STORY_MEM];
    uint64_t base = (uint64_t)(uintptr_t)mem;
    s2a_coop_story_start_req r;
    memset(&r, 0, sizeof r);
    for (int i = 0; i < 12; i++) r.actor_mtx[i] = 100 + (uint64_t)i;
    r.safestring_vt = base + 0x3000;
    r.flow = "Demo017_0";
    r.entry = "Demo017_0";
    CHECK(s2a_coop_story_build(&r, mem, sizeof mem) == 1, "无参数：排布成功");
    CHECK(!memcmp(mem + 0x280, "Demo017_0", 10) && !memcmp(mem + 0x300, "Demo017_0", 10), "flow / entry 文本在 0x280 / 0x300");
    CHECK(!memcmp(mem + 0x200, r.actor_mtx, 0x30), "req 前 0x30 字节是 actor 矩阵");
    CHECK(ld32(mem + 0x230) == 0x101u, "req+0x30 = 0x101");
    CHECK(ld64(mem + 0x238) == base + 0x0, "req+0x38 = meta 指针");
    CHECK(ld64(mem + 0x240) == 0, "req+0x40 留空给适配层");
    CHECK(ld64(mem + 0x400) == 0 && ld64(mem + 0x480) == 0 && mem[0x580] == 0, "无参数时 SafeString 与布尔位全零");

    r.sname = "Room", r.sval = "MainField";
    r.bname = "IsBoss", r.bval = 1;
    CHECK(s2a_coop_story_build(&r, mem, sizeof mem) == 1, "带参数：排布成功");
    uint64_t svt = r.safestring_vt + 0x10;
    CHECK(ld64(mem + 0x400) == svt && ld64(mem + 0x408) == base + 0x410 && !strcmp((const char *)mem + 0x410, "Room"),
          "名字 SafeString {vt+0x10, +0x410} = \"Room\"");
    CHECK(ld64(mem + 0x480) == svt && ld64(mem + 0x488) == base + 0x490 && !strcmp((const char *)mem + 0x490, "MainField"),
          "值 SafeString {vt+0x10, +0x490} = \"MainField\"");
    CHECK(ld64(mem + 0x500) == svt && ld64(mem + 0x508) == base + 0x510 && !strcmp((const char *)mem + 0x510, "IsBoss") &&
              mem[0x580] == 1, "布尔名 SafeString + 值字节");

    r.flow = "";
    CHECK(s2a_coop_story_build(&r, mem, sizeof mem) == 0, "空 flow 拒绝");
    r.flow = "Demo017_0";
    r.entry = "1234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567"
              "8901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567"
              "8901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567"
              "8901234567890123456789012345678901234567890123456789012345678901";   // > 0x100
    CHECK(s2a_coop_story_build(&r, mem, sizeof mem) == 0, "entry 过长拒绝");
    r.entry = "Demo017_0";
    r.sname = "x", r.sval = NULL;
    CHECK(s2a_coop_story_build(&r, mem, sizeof mem) == 0, "有名无值拒绝");
    CHECK(s2a_coop_story_build(&r, mem, 0x200) == 0, "内存不足拒绝");

    if (fails) {
        printf("FAIL: %d 项\n", fails);
        return 1;
    }
    printf("✓ t_s2a_coop_story_start\n");
    return 0;
}
