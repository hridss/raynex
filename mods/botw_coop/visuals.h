// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <math.h>
#include <string.h>

// 两端都以自己的视角显示队友，箭头与护甲共用蓝色，材质强度单独控制。
static const float coop_peer_blue[3] = {.06f, .48f, 1};

typedef struct {
    int id, rim, nearby;
    float x, y, angle;
} coop_arrow;

typedef struct {
    float cx, cy, scale;
    int count, full_map;
    coop_arrow arrows[8];
} coop_hud;

void coop_hud_publish(const coop_hud *frame);

// 参考 mapmark.inc 的小地图实测比例。布局原点在中心，Y 向上，正北对应 yaw 180°。
static inline int coop_project(coop_arrow *a, int id, float dx, float dz, float yaw, float rotation) {
    float d = hypotf(dx, dz);
    if ((unsigned)id >= 8 || !isfinite(d) || !isfinite(yaw) || !isfinite(rotation)) return 0;
    float rad = rotation * .01745329252f, c = cosf(rad), s = sinf(rad);
    float k = .56f * .9f;
    int rim = d * k > 77.4f;
    if (rim) k = 76 / d;
    *a = (coop_arrow){id, rim, d < 9, (dx*c + dz*s)*k, (dx*s - dz*c)*k,
                      (yaw - 180 + rotation) * .01745329252f};
    return isfinite(a->angle) && isfinite(a->x) && isfinite(a->y);
}

static inline int coop_cloth(const char *name) {
    static const char *const skip[] = {"Skin","Hair","Face","Eye","Belt","Metal","Earring",
        "Finger","Lens","Glove","Jewel","Body","Boot","Shoe","Foot","Leather","Buckle","Strap"};
    if (!name || !*name) return 0;
    for (unsigned i = 0; i < sizeof skip / sizeof *skip; i++)
        if (strstr(name, skip[i])) return 0;
    return 1;
}
