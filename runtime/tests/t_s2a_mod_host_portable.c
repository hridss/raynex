// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D1 非 Apple 装载分支：用 -DS2A_MOD_HOST_HAVE_DLOPEN=0 -DS2A_MOD_LIB_SUFFIX=\".so\" 编这一支，
// 验「空实现可编译、boot 不装载、后缀按平台取值」。真机 Android 走的是同一份代码的 dlopen 分支。
#include "../src/s2a_mod_host.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    CHECK(!strcmp(s2a_mod_lib_suffix(), ".so"), "覆盖后的平台后缀是 .so");
    CHECK(s2a_mod_lib_suffix_ok("mod.so") == 1 && s2a_mod_lib_suffix_ok("mod.dylib") == 0, "按 .so 识别库文件");

    s2a_mod_host_reset();
    setenv("S2A_MOD_PATH", "/no/such/module.so", 1);
    s2a_mod_host_boot();
    CHECK(s2a_mod_host_installed_count() == 0 && s2a_mod_host_frame_no() == 0, "无 dlopen 平台 boot 空实现零装载");
    s2a_mod_host_preseal(0x1000, 0x1000, 0x100, 0x2000, 0x1000);
    CHECK(s2a_mod_host_installed_count() == 0, "preseal 空实现不装载");
    unsetenv("S2A_MOD_PATH");

    if (fails) { printf("✗ t_s2a_mod_host_portable：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_mod_host_portable\n");
    return 0;
}
