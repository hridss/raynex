// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "../coop_overlay.h"
#include "../../mods/botw_coop/visuals.h"
#include <stdio.h>

static int checks, failures;
#define CHECK(expr) do { ++checks; if (!(expr)) { ++failures; \
    fprintf(stderr, "line %d: %s\n", __LINE__, #expr); } } while (0)

// 与宿主同名的同步接收端，覆盖插件真实的符号查找和共享帧转换。
static coop_overlay_frame received;
static int publications;
void s2a_ios_coop_overlay_publish(const coop_overlay_frame *frame) {
    ++publications;
    received = *frame;
}

static bool submit(coop_overlay_state *s, const coop_hud *frame, double now) {
    int before = publications;
    coop_hud_publish(frame);
    CHECK(publications == before + 1);
    return coop_overlay_submit(s, &received, now);
}

static void lifecycle(void) {
    coop_overlay_state s = {0};
    coop_hud map = {.scale = 1, .full_map = 1, .count = 2,
                    .arrows = {{.id = 0, .x = 12}, {.id = 7, .x = -20}}};
    CHECK(!coop_overlay_enabled(NULL) && !coop_overlay_enabled("") && !coop_overlay_enabled("0"));
    CHECK(coop_overlay_enabled("1") && !coop_overlay_enabled("10"));
    CHECK(!submit(&s, &map, 0));
    CHECK(coop_overlay_sample(&s, 0).count == 0);

    // 同一帧只唤醒一次。生产方改写栈上帧不能影响已发布的快照。
    coop_overlay_reset(&s, true);
    CHECK(submit(&s, &map, 1));
    CHECK(!submit(&s, &map, 1));
    map.arrows[0].x = 34;
    coop_overlay_frame shown = coop_overlay_sample(&s, 1);
    CHECK(shown.count == 2 && shown.full_map && shown.arrows[0].center.x == 12);
    CHECK(shown.arrows[1].id == 7 && shown.arrows[1].center.x == -20);
    CHECK(!submit(&s, &map, 1.1));
    CHECK(coop_overlay_sample(&s, 1.1).arrows[0].center.x == 34);

    // 关图可能直接回到小地图。退房时只发布一次空帧，必须覆盖待显示的末帧。
    coop_hud mini = {.cx = 510, .cy = -240, .scale = 1, .count = 1, .arrows = {{.id = 7}}};
    submit(&s, &mini, 1.2);
    shown = coop_overlay_sample(&s, 1.2);
    CHECK(!shown.full_map && shown.count == 1 && shown.arrows[0].id == 7);
    submit(&s, &map, 1.3);
    submit(&s, &(coop_hud){.scale = 1}, 1.31);
    CHECK(!coop_overlay_sample(&s, 1.32).count && !s.running);
    CHECK(!submit(&s, &(coop_hud){0}, 1.33));

    // 模块卸载时的全零帧、显式缺帧、完全停发都有界清空。
    CHECK(submit(&s, &map, 2));
    submit(&s, &(coop_hud){0}, 2.01);
    CHECK(!coop_overlay_sample(&s, 2.02).count && !s.running);
    CHECK(submit(&s, &map, 3));
    submit(&s, NULL, 3.01);
    CHECK(!coop_overlay_sample(&s, 3.02).count);
    CHECK(submit(&s, &map, 4));
    CHECK(!submit(&s, &map, 4.125));
    CHECK(coop_overlay_sample(&s, 4.25).count == 2);
    CHECK(!coop_overlay_sample(&s, 4.375).count && !s.running);
    CHECK(!coop_overlay_sample(&s, 5).count);

    // 旧窗口尚未取帧就被替换，脱窗期间发布也不能带进新窗口。
    CHECK(submit(&s, &map, 6));
    coop_overlay_reset(&s, false);
    CHECK(!submit(&s, &map, 6.01));
    coop_overlay_reset(&s, true);
    CHECK(!coop_overlay_sample(&s, 6.02).count);
    CHECK(submit(&s, &mini, 6.03));
    CHECK(coop_overlay_sample(&s, 6.04).count == 1);
    submit(&s, &(coop_hud){.full_map = 1, .scale = 1}, 6.05);
    CHECK(!coop_overlay_sample(&s, 6.06).count);

    // 坏坐标不进图层，仍有效的队友继续显示。
    map.arrows[0].x = NAN;
    CHECK(submit(&s, &map, 6.1));
    shown = coop_overlay_sample(&s, 6.11);
    CHECK(shown.count == 1 && shown.arrows[0].id == 7);
    map.count = 9;
    submit(&s, &map, 7);
    CHECK(!coop_overlay_sample(&s, 7).count);
    map.count = 1;
    map.arrows[0].x = 0;
    map.arrows[0].angle = NAN;
    CHECK(!submit(&s, &map, 8));
    CHECK(!coop_overlay_sample(&s, 8).count);
}

static void placement(void) {
    CGSize size = CGSizeMake(1600, 720);
    coop_hud map = {.scale = 1, .full_map = 1, .count = 1,
                    .arrows = {{.x = -200, .y = 35, .angle = -1.57079633f}}};
    coop_hud_publish(&map);
    CHECK(!memcmp(received.blue, coop_peer_blue, sizeof received.blue));
    CGAffineTransform t = coop_overlay_transform(&received, 0, size);
    CHECK(t.tx == 550 && t.ty == 325);
    CGPoint tip = CGPointApplyAffineTransform(CGPointMake(0, 10), t);
    CHECK(fabs(tip.x - 562.5) < .001 && fabs(tip.y - 325) < .001);

    // 2x 屏、分屏容器有偏移。16:9 原图两侧各留 80 点，画幅匹配则铺满。
    CGRect layer = CGRectMake(5, 30, 800, 360);
    CGRect picture = coop_overlay_picture(layer, size, 1280, 720, false);
    CHECK(CGRectEqualToRect(picture, CGRectMake(85, 30, 640, 360)));
    t = coop_overlay_transform(&received, 0, picture.size);
    CHECK(picture.origin.x + t.tx == 305 && picture.origin.y + t.ty == 192.5);
    CHECK(CGRectEqualToRect(coop_overlay_picture(layer, size, 1600, 720, false), layer));
    CHECK(CGRectEqualToRect(coop_overlay_picture(layer, CGSizeZero, 0, 0, false), layer));
    // 画幅差小于 1% 但超过一像素，直连铺满，通用仍留边。
    CGRect narrow = CGRectMake(0, 0, 1288, 720);
    CHECK(CGRectEqualToRect(coop_overlay_picture(narrow, narrow.size, 1280, 720, false), narrow));
    CHECK(CGRectEqualToRect(coop_overlay_picture(narrow, narrow.size, 1280, 720, true),
                            CGRectMake(4, 0, 1280, 720)));

    // 远端点已经贴边，直接使用发布的坐标。小地图在宽屏仍等比，面板缩放不移中心。
    coop_hud mini = {.cx = 510, .cy = -240, .scale = .5f, .count = 1};
    CHECK(coop_project(&mini.arrows[0], 7, 1000, 0, 180, 0));
    CHECK(mini.arrows[0].rim);
    coop_hud_publish(&mini);
    t = coop_overlay_transform(&received, 0, size);
    CHECK(received.arrows[0].stroke == 2);
    CHECK(fabs(t.tx - 1348) < .001 && t.ty == 600);
    tip = CGPointApplyAffineTransform(CGPointMake(0, 10), t);
    CHECK(fabs(tip.y - 597) < .001);
    CHECK(coop_project(&mini.arrows[0], 0, 0, 0, 180, 0));
    coop_hud_publish(&mini);
    t = coop_overlay_transform(&received, 0, size);
    CHECK(received.arrows[0].opacity == .76);
    CHECK(mini.arrows[0].nearby && fabs(t.d + .216) < .001);
}

int main(void) {
    lifecycle();
    placement();
    printf("coop_overlay: %d/%d checks passed\n", checks - failures, checks);
    return failures != 0;
}
