// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "synthetic_mod.h"

#include <stdio.h>
#include <string.h>

s2a_synth_stats g_synth;

void s2a_synth_reset(void) { memset(&g_synth, 0, sizeof g_synth); }

void s2a_synth_mark_unloaded(void) { g_synth.uninstalls++; }

static int synth_match(const char *build_id, const char *program_id, const char *version) {
    return build_id && !strcmp(build_id, "SYNTH-BUILD") && program_id && !strcmp(program_id, "0000000000000001") &&
           version && !strcmp(version, "1.0.0");
}

static int synth_sites_verify(const s2a_mod_mem *mem, char *why, size_t cap) {
    g_synth.reads++;
    uint32_t w = 0;
    if (!mem->read(mem, mem->main_base + 0x10, &w, sizeof w)) {
        if (why && cap) snprintf(why, cap, "合成站点读失败");
        return 1;
    }
    if (w != 0x12345678u) {
        if (why && cap) snprintf(why, cap, "合成站点字不符：%08x", w);
        return 1;
    }
    if (g_synth.fail_sites) {
        if (why && cap) snprintf(why, cap, "合成站点拒绝");
        return 1;
    }
    return 0;
}

static int synth_install(const s2a_mod_mem *mem, char *why, size_t cap) {
    (void)mem;
    if (g_synth.fail_install) {
        if (why && cap) snprintf(why, cap, "合成模块拒绝安装");
        return 1;
    }
    g_synth.installs++;
    return 0;
}

static void synth_uninstall(void) { g_synth.uninstalls++; }

static void synth_frame(uint64_t frame_no) {
    (void)frame_no;
    g_synth.frames++;
    g_synth.last_frame_gen = s2a_mod_host_generation();
}

static uint64_t synth_call3(uint64_t a, uint64_t b, uint64_t c) {
    if (a == 0xdead) {
        g_synth.reentrant_unload_tries++;
        g_synth.reentrant_unload_rc = s2a_mod_host_unload("s2a.synth");
        return 0xbad;
    }
    g_synth.last_call = a * 100 + b * 10 + c;
    g_synth.last_call_gen = s2a_mod_host_generation();
    return g_synth.last_call;
}

const s2a_mod_desc s2a_synth_mod = {
    .api_version = S2A_MOD_API_VERSION,
    .id = "s2a.synth",
    .program_id = "0000000000000001",
    .game_version = "1.0.0",
    .build_id = "SYNTH-BUILD",
    .platform = "test",
    .match = synth_match,
    .sites_verify = synth_sites_verify,
    .install = synth_install,
    .uninstall = synth_uninstall,
    .frame = synth_frame,
    .call3 = synth_call3,
};
