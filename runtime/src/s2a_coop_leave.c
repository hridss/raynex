// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_leave.h"

#include <string.h>

// 神兽入口点（参考 gate.inc leave_follow 的表；坐标是 1.9.0 场景内固定点，不是偏移）。
static const struct {
    const char *name;
    float pos[3];
} g_beast_entrance[] = {
    {"Water", {48.0f, 6.3f, 3.0f}},
    {"Fire", {0.0f, 16.8f, 69.5f}},
    {"Wind", {0.0f, 3.4f, -77.7f}},
    {"Electric", {0.0f, 71.9f, 0.0f}},
};

static int is_dungeon(const char *name, const char **tail) {
    const char *slash = strrchr(name, '/');
    if (!slash || strncmp(slash + 1, "Dungeon", 7)) return 0;
    if (tail) *tail = slash + 1;
    return 1;
}

int s2a_coop_leave_target(const char *area_name, int cleared, int has_exit, const float exit_pos[3], int has_lift,
                          const float lift_pos[3], float out[3]) {
    if (!area_name || !out) return S2A_COOP_LEAVE_NONE;
    if (!strncmp(area_name, "MainFieldDungeon/Remains", 24)) {
        const char *tail = area_name + 24;
        for (size_t i = 0; i < sizeof g_beast_entrance / sizeof g_beast_entrance[0]; i++) {
            if (strcmp(tail, g_beast_entrance[i].name)) continue;
            memcpy(out, g_beast_entrance[i].pos, sizeof g_beast_entrance[i].pos);
            return S2A_COOP_LEAVE_BEAST;
        }
        return S2A_COOP_LEAVE_NONE;   // 没列进表的神兽不猜位置
    }
    if (is_dungeon(area_name, NULL) && cleared) {
        if (!has_exit || !exit_pos) return S2A_COOP_LEAVE_NONE;
        out[0] = exit_pos[0];
        out[1] = exit_pos[1] + S2A_COOP_LEAVE_EXIT_UP;
        out[2] = exit_pos[2];
        return S2A_COOP_LEAVE_EXIT;
    }
    if (!has_lift || !lift_pos) return S2A_COOP_LEAVE_NONE;
    out[0] = lift_pos[0];
    out[1] = lift_pos[1] + S2A_COOP_LEAVE_LIFT_UP;
    out[2] = lift_pos[2];
    return S2A_COOP_LEAVE_LIFT;
}
