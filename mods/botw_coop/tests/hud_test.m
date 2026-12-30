// SPDX-License-Identifier: Apache-2.0
#include "../hud.m"
#include <assert.h>

int main(void) {
    // 主线程尚未取帧时连续发布，最后一帧必须完整保留，退出时的空帧也一样。
    dispatch_apply(5000, dispatch_get_global_queue(0, 0), ^(size_t i) {
        coop_hud update = {.cx = i, .cy = -(float)i, .count = 1};
        coop_hud_publish(&update);
    });
    coop_hud latest = coop_hud_take();
    assert(latest.count == 1 && latest.cx == -latest.cy);
    coop_hud_publish(&latest);
    coop_hud_publish(&(coop_hud){0});
    assert(!coop_hud_take().count);

    // 在离屏位图走实际绘制代码，检查箭头中心的像素、透明背景和宽屏居中。
    for (int w = 1280; w <= 1600; w += 320) {
        uint8_t *pixels = calloc(w * 720, 4);
        CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
        CGContextRef ctx = CGBitmapContextCreate(pixels, w, 720, 8, w*4, rgb,
                                                  kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
        assert(ctx);
        coop_hud hud = {.cx=510, .cy=-240, .scale=1, .count=2};
        assert(coop_project(&hud.arrows[0], 0, -50, 0, 180, 0));
        assert(coop_project(&hud.arrows[1], 1, 50, 0, 90, 0));
        CGContextSaveGState(ctx);
        draw_arrows(ctx, CGSizeMake(w,720), hud);
        CGContextRestoreGState(ctx);
        uint8_t *center = pixels + 4*(600*w + w/2 + 510);
        // 对端无论是房主还是访客都画蓝色。缩放只改变图形，不挪动投影中心。
        for (int x = -25; x <= 25; x += 50) {
            const uint8_t *p = center + x * 4;
            assert(p[2] > 200 && p[0] < 60 && p[1] < 170);
        }
        assert(center[3] == 0);
        // 720p 下，竖直箭头含描边约 11 像素高。近距离应再缩小。
        for (int near = 0; near <= 1; ++near) {
            CGContextClearRect(ctx, CGRectMake(0, 0, w, 720));
            coop_hud sample = {.scale=1, .count=1};
            sample.arrows[0] = (coop_arrow){.id=7, .nearby=near};
            CGContextSaveGState(ctx);
            draw_arrows(ctx, CGSizeMake(w,720), sample);
            CGContextRestoreGState(ctx);
            int height = 0;
            for (int y = 0; y < 720; ++y) {
                for (int x = w/2-12; x <= w/2+12; ++x) {
                    if (pixels[4*(y*w+x)+3] < 64) continue;
                    height++;
                    break;
                }
            }
            printf("HUD width=%d near=%d height=%d\n", w, near, height);
            assert(near ? height >= 7 && height <= 9 : height >= 10 && height <= 12);
        }
        // 大地图随视图平移。宿主的 1280×720 布局铺满实际画布，两轴分别缩放；
        // 非 16:9 时仍用 MIN(w/1280, h/720) 会把队友箭头绘制在错误的地图位置。
        CGContextClearRect(ctx, CGRectMake(0, 0, w, 720));
        coop_hud map = {.scale=1, .count=1, .full_map=1, .arrows={{.x=-200, .y=35}}};
        draw_arrows(ctx, CGSizeMake(w,720), map);
        int map_x = w/2 - 200*w/1280;
        const uint8_t *mid = pixels + 4*((360-35)*w + map_x);
        assert(mid[2] > 200 && mid[0] < 60 && center[3] == 0);
        assert(mid[3 - 9*w*4] > 200 && mid[3 - 12*w*4] == 0);
        if (w != 1280) assert(pixels[4*((360-35)*w + w/2-200) + 3] == 0);
        CGContextRelease(ctx);
        CGColorSpaceRelease(rgb);
        free(pixels);
    }
    // 反之，比 16:9 更窄的画布也按实际高度缩放纵向坐标，不能沿用宽度算出的等比系数。
    {
        enum { W = 1600, H = 960 };
        uint8_t *pixels = calloc((size_t)W*H, 4);
        CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
        CGContextRef ctx = CGBitmapContextCreate(pixels, W, H, 8, W*4, rgb,
                                                  kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
        assert(ctx);
        coop_hud map = {.scale=1, .count=1, .full_map=1, .arrows={{.x=-200, .y=300}}};
        CGContextSaveGState(ctx);
        draw_arrows(ctx, CGSizeMake(W,H), map);
        CGContextRestoreGState(ctx);
        int x = W/2 - 200*W/1280, row = H/2 - 300*H/720;
        const uint8_t *mid = pixels + 4*(row*W + x);
        assert(mid[2] > 200 && mid[0] < 60);
        assert(pixels[4*((H/2 - 300*5/4)*W + x) + 3] == 0);
        CGContextRelease(ctx);
        CGColorSpaceRelease(rgb);
        free(pixels);
    }
    puts("ok   HUD 蓝色队友箭头、常规与近距尺寸、透明背景、宽屏居中");
}
