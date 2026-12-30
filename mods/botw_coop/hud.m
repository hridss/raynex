// SPDX-License-Identifier: Apache-2.0
#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#include <dlfcn.h>
#include <os/lock.h>
#include "../../graphics/nvn/gfx/nvn/nvn_present_fit.h"
#include "visuals.h"

@interface RaynexCoopMapView : NSView {
@public coop_hud hud;
}
@end

@implementation RaynexCoopMapView
- (NSView *)hitTest:(NSPoint)p { return nil; }
- (BOOL)isFlipped { return NO; }
- (BOOL)isAccessibilityElement { return NO; }

// 直连 present_blit 按补丁画幅或实际源图等比居中。先在 drawable 像素中算视口，
// 再把 Metal 左上原点换成 HUD 左下原点的点坐标。固定输出时图层自身还会留边。
static CGRect full_map_rect(CAMetalLayer *layer, CGSize size) {
    CGSize d = layer.drawableSize;
    if (d.width <= 0 || d.height <= 0) return (CGRect){CGPointZero, size};

    // 只查询宿主已有的画幅和 HUD 读数。没有这些导出的宿主仍可独立装载插件。
    static double (*aspect)(void);
    static void (*out_size)(int *, int *);
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        aspect = dlsym(RTLD_MAIN_ONLY, "s2a_cpatch_present_aspect");
        out_size = dlsym(RTLD_MAIN_ONLY, "s2a_direct_out_size");
    });
    double a = aspect ? aspect() : 0;
    int w = 0, h = 0;
    if (a <= 0 && out_size) out_size(&w, &h);
    pf_vp v = {0, 0, d.width, d.height};
    if (a > 0) v = pf_viewport(d.width, d.height, a, 1);
    else if (w > 0 && h > 0) v = pf_viewport(d.width, d.height, w, h);

    CGFloat sx = size.width/d.width, sy = size.height/d.height;
    if ([layer.contentsGravity isEqualToString:kCAGravityResizeAspect]) sx = sy = MIN(sx, sy);
    return CGRectMake((size.width - d.width*sx)/2 + v.x*sx,
                      (size.height - d.height*sy)/2 + (d.height - v.y - v.h)*sy,
                      v.w*sx, v.h*sy);
}

static void draw_arrows(CGContextRef ctx, CGSize size, coop_hud hud) {
    CGFloat k = MIN(size.width/1280., size.height/720.);
    // 大地图坐标按出图视口两轴各自铺满，不能沿用常规 HUD 的等比适应。否则宽高比不是
    // 16:9 时，焦点框横移会让底图和箭头以不同倍率移动，队友标记相对地标持续漂移。
    CGFloat sx = hud.full_map ? size.width/1280. : k;
    CGFloat sy = hud.full_map ? size.height/720. : k;

    CGContextTranslateCTM(ctx, size.width/2 + sx*hud.cx, size.height/2 + sy*hud.cy);
    CGContextScaleCTM(ctx, sx*hud.scale, sy*hud.scale);
    for (int i = 0; i < hud.count; ++i) {
        coop_arrow a = hud.arrows[i];
        CGContextSaveGState(ctx);
        CGContextTranslateCTM(ctx, a.x, a.y);
        CGContextRotateCTM(ctx, a.angle);
        // 本机箭头由游戏绘制。队友统一用小蓝箭头，接近本机时再缩小、淡化。
        CGFloat scale = hud.full_map ? 1 : .60 * (a.nearby ? .72 : 1);
        CGContextScaleCTM(ctx, scale, scale);
        if (a.nearby) CGContextSetAlpha(ctx, .76);
        CGContextMoveToPoint(ctx, 0, 10);
        CGContextAddLineToPoint(ctx, -7, -7);
        CGContextAddLineToPoint(ctx, 0, -4);
        CGContextAddLineToPoint(ctx, 7, -7);
        CGContextClosePath(ctx);
        CGContextSetLineJoin(ctx, kCGLineJoinRound);
        CGContextSetLineWidth(ctx, 1.6);
        CGContextSetRGBStrokeColor(ctx, .05, .04, .03, 1);
        CGContextSetRGBFillColor(ctx, coop_peer_blue[0], coop_peer_blue[1], coop_peer_blue[2], 1);
        CGContextDrawPath(ctx, kCGPathFillStroke);
        CGContextRestoreGState(ctx);
    }
}

- (void)drawRect:(NSRect)rect {
    CGContextRef ctx = NSGraphicsContext.currentContext.CGContext;
    CGContextClearRect(ctx, rect);
    CGSize size = self.bounds.size;
    if (hud.full_map && [self.superview.layer isKindOfClass:CAMetalLayer.class]) {
        CGRect picture = full_map_rect((CAMetalLayer *)self.superview.layer, size);
        CGContextClipToRect(ctx, picture);
        CGContextTranslateCTM(ctx, picture.origin.x, picture.origin.y);
        size = picture.size;
    }
    draw_arrows(ctx, size, hud);
}
@end

// 游戏线程只提交值拷贝。主线程忙时不排队第二条任务，但必须把「最新一帧」记下：
//   旧写法在主线程忙时直接丢掉发布，最后那条「队友都走了」的空帧一旦被丢就不会再有第二条隐藏，
//   箭头会一直留在小地图上，直到下一次发布。
static coop_hud g_hud_latest;
static os_unfair_lock g_hud_lock = OS_UNFAIR_LOCK_INIT;
static int g_hud_pending;   // 1 = 已有一条主线程任务在排队

static RaynexCoopMapView *g_hud_view;

// 快照和排队状态一起交接。仅原子修改 pending 时，下一次写入可能覆盖主线程正在复制的箭头。
static coop_hud coop_hud_take(void) {
    os_unfair_lock_lock(&g_hud_lock);
    coop_hud snapshot = g_hud_latest;
    g_hud_pending = 0;
    os_unfair_lock_unlock(&g_hud_lock);
    return snapshot;
}

static void coop_hud_main(void) {
    coop_hud snapshot = coop_hud_take();
    if (!snapshot.count) {
        if (g_hud_view) g_hud_view.hidden = YES;
        return;
    }
    if (!g_hud_view.window) {
        [g_hud_view removeFromSuperview];
        g_hud_view = nil;
        for (NSWindow *window in NSApp.windows) {
            NSView *surface = window.contentView;
            if (![surface.layer isKindOfClass:CAMetalLayer.class]) continue;
            g_hud_view = [[RaynexCoopMapView alloc] initWithFrame:surface.bounds];
            g_hud_view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
            g_hud_view.wantsLayer = YES;
            [surface addSubview:g_hud_view];
            NSLog(@"coop minimap: attached to %@", surface.class);
            break;
        }
    }
    if (!g_hud_view.window) return;
    g_hud_view->hud = snapshot;
    g_hud_view.hidden = NO;
    g_hud_view.needsDisplay = YES;
}

void coop_hud_publish(const coop_hud *frame) {
    if (!frame) return;
    os_unfair_lock_lock(&g_hud_lock);
    g_hud_latest = *frame;
    int pending = g_hud_pending;
    g_hud_pending = 1;
    os_unfair_lock_unlock(&g_hud_lock);
    if (pending) return;
    dispatch_async(dispatch_get_main_queue(), ^{ coop_hud_main(); });
}
