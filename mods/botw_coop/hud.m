// SPDX-License-Identifier: Apache-2.0
#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#include <dlfcn.h>
#include <os/lock.h>
#include "../../graphics/nvn/gfx/nvn/nvn_present_fit.h"
#include "buddy_input.h"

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

static NSString *map_tip(const coop_hud *h) {
    if (!h->full_map || !h->choice || h->choice > h->count) return nil;
    const coop_arrow *a = &h->arrows[h->choice-1];
    NSString *name = [NSString stringWithUTF8String:a->seat.name];
    if (!name.length) name = [NSString stringWithFormat:@"队友 %d", a->id];
    return [NSString stringWithFormat:@"%@   A 传送", name];
}

static void draw_buddy_ui(CGSize size, const coop_hud *h) {
    NSString *text = map_tip(h);
    CGFloat x = 640, y = 100;
    if (text) {
        const coop_arrow *a = &h->arrows[h->choice-1];
        x += a->x;
        y = 360 + a->y + (a->y > 285 ? -44 : 44);
    } else if (h->menu == 2) {
        text = h->disabled ? @"联机房间    X 开启队友传送    B 返回" :
            @"联机房间    A 传送到队友（同区最近）    X 关闭传送    B 返回";
        y = 360;
    } else if (h->menu) text = @"ZL + ZR    联机房间";
    else if (h->notice[0]) text = [NSString stringWithUTF8String:h->notice];
    if (!text.length) return;
    CGContextRef ctx = NSGraphicsContext.currentContext.CGContext;
    CGContextScaleCTM(ctx, size.width/1280., size.height/720.);
    NSDictionary *style = @{ NSFontAttributeName: [NSFont systemFontOfSize:18 weight:NSFontWeightSemibold],
                            NSForegroundColorAttributeName: NSColor.whiteColor };
    NSSize s = [text sizeWithAttributes:style];
    CGFloat w = MIN(1240, ceil(s.width)+32);
    NSRect box = NSMakeRect(MAX(12, MIN(x-w/2, 1268-w)), y-19, w, 38);
    [[NSColor colorWithCalibratedWhite:.06 alpha:.9] setFill];
    [[NSBezierPath bezierPathWithRoundedRect:box xRadius:9 yRadius:9] fill];
    [text drawAtPoint:NSMakePoint(box.origin.x+16, y-s.height/2) withAttributes:style];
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
    CGContextSaveGState(ctx);
    draw_arrows(ctx, size, hud);
    CGContextRestoreGState(ctx);
    draw_buddy_ui(size, &hud);
    coop_buddy_drawn(&hud);
}
@end

// 游戏线程只提交值拷贝。主线程忙时不排队第二条任务，但必须把「最新一帧」记下：
//   旧写法在主线程忙时直接丢掉发布，最后那条「队友都走了」的空帧一旦被丢就不会再有第二条隐藏，
//   箭头会一直留在小地图上，直到下一次发布。
static coop_hud g_hud_latest;
static os_unfair_lock g_hud_lock = OS_UNFAIR_LOCK_INIT;
static int g_hud_pending;   // 1 = 已有一条主线程任务在排队

static RaynexCoopMapView *g_hud_view;

// AppMap 在同一次入队后可以回调多次。第一次仍是这张底图的坐标，后续回调
// 已在移动下一张图。按直连的入队序号保存首份快照，绘制时再看哪张真正上了屏。
// 只对大地图保留短历史，队列深度随宿主变化，不按固定帧数延迟。
enum { MAP_HISTORY = 16 };
static struct { uint64_t ticket; coop_hud hud; } g_map_history[MAP_HISTORY];
static uint64_t g_map_ticket;
static double (*map_presented_time)(uint64_t);

static uint64_t map_queue_ticket(void) {
    static void (*progress)(uint64_t *);
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        progress = dlsym(RTLD_MAIN_ONLY, "nvn_be_present_progress");
        map_presented_time = dlsym(RTLD_MAIN_ONLY, "nvn_be_presented_time");
    });
    if (!progress || !map_presented_time) return 0;
    uint64_t out[6] = {0};
    progress(out);
    return out[0];
}

// 与 g_hud_latest 同锁。关图、清空、换人或序号回退都不能重放上一批箭头。
static void map_remember(uint64_t ticket, const coop_hud *frame) {
    if (!ticket) {
        g_map_ticket = 0;
        return;
    }
    int reset = !g_map_ticket || ticket < g_map_ticket || frame->count != g_hud_latest.count ||
                frame->room != g_hud_latest.room || frame->area != g_hud_latest.area ||
                frame->owner != g_hud_latest.owner;
    for (int i = 0; !reset && i < frame->count; ++i) {
        const coop_arrow *a = &frame->arrows[i], *b = &g_hud_latest.arrows[i];
        reset = a->id != b->id || a->seat.session != b->seat.session ||
                a->seat.joined_ns != b->seat.joined_ns;
    }
    if (reset) memset(g_map_history, 0, sizeof g_map_history);
    else if (ticket == g_map_ticket) return;
    g_map_ticket = ticket;
    g_map_history[ticket % MAP_HISTORY].ticket = ticket;
    g_map_history[ticket % MAP_HISTORY].hud = *frame;
}

// 快照和排队状态一起交接。仅原子修改 pending 时，下一次写入可能覆盖主线程正在复制的箭头。
static coop_hud coop_hud_take(void) {
    os_unfair_lock_lock(&g_hud_lock);
    coop_hud snapshot = g_hud_latest;
    if (g_map_ticket) snapshot.choice = 0; // 尚无已上屏底图时不能按未来帧选人
    for (uint64_t i = 0; i < MAP_HISTORY && i < g_map_ticket; ++i) {
        uint64_t ticket = g_map_ticket - i;
        if (g_map_history[ticket % MAP_HISTORY].ticket != ticket) continue;
        // 直连返回 0 表示尚未上屏，负值表示该帧已被丢弃。
        if (map_presented_time(ticket) > 0) {
            snapshot = g_map_history[ticket % MAP_HISTORY].hud;
            break;
        }
    }
    g_hud_pending = 0;
    os_unfair_lock_unlock(&g_hud_lock);
    return snapshot;
}

static void coop_hud_main(void) {
    coop_hud snapshot = coop_hud_take();
    if (!snapshot.count && !snapshot.menu && !snapshot.notice[0]) {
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
    uint64_t ticket = frame->full_map && frame->count ? map_queue_ticket() : 0;
    os_unfair_lock_lock(&g_hud_lock);
    map_remember(ticket, frame);
    g_hud_latest = *frame;
    int pending = g_hud_pending;
    g_hud_pending = 1;
    os_unfair_lock_unlock(&g_hud_lock);
    if (pending) return;
    dispatch_async(dispatch_get_main_queue(), ^{ coop_hud_main(); });
}
