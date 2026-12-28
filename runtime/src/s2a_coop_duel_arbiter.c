// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_duel_arbiter.h"

#include <math.h>
#include <string.h>
#include "s2a_coop_pvp.h"

static int finite3(const float v[3]) { return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]); }

void s2a_coop_duel_arbiter_init(s2a_coop_duel_arbiter *a, s2a_coop_duel_host *host) {
    if (!a) return;
    memset(a, 0, sizeof *a);
    a->host = host;
}

static int max_gap_ticks(const s2a_coop_duel_host *h) {
    uint32_t span = (uint32_t)((uint64_t)h->window_ms * h->tick_hz / 1000ull);
    if (span < 2) span = 2;
    return (int)span + 3;
}

static int pose_fresh(const s2a_coop_duel_arbiter *a, uint32_t tick, const s2a_duel_pose *p) {
    if (!p->valid) return 0;
    if (tick < p->tick) return (int32_t)(p->tick - tick) <= max_gap_ticks(a->host);
    return tick - p->tick <= (uint32_t)max_gap_ticks(a->host);
}

int s2a_coop_duel_arbiter_pose(s2a_coop_duel_arbiter *a, uint8_t seat, const s2a_duel_msg *pose, uint32_t tick,
                               uint64_t now_ms) {
    if (!a || !a->host || !pose || seat > 1) return -1;
    const s2a_coop_duel_host *h = a->host;
    if (!finite3(pose->foot) || !finite3(pose->root) || !finite3(pose->tip) || !finite3(pose->facing)) {
        a->dropped_invalid++;
        return -1;
    }
    if (pose->area != h->area || pose->equip_set != h->equip_set) {
        a->dropped_invalid++;
        return -1;
    }
    s2a_duel_pose cur;
    memset(&cur, 0, sizeof cur);
    cur.valid = 1;
    cur.tick = tick, cur.sample_seq = pose->sample_seq, cur.ext_instance = pose->ext_instance;
    cur.area = pose->area, cur.equip_set = pose->equip_set, cur.anim = pose->anim, cur.flags = pose->flags;
    memcpy(cur.foot, pose->foot, 12), memcpy(cur.root, pose->root, 12), memcpy(cur.tip, pose->tip, 12);
    memcpy(cur.facing, pose->facing, 12);
    cur.seat = seat;
    int prev_ok = a->have[seat] && a->last[seat].area == cur.area && a->last[seat].equip_set == cur.equip_set &&
                  cur.tick >= a->last[seat].tick && cur.tick - a->last[seat].tick <= (uint32_t)max_gap_ticks(h);
    if (a->have[seat] && !prev_ok && a->last[seat].anim == 1) a->dropped_gap++;
    s2a_duel_pose prev = a->last[seat];
    a->last[seat] = cur;
    a->have[seat] = 1;
    int tgt_seat = 1 - seat;
    if (!a->have[tgt_seat] || !pose_fresh(a, tick, &a->last[tgt_seat])) {
        a->dropped_stale++;
        return 0;
    }
    if (cur.anim != 1 || !(cur.flags & 1u)) return 0;   // 非普通挥砍或刀无效
    if (cur.ext_instance && a->judged_valid[seat] && a->judged_instance[seat] == cur.ext_instance) return 0;
    const s2a_duel_pose *tgt = &a->last[tgt_seat];
    float lo[3] = {tgt->foot[0], tgt->foot[1] + S2A_COOP_PVP_BODY_LO, tgt->foot[2]};
    float hi[3] = {tgt->foot[0], tgt->foot[1] + S2A_COOP_PVP_BODY_HI, tgt->foot[2]};
    float best = 1e9f;
    int steps = prev_ok ? 4 : 1;
    for (int k = 1; k <= steps; k++) {
        float t = (float)k / (float)steps, r0[3], r1[3];
        for (int q = 0; q < 3; q++) {
            r0[q] = prev_ok ? prev.root[q] + (cur.root[q] - prev.root[q]) * t : cur.root[q];
            r1[q] = prev_ok ? prev.tip[q] + (cur.tip[q] - prev.tip[q]) * t : cur.tip[q];
        }
        float d = s2a_coop_pvp_seg_seg(r0, r1, lo, hi);
        if (d < best) best = d;
    }
    if (best > S2A_COOP_PVP_BODY_R) return 0;
    // 盾牌：bit1 举盾且目标面向攻击者（水平点积 > 0.26）
    int guarded = 0;
    if (tgt->flags & 2u) {
        float dx = cur.foot[0] - tgt->foot[0], dz = cur.foot[2] - tgt->foot[2];
        float dl = sqrtf(dx * dx + dz * dz);
        float fl = sqrtf(tgt->facing[0] * tgt->facing[0] + tgt->facing[2] * tgt->facing[2]);
        if (dl < 0.01f) guarded = 1;
        else if (fl > 1e-4f && (tgt->facing[0] * dx + tgt->facing[2] * dz) / (dl * fl) > 0.26f) guarded = 1;
    }
    int verdict = guarded ? 1 : 2;
    if (!s2a_coop_duel_host_queue_contact(a->host, seat, tgt_seat, (uint8_t)verdict, cur.ext_instance, tick, now_ms))
        return 0;
    a->judged_instance[seat] = cur.ext_instance;
    a->judged_valid[seat] = 1;
    if (guarded) a->blocks++;
    else a->contacts++;
    return verdict;
}
