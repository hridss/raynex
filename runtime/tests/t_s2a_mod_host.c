// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// B1 宿主模块装载验收：合成模块（无游戏依赖）一次只读站点回调、三参数纯函数返回、卸载与重装、
// 无匹配模块时零回调、回调内拒绝同步卸载、同进程三次重启旧代回调 0。
#include "../src/s2a_mod_host.h"
#include "synthetic_mod.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    static s2a_mod_mem mem;
    s2a_mod_host_reset();
    CHECK(s2a_mod_host_buttons(0x100000001ull) == 0x100000001ull, "无模块时保留主手柄全部按键");
    s2a_synth_reset();

    // 0) 宿主启动：没有模块路径 / 路径无效时零装载、零回调
    unsetenv("S2A_MOD_PATH");
    s2a_mod_host_boot();
    CHECK(s2a_mod_host_installed_count() == 0 && s2a_mod_host_frame_no() == 0, "无模块路径 boot 零装载");
    setenv("S2A_MOD_PATH", "/no/such/module.dylib", 1);
    s2a_mod_host_boot();
    CHECK(s2a_mod_host_installed_count() == 0 && s2a_mod_host_frame_no() == 0, "无效模块路径 boot 零装载");
    unsetenv("S2A_MOD_PATH");
    setenv("S2A_MOD_DIR", "/no/such/mod-dir", 1);
    s2a_mod_host_boot();
    CHECK(s2a_mod_host_installed_count() == 0 && s2a_mod_host_frame_no() == 0, "无效模块目录 boot 零装载");
    unsetenv("S2A_MOD_DIR");

    // 1) 没有登记/装载模块：帧通知与调用都是零回调
    s2a_mod_host_frame();
    s2a_mod_host_frame();
    CHECK(s2a_mod_host_frame_no() == 0 && s2a_mod_host_installed_count() == 0, "无模块时帧通知零回调");
    CHECK(s2a_mod_host_call3("s2a.synth", 1, 2, 3) == 0 && g_synth.last_call == 0, "无模块时调用零返回");
    CHECK(s2a_mod_host_unload("s2a.synth") == 0, "卸载未装载模块返回 0");

    // 合成内存：首 0x10 放站点字，其余为窗口
    static uint8_t buf[0x1000];
    memset(buf, 0, sizeof buf);
    uint32_t site = 0x12345678u;
    memcpy(buf + 0x10, &site, 4);
    s2a_mod_mem_view_init(&mem, (uint64_t)(uintptr_t)buf, sizeof buf, (uint64_t)(uintptr_t)buf, sizeof buf);

    // 2) 构建不匹配：不触发站点核对与安装
    char why[128] = "";
    CHECK(s2a_mod_host_load(&s2a_synth_mod, "OTHER-BUILD", "0000000000000001", "1.0.0", &mem, why, sizeof why) == 0 &&
              strstr(why, "不匹配") && g_synth.reads == 0 && g_synth.installs == 0,
          "构建不匹配不调用站点核对/安装");

    // 3) 站点字不符：只读核对一次，不安装
    buf[0x10] ^= 1;
    CHECK(s2a_mod_host_load(&s2a_synth_mod, "SYNTH-BUILD", "0000000000000001", "1.0.0", &mem, why, sizeof why) == 0 &&
              g_synth.reads == 1 && g_synth.installs == 0 && strstr(why, "站点"),
          "站点核对失败：一次只读回调、无安装");
    buf[0x10] ^= 1;

    // 4) 正常装载：一次只读核对 + 一次安装，进入运行态
    CHECK(s2a_mod_host_load(&s2a_synth_mod, "SYNTH-BUILD", "0000000000000001", "1.0.0", &mem, why, sizeof why) == 1 &&
              g_synth.reads == 2 && g_synth.installs == 1 && s2a_mod_host_installed_count() == 1 &&
              s2a_mod_host_generation() == 1 && s2a_mod_host_is_installed("s2a.synth"),
          "正常装载一次只读核对一次安装");
    CHECK(s2a_mod_host_load(&s2a_synth_mod, "SYNTH-BUILD", "0000000000000001", "1.0.0", &mem, why, sizeof why) == 0,
          "重复装载拒绝");

    // 5) 帧通知与三参数纯函数
    s2a_mod_host_frame();
    s2a_mod_host_frame();
    CHECK(g_synth.frames == 2 && s2a_mod_host_frame_no() == 2 && g_synth.last_frame_gen == 1, "帧通知派发到当前代");
    CHECK(s2a_mod_host_call3("s2a.synth", 4, 5, 6) == 456 && g_synth.last_call == 456 && g_synth.last_call_gen == 1,
          "三参数纯函数返回");
    CHECK(s2a_mod_host_call3("nope", 1, 2, 3) == 0, "未知模块调用返回 0");

    // 6) 回调内同步卸载被拒绝（不互相等待）
    uint64_t rr = s2a_mod_host_call3("s2a.synth", 0xdead, 0, 0);
    CHECK(rr == 0xbad && g_synth.reentrant_unload_tries == 1 && g_synth.reentrant_unload_rc == 0 &&
              s2a_mod_host_is_installed("s2a.synth"),
          "回调内卸载被拒绝且模块保持运行");

    // 7) 卸载：停回调、调用模块卸载、代次递增
    CHECK(s2a_mod_host_unload("s2a.synth") == 1 && g_synth.uninstalls == 1 && s2a_mod_host_installed_count() == 0 &&
              !s2a_mod_host_is_installed("s2a.synth") && s2a_mod_host_generation() == 2,
          "卸载成功并递增代次");
    int frames_before = g_synth.frames;
    s2a_mod_host_frame();
    CHECK(g_synth.frames == frames_before && s2a_mod_host_call3("s2a.synth", 1, 2, 3) == 0, "卸载后零回调");

    // 8) 同进程三次重启：每次新代，旧代回调 0
    uint32_t last_old = s2a_mod_host_generation();
    for (int restart = 0; restart < 2; restart++) {
        CHECK(s2a_mod_host_load(&s2a_synth_mod, "SYNTH-BUILD", "0000000000000001", "1.0.0", &mem, why, sizeof why) == 1,
              "重装成功");
        uint32_t gen = s2a_mod_host_generation();
        CHECK(gen > last_old, "重装后是新代");
        s2a_mod_host_frame();
        CHECK(g_synth.last_frame_gen == gen && g_synth.frames == frames_before + restart + 1, "帧通知只到新代");
        int before = g_synth.frames;
        CHECK(s2a_mod_host_unload("s2a.synth") == 1, "再次卸载");
        s2a_mod_host_frame();
        CHECK(g_synth.frames == before && g_synth.frames_old_gen == 0, "旧代回调 0");
        last_old = s2a_mod_host_generation();
    }
    CHECK(g_synth.installs == 3 && g_synth.uninstalls == 3 && s2a_mod_host_installed_count() == 0, "三次装载三次卸载");

    // 9) 安装失败路径不进入运行态
    s2a_synth_reset();
    s2a_synth_mark_unloaded();   // 抵消 uninstalls 计数仅作占位
    s2a_synth_reset();
    g_synth.fail_install = 1;
    CHECK(s2a_mod_host_load(&s2a_synth_mod, "SYNTH-BUILD", "0000000000000001", "1.0.0", &mem, why, sizeof why) == 0 &&
              strstr(why, "拒绝安装") && s2a_mod_host_installed_count() == 0,
          "模块拒绝安装时不进入运行态");

    // 10) D1 平台库后缀：本平台后缀才扫描，别的后缀与非库文件跳过
    {
#if defined(__APPLE__)
        const char *mine = ".dylib", *other = ".so";
#else
        const char *mine = ".so", *other = ".dylib";
#endif
        char a[32], b[32];
        snprintf(a, sizeof a, "mod%s", mine);
        snprintf(b, sizeof b, "mod%s", other);
        CHECK(!strcmp(s2a_mod_lib_suffix(), mine), "本平台后缀");
        CHECK(s2a_mod_lib_suffix_ok(a) == 1, "本平台库文件被识别");
        CHECK(s2a_mod_lib_suffix_ok(b) == 0, "别的平台后缀跳过");
        CHECK(s2a_mod_lib_suffix_ok("mod") == 0 && s2a_mod_lib_suffix_ok(NULL) == 0, "裸名与空指针不算库");
        CHECK(s2a_mod_lib_suffix_ok(mine) == 0, "只有后缀、没有名字不算库");
    }
    // 11) D1 非 Apple 也走同一条 boot：窗口未就绪（弱定义 s2a_window_ok=0）时零装载
    {
        s2a_mod_host_reset();
        int before = s2a_mod_host_installed_count();
        unsetenv("S2A_MOD_PATH");
        setenv("S2A_MOD_DIR", "/no/such/dir", 1);
        s2a_mod_host_boot();
        CHECK(s2a_mod_host_installed_count() == before && s2a_mod_host_frame_no() == 0, "目录无效时 boot 零装载");
        unsetenv("S2A_MOD_DIR");
    }

    if (fails) { printf("✗ t_s2a_mod_host：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_mod_host\n");
    return 0;
}
