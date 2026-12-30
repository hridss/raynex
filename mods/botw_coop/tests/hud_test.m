// SPDX-License-Identifier: Apache-2.0
#include "../hud.m"
#include <assert.h>

// 模拟直连宿主的两个只读接口，测试中切换补丁画幅和上屏源图。
static double patch_aspect;
static int source_width = 1280;
double s2a_cpatch_present_aspect(void) { return patch_aspect; }
void s2a_direct_out_size(int *w, int *h) { *w = source_width; *h = 720; }

static void check_picture(int w, int h, int backing, CGSize drawable, double aspect,
                          coop_hud hud, int x, int row, int wrong_x, int wrong_row) {
    patch_aspect = aspect;
    NSRect bounds = NSMakeRect(0, 0, (CGFloat)w/backing, (CGFloat)h/backing);
    NSView *surface = [[NSView alloc] initWithFrame:bounds];
    CAMetalLayer *layer = [CAMetalLayer layer];
    surface.layer = layer;
    surface.wantsLayer = YES;
    layer.drawableSize = drawable;
    if (drawable.width != w || drawable.height != h) layer.contentsGravity = kCAGravityResizeAspect;
    RaynexCoopMapView *view = [[RaynexCoopMapView alloc] initWithFrame:bounds];
    [surface addSubview:view];
    view->hud = hud;

    uint8_t *pixels = calloc((size_t)w*h, 4);
    assert(pixels);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(pixels, w, h, 8, w*4, rgb,
                                              kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    assert(ctx);
    CGContextScaleCTM(ctx, backing, backing);
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:ctx flipped:NO];
    [view drawRect:bounds];
    [NSGraphicsContext restoreGraphicsState];
    const uint8_t *p = pixels + 4*(row*w + x);
    printf("HUD %dx%d @%dx drawable=%.0fx%.0f src=%dx720 aspect=%.3f expected=(%d,%d) blue=%d other=(%d,%d) alpha=%d\n",
           w, h, backing, drawable.width, drawable.height, source_width, aspect, x, row, p[2],
           wrong_x, wrong_row, pixels[4*(wrong_row*w+wrong_x)+3]);
    assert(p[2] > 200 && p[0] < 60);
    assert(pixels[4*(wrong_row*w+wrong_x)+3] == 0);
    CGContextRelease(ctx);
    CGColorSpaceRelease(rgb);
    free(pixels);
}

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
        // 大地图随视图平移。1280×720 布局铺满出图视口，两轴分别缩放；
        // 非 16:9 时仍用 MIN(w/1280, h/720) 会把队友箭头绘制在错误的地图位置。
        CGContextClearRect(ctx, CGRectMake(0, 0, w, 720));
        coop_hud map = {.scale=1, .count=1, .full_map=1, .arrows={{.x=-200, .y=35}}};
        CGContextSaveGState(ctx);
        draw_arrows(ctx, CGSizeMake(w,720), map);
        CGContextRestoreGState(ctx);
        int map_x = w == 1280 ? 440 : 550;
        const uint8_t *mid = pixels + 4*((360-35)*w + map_x);
        assert(mid[2] > 200 && mid[0] < 60 && center[3] == 0);
        assert(mid[3 - 9*w*4] > 200 && mid[3 - 12*w*4] == 0);
        if (w == 1600) {
            assert(pixels[4*(325*w + 600) + 3] == 0);
            // 朝右后尖端应在中心以右 12.5 像素处。仅移动中心、仍等比绘形会漏掉 +11。
            CGContextClearRect(ctx, CGRectMake(0, 0, w, 720));
            map.arrows[0].angle = -M_PI_2;
            draw_arrows(ctx, CGSizeMake(w,720), map);
            assert(mid[3 + 11*4] > 128 && mid[3 + 14*4] == 0);
        }
        CGContextRelease(ctx);
        CGColorSpaceRelease(rgb);
        free(pixels);
    }
    @autoreleasepool {
        coop_hud map = {.scale=1, .count=1, .full_map=1, .arrows={{.x=-200, .y=300}}};
        // 同一面板点。16:9 源左右各留 160 或上下各留 30，画幅匹配时铺满，2:1 则左右各留 80。
        check_picture(1600,720, 1, CGSizeMake(1600,720), 0, map, 600,60, 550,60);
        check_picture(1600,720, 1, CGSizeMake(1600,720), 1600./720, map, 550,60, 600,60);
        check_picture(1600,720, 1, CGSizeMake(1600,720), 2, map, 575,60, 550,60);
        check_picture(1600,960, 1, CGSizeMake(1600,960), 0, map, 550,105, 550,80);
        check_picture(1600,960, 1, CGSizeMake(1600,960), 1600./960, map, 550,80, 550,105);
        // 固定 1280×720 输出由图层等比居中。Retina 的点到像素转换只做一次。
        check_picture(1600,720, 1, CGSizeMake(1280,720), 0, map, 600,60, 550,60);
        check_picture(2560,1440, 2, CGSizeMake(2560,1440), 0, map, 880,120, 1080,420);
        check_picture(2560,1372, 2, CGSizeMake(2560,1372), 2560./1372, map, 880,114, 899,114);
        // 中心仍在图内，箭头右半部分不能盖到黑边。
        map.arrows[0] = (coop_arrow){.x=638, .angle=-M_PI_2};
        check_picture(1600,720, 1, CGSizeMake(1600,720), 0, map, 1438,360, 1442,360);
        // 源图本身已加宽时，未开画幅补丁也能铺满。
        source_width = 1600;
        map.arrows[0] = (coop_arrow){.x=-200, .y=300};
        check_picture(1600,720, 1, CGSizeMake(1600,720), 0, map, 550,60, 600,60);
        // 窄画布小地图仍等比，纵向偏移为 240 × 1.25。
        coop_hud small_map = {.cx=510, .cy=-240, .scale=1, .count=1};
        check_picture(1600,960, 1, CGSizeMake(1600,960), 0, small_map, 1437,780, 1437,800);
    }
    puts("ok   HUD 蓝色队友箭头、常规与近距尺寸、透明背景、大地图铺满与留边、Retina");
}
