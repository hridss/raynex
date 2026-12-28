// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// B1 合成模块夹具（无游戏依赖）：实现 s2a_mod_desc，供宿主装载器验收
// （一次只读站点回调、三参数纯函数返回、卸装/重装、同进程三次重启旧代回调 0）。
#ifndef S2A_SYNTH_MOD_H
#define S2A_SYNTH_MOD_H

#include "s2a_mod_host.h"

typedef struct {
    int installs, uninstalls, reads, failures;
    int frames;
    int frames_old_gen;          // 卸载后若仍收到旧代回调则递增
    uint32_t last_frame_gen, last_call_gen;
    uint64_t last_call;
    int fail_sites, fail_install;
    int reentrant_unload_rc;
    int reentrant_unload_tries;
} s2a_synth_stats;

extern s2a_synth_stats g_synth;
extern const s2a_mod_desc s2a_synth_mod;

void s2a_synth_reset(void);
void s2a_synth_mark_unloaded(void);

#endif
