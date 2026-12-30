// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#pragma once
#include <CoreGraphics/CoreGraphics.h>
#include <math.h>
#include <stdbool.h>
#include <string.h>
#include "../graphics/nvn/gfx/nvn/nvn_present_fit.h"

// 壳只接收布局坐标和画笔参数。插件侧在 coop_hud.c 读取共享帧，席位和房间数据不跨过此边界。
enum { COOP_OVERLAY_SLOTS = 8 };
typedef struct {
    int id;
    CGPoint center;
    CGFloat angle, size, stroke, opacity;
} coop_overlay_arrow;

typedef struct {
    int count;
    bool full_map;
    float blue[3];
    coop_overlay_arrow arrows[COOP_OVERLAY_SLOTS];
} coop_overlay_frame;

// 任意线程，同步复制。count 为 0 时撤下全部箭头。
void s2a_ios_coop_overlay_publish(const coop_overlay_frame *frame);
#ifdef __OBJC__
@class UIView, CALayer;
void s2a_ios_coop_overlay_attach(UIView *background, CALayer *game);
#endif

// running 包含主线程尚未处理的首次唤醒。发布、取帧和换窗均由调用方在同一把锁内完成。
typedef struct {
    coop_overlay_frame latest;
    double deadline;
    bool attached, running;
} coop_overlay_state;

static inline bool coop_overlay_enabled(const char *value) {
    return value && !strcmp(value, "1");
}

static inline void coop_overlay_reset(coop_overlay_state *state, bool attached) {
    *state = (coop_overlay_state){.attached = attached};
}

// now 为单调时钟秒数。只在从空闲转到有帧时请求主线程启动刷新。
static inline bool coop_overlay_submit(coop_overlay_state *state, const coop_overlay_frame *frame,
                                       double now) {
    if (!state->attached) return false;
    if (!frame || frame->count <= 0 || frame->count > COOP_OVERLAY_SLOTS) {
        state->latest = (coop_overlay_frame){0};  // 关图或最后一人离开可能只发一次，不能因已排队而丢掉。
        return false;
    }
    state->latest = *frame;
    state->deadline = now + .25;  // 生产者意外停发时也撤下箭头，静止的重复帧照常续期。
    bool wake = !state->running;
    state->running = true;
    return wake;
}

static inline coop_overlay_frame coop_overlay_sample(coop_overlay_state *state, double now) {
    if (!state->latest.count || now >= state->deadline)
        coop_overlay_reset(state, state->attached);
    return state->latest;
}

// Metal 与 UIKit 都用左上原点。先按 drawable 像素算留边，再换算为容器内的点。
static inline CGRect coop_overlay_picture(CGRect layer, CGSize pixels, double w, double h,
                                          bool generic) {
    if (!(pixels.width > 0 && pixels.height > 0 && w > 0 && h > 0)) return layer;
    pf_vp v;
    if (generic) {
        // gal_present.m 的 dst_rect 用 float 计算、截断后整数居中，铺满容差为一像素。
        int width = (int)pixels.width, height = (int)pixels.height;
        float ax = (float)w, ay = (float)h;
        float dw = width * fminf(1, height * ax / (width * ay));
        float dh = height * fminf(1, width * ay / (height * ax));
        int iw = width - dw < 1 ? width : (int)dw, ih = height - dh < 1 ? height : (int)dh;
        v = (pf_vp){(width - iw) / 2, (height - ih) / 2, iw, ih};
    } else {
        v = pf_viewport(pixels.width, pixels.height, w, h);
    }
    CGFloat sx = layer.size.width / pixels.width, sy = layer.size.height / pixels.height;
    return CGRectMake(layer.origin.x + v.x * sx, layer.origin.y + v.y * sy, v.w * sx, v.h * sy);
}

// 大地图铺满出图视口，小地图等比。Y 翻转同时作用于位置、箭尖和旋转方向。
static inline CGAffineTransform coop_overlay_transform(const coop_overlay_frame *frame, int index,
                                                       CGSize size) {
    const coop_overlay_arrow *a = &frame->arrows[index];
    double sx = size.width / 1280, sy = size.height / 720;
    if (!frame->full_map) sx = sy = fmin(sx, sy);
    double x = size.width / 2 + sx * a->center.x, y = size.height / 2 - sy * a->center.y;
    return CGAffineTransformRotate(CGAffineTransformMake(sx * a->size, 0, 0, -sy * a->size, x, y),
                                   a->angle);
}
