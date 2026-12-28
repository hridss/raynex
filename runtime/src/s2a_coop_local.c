// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// co-op 本机快照纯值计算，便于用固定样本单测。
#include "s2a_coop_local.h"

#include <math.h>
#include <string.h>
#include <stdio.h>

void s2a_coop_track_reset(s2a_coop_track *t) {
    memset(t, 0, sizeof *t);
}

float s2a_coop_yaw_from_matrix(const float m[12]) {
    return atan2f(m[2], m[0]) * 57.29577951308232f;
}

float s2a_coop_track_update(s2a_coop_track *t, const float pos[3], uint64_t now_ns) {
    if (!isfinite(pos[0]) || !isfinite(pos[1]) || !isfinite(pos[2])) {
        s2a_coop_track_reset(t);
        return 0;
    }
    if (!t->have) {
        memcpy(t->pos, pos, sizeof t->pos);
        t->at_ns = now_ns;
        t->have = 1;
        return t->ground;
    }
    if (now_ns <= t->at_ns) {
        s2a_coop_track_reset(t);
        memcpy(t->pos, pos, sizeof t->pos);
        t->at_ns = now_ns;
        t->have = 1;
        return 0;
    }
    float dx = pos[0] - t->pos[0], dy = pos[1] - t->pos[1], dz = pos[2] - t->pos[2];
    double dt = (double)(now_ns - t->at_ns) / 1e9;
    float raw = (float)(sqrt(dx * dx + dz * dz) / dt);
    float raw_vertical = (float)(dy / dt);
    if (raw > 40.0f || fabsf(raw_vertical) > 60.0f) raw = raw_vertical = 0;   // 异常瞬移不作为速度
    t->ground += (raw - t->ground) * 0.25f;
    t->vertical += (raw_vertical - t->vertical) * 0.25f;
    memcpy(t->pos, pos, sizeof t->pos);
    t->at_ns = now_ns;
    return t->ground;
}

static uint32_t area_crc32(const unsigned char *d, size_t n) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) {
        crc ^= d[i];
        for (int k = 0; k < 8; k++) crc = (crc & 1u) ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
    }
    return ~crc;
}

uint32_t s2a_coop_area_hash(const char *type, const char *name, char *text, size_t cap) {
    if (!type) type = "";
    if (!name) name = "";
    char buf[96];
    if (!strcmp(type, "MainField")) snprintf(buf, sizeof buf, "%s", type);
    else snprintf(buf, sizeof buf, "%.40s/%.40s", type, name);
    if (text && cap) snprintf(text, cap, "%s", buf);
    return area_crc32((const unsigned char *)buf, strlen(buf));
}
