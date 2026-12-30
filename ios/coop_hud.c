// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
// iOS 插件与 adapter.c 一起编译此文件。预编壳只编 ios/*.m，不依赖游戏模块头或其帧布局。
#include "coop_overlay.h"
#include "../mods/botw_coop/visuals.h"
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>

_Static_assert(sizeof(((coop_hud *)0)->arrows) / sizeof(coop_arrow) == COOP_OVERLAY_SLOTS,
               "coop overlay capacity mismatch");

static __typeof__(&s2a_ios_coop_overlay_publish) publish;
static pthread_once_t once = PTHREAD_ONCE_INIT;

static void resolve_overlay(void) {
    publish = dlsym(RTLD_MAIN_ONLY, "s2a_ios_coop_overlay_publish");
    if (!publish) fprintf(stderr, "【红】iOS 联机：宿主没有队友箭头叠加入口\n");
}

void coop_hud_publish(const coop_hud *hud) {
    pthread_once(&once, resolve_overlay);
    if (!publish) return;

    coop_overlay_frame frame = {0};
    if (hud && hud->count > 0 && hud->count <= COOP_OVERLAY_SLOTS &&
        isfinite(hud->cx) && isfinite(hud->cy) && isfinite(hud->scale) && hud->scale > 0) {
        frame.full_map = hud->full_map;
        memcpy(frame.blue, coop_peer_blue, sizeof frame.blue);
        for (int i = 0; i < hud->count; ++i) {
            const coop_arrow *a = &hud->arrows[i];
            if ((unsigned)a->id >= COOP_OVERLAY_SLOTS || !isfinite(a->x) ||
                !isfinite(a->y) || !isfinite(a->angle)) continue;
            // 贴边点已投影，直接沿用原位和朝向。略加粗外描边以区分地图边线。
            frame.arrows[frame.count++] = (coop_overlay_arrow){
                .id = a->id,
                .center = CGPointMake(hud->cx + (double)a->x * hud->scale,
                                      hud->cy + (double)a->y * hud->scale),
                .angle = a->angle,
                .size = hud->scale * (hud->full_map ? 1 : .60 * (a->nearby ? .72 : 1)),
                .stroke = a->rim ? 2 : 1.6,
                .opacity = a->nearby ? .76 : 1,
            };
        }
    }
    publish(&frame);
}
