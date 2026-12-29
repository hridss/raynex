// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// 对端替身平滑运动：与 SavageWind-Coop runtime/coop/avatar.inc 的 avatar_frame 同一口径
// （k = min(1, dt * 12)，距离超过 20 m 直接跳过去，朝向取最短夹角）。
#include "s2a_coop_avatar.h"

#include <math.h>
#include <string.h>

void s2a_coop_avatar_reset(s2a_coop_avatar *a) {
    if (a) memset(a, 0, sizeof *a);
}

static int finite3(const float v[3]) { return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]); }

void s2a_coop_avatar_step(s2a_coop_avatar *a, const float target[3], float target_yaw,
                          uint64_t now_ns, float out_pos[3], float *out_yaw) {
    if (!a) return;
    if (!finite3(target)) {
        if (a->have) {
            if (out_pos) memcpy(out_pos, a->pos, sizeof a->pos);
            if (out_yaw) *out_yaw = a->yaw;
        }
        return;
    }
    if (!isfinite(target_yaw)) target_yaw = a->have ? a->yaw : 0.0f;
    float k = 1.0f;
    if (a->have && now_ns > a->last_ns) {
        double dt = (double)(now_ns - a->last_ns) / 1e9;
        if (dt > 0.0 && dt <= 0.3) {
            k = (float)(dt * 12.0);
            if (k > 1.0f) k = 1.0f;
        }
    }
    if (!a->have) {
        memcpy(a->pos, target, sizeof a->pos);
        a->yaw = target_yaw;
        a->have = 1;
    } else {
        float dx = target[0] - a->pos[0], dy = target[1] - a->pos[1], dz = target[2] - a->pos[2];
        if (dx * dx + dy * dy + dz * dz > 20.0f * 20.0f) k = 1.0f;   // 远离：直接跳过去
        for (int i = 0; i < 3; i++) a->pos[i] += (target[i] - a->pos[i]) * k;
        float dyaw = fmodf(target_yaw - a->yaw + 540.0f, 360.0f) - 180.0f;   // 最短角
        a->yaw += dyaw * k;
    }
    a->yaw = fmodf(a->yaw, 360.0f);
    if (a->yaw < 0) a->yaw += 360.0f;
    a->last_ns = now_ns;
    if (out_pos) memcpy(out_pos, a->pos, sizeof a->pos);
    if (out_yaw) *out_yaw = a->yaw;
}

int s2a_coop_avatar_visible(int local_in_world, int got_remote, int age_ms, uint32_t remote_flags,
                            const float remote_pos[3], uint32_t local_area, uint32_t remote_area) {
    if (!local_in_world || !got_remote || age_ms < 0 || age_ms >= 3000) return 0;
    if (!(remote_flags & 1u)) return 0;   // COOP_FLAG_IN_WORLD
    if (!remote_pos || !finite3(remote_pos)) return 0;
    if (fabsf(remote_pos[0]) + fabsf(remote_pos[1]) + fabsf(remote_pos[2]) <= 1.0f) return 0;
    if (!local_area || local_area != remote_area) return 0;
    return 1;
}

int s2a_coop_avatar_recreate_ok(uint64_t now_ns, int alive_ms, int drops, uint64_t last_drop_ns, int *drops_out,
                                uint64_t *until_ns) {
    static const int limit[3] = {S2A_AVATAR_RECREATE_FAST, S2A_AVATAR_RECREATE_MID, S2A_AVATAR_RECREATE_SLOW};
    if (until_ns) *until_ns = 0;
    int window = drops < limit[0] ? S2A_AVATAR_RECREATE_WINDOW_1 : drops < limit[1] ? S2A_AVATAR_RECREATE_WINDOW_2 : S2A_AVATAR_RECREATE_WINDOW_3;
    if (drops_out) *drops_out = drops;
    if (!drops) return 1;   // 第一次
    int alive_short = alive_ms >= 0 && alive_ms < S2A_AVATAR_RECREATE_WINDOW_1;
    if (alive_short && drops >= S2A_AVATAR_RECREATE_MAX) {   // 建完立刻又被删：一直在「建不住」，不再按时间窗口放行，等对端/区域变化清计数或建得住一次
        if (drops_out) *drops_out = drops;
        if (until_ns) *until_ns = now_ns;
        return 0;
    }
    if (!last_drop_ns || now_ns - last_drop_ns >= (uint64_t)window * 1000000ull) {   // 距上次被删过了本窗口：重新起算（建得住的另算）
        if (drops_out) *drops_out = 0;
        return 1;
    }
    if (drops < S2A_AVATAR_RECREATE_MAX) return 1;
    if (until_ns) *until_ns = last_drop_ns + (uint64_t)window * 1000000ull;   // 本窗口内暂停，窗口过了自动恢复
    return 0;
}
