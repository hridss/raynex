// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_mapview.h"

#include <math.h>

int s2a_coop_map_project(const float m[12], const float world[3], float out[2]) {
    if (!m || !world || !out) return 0;
    for (int i = 0; i < 12; i++)
        if (!isfinite(m[i])) return 0;
    for (int i = 0; i < 3; i++)
        if (!isfinite(world[i])) return 0;
    out[0] = m[0] * world[0] + m[1] * world[1] + m[2] * world[2] + m[3];
    out[1] = m[4] * world[0] + m[5] * world[1] + m[6] * world[2] + m[7];
    return 1;
}

int s2a_coop_map_arrow(float me_x, float me_y, float tgt_x, float tgt_y, float half_w, float half_h, float *out_x,
                       float *out_y, float *angle, float *dist) {
    if (!out_x || !out_y || !isfinite(me_x) || !isfinite(me_y) || !isfinite(tgt_x) || !isfinite(tgt_y) ||
        !isfinite(half_w) || !isfinite(half_h) || half_w <= 0 || half_h <= 0)
        return -1;
    float dx = tgt_x - me_x, dy = tgt_y - me_y;
    float d = sqrtf(dx * dx + dy * dy);
    if (angle) *angle = d > 0 ? atan2f(dy, dx) : 0.0f;
    if (dist) *dist = d;
    if (dx >= -half_w && dx <= half_w && dy >= -half_h && dy <= half_h) {
        *out_x = tgt_x;
        *out_y = tgt_y;
        return 1;
    }
    // 区外：从本机沿目标方向推到可视区矩形边界，再留一点内缩，别压着边框
    float sx = fabsf(dx) > 0 ? half_w / fabsf(dx) : INFINITY;
    float sy = fabsf(dy) > 0 ? half_h / fabsf(dy) : INFINITY;
    float s = sx < sy ? sx : sy;
    if (!isfinite(s) || s <= 0) s = 0;
    const float inset = 0.96f;
    *out_x = me_x + dx * s * inset;
    *out_y = me_y + dy * s * inset;
    return 0;
}
