// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#import <TargetConditionals.h>
#if TARGET_OS_IOS
#import <UIKit/UIKit.h>
#import <QuartzCore/QuartzCore.h>
#include <os/lock.h>
#include "coop_overlay.h"

double s2a_cpatch_present_aspect(void);
void s2a_direct_out_size(int *w, int *h);
int nxgal_present_frame(int32_t *w, int32_t *h, float *ax, float *ay, int32_t *stretched);

static CGRect picture_rect(CALayer *game, UIView *background) {
    if (!game.superlayer || game.hidden || !background.window) return CGRectZero;
    CGRect rect = [game convertRect:game.bounds toLayer:background.layer];
    if (![game isKindOfClass:CAMetalLayer.class]) return rect;
    CGSize pixels = ((CAMetalLayer *)game).drawableSize;
    float ax, ay;
    int32_t stretched;
    if (nxgal_present_frame(NULL, NULL, &ax, &ay, &stretched))
        return stretched ? rect : coop_overlay_picture(rect, pixels, ax, ay, true);
    double aspect = s2a_cpatch_present_aspect();
    if (aspect > 0) return coop_overlay_picture(rect, pixels, aspect, 1, false);
    int w, h;
    s2a_direct_out_size(&w, &h);
    return coop_overlay_picture(rect, pixels, w, h, false);
}

@interface S2ACoopOverlay : UIView
@property(nonatomic, weak) CALayer *game;
- (void)refresh:(CADisplayLink *)sender;
@end

// 一次只有一个出图层。跨线程只交接值，不让队列持有插件地址或旧窗口。
static __weak S2ACoopOverlay *overlay;
static os_unfair_lock inbox_lock = OS_UNFAIR_LOCK_INIT;
static coop_overlay_state inbox;

__attribute__((visibility("default"), used))
void s2a_ios_coop_overlay_publish(const coop_overlay_frame *frame) {
    os_unfair_lock_lock(&inbox_lock);
    bool wake = coop_overlay_submit(&inbox, frame, CACurrentMediaTime());
    os_unfair_lock_unlock(&inbox_lock);
    if (wake) dispatch_async(dispatch_get_main_queue(), ^{ [overlay refresh:nil]; });
}

@implementation S2ACoopOverlay {
    CADisplayLink *_link;
    coop_overlay_frame _shown;
    CAShapeLayer *_markers[COOP_OVERLAY_SLOTS];
}

- (void)stop {
    [_link invalidate];
    _link = nil;
    self.hidden = YES;
    _shown = (coop_overlay_frame){0};
    for (int i = 0; i < COOP_OVERLAY_SLOTS; ++i) {
        [_markers[i] removeFromSuperlayer];
        _markers[i] = nil;
    }
}

- (void)resetForScene:(NSNotification *)note {
    if (self != overlay) return;
    UIWindowScene *scene = self.window.windowScene;
    BOOL active = self.window && scene.activationState != UISceneActivationStateBackground &&
                  scene.activationState != UISceneActivationStateUnattached;
    if (note) active = [note.name isEqual:UISceneWillEnterForegroundNotification];
    os_unfair_lock_lock(&inbox_lock);
    coop_overlay_reset(&inbox, active);
    os_unfair_lock_unlock(&inbox_lock);
    [self stop];
}

- (void)didMoveToWindow {
    [super didMoveToWindow];
    NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
    [self resetForScene:nil];
    UIWindowScene *scene = self.window.windowScene;
    for (NSString *name in @[UISceneDidDisconnectNotification, UISceneDidEnterBackgroundNotification,
                             UISceneWillEnterForegroundNotification]) {
        [center removeObserver:self name:name object:nil];
        if (scene) [center addObserver:self selector:@selector(resetForScene:) name:name object:scene];
    }
}

static CAShapeLayer *marker(const float blue[3]) {
    UIBezierPath *path = [UIBezierPath bezierPath];
    [path moveToPoint:CGPointMake(0, 10)];
    [path addLineToPoint:CGPointMake(-7, -7)];
    [path addLineToPoint:CGPointMake(0, -4)];
    [path addLineToPoint:CGPointMake(7, -7)];
    [path closePath];
    CAShapeLayer *layer = [CAShapeLayer layer];
    layer.bounds = CGRectMake(-12, -12, 24, 24);
    layer.path = path.CGPath;
    layer.lineJoin = kCALineJoinRound;
    layer.strokeColor = [UIColor colorWithRed:.05 green:.04 blue:.03 alpha:1].CGColor;
    layer.fillColor = [UIColor colorWithRed:blue[0] green:blue[1] blue:blue[2] alpha:1].CGColor;
    return layer;
}

- (void)refresh:(CADisplayLink *)sender {
    if (self != overlay || (sender && sender != _link)) return;
    os_unfair_lock_lock(&inbox_lock);
    coop_overlay_frame frame = coop_overlay_sample(&inbox, CACurrentMediaTime());
    os_unfair_lock_unlock(&inbox_lock);
    if (!frame.count) { [self stop]; return; }
    if (!_link) {
        _link = [CADisplayLink displayLinkWithTarget:self selector:@selector(refresh:)];
        [_link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    }

    CGRect picture = picture_rect(self.game, self.superview);
    if (CGRectEqualToRect(picture, self.frame) && !memcmp(&_shown, &frame, sizeof frame)) return;
    _shown = frame;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    self.frame = picture;
    self.hidden = CGRectIsEmpty(picture);
    bool visible[COOP_OVERLAY_SLOTS] = {0};
    for (int i = 0; i < frame.count; ++i) {
        int slot = frame.arrows[i].id;
        if ((unsigned)slot >= COOP_OVERLAY_SLOTS) continue;
        visible[slot] = true;
        if (!_markers[slot]) {
            _markers[slot] = marker(frame.blue);
            [self.layer addSublayer:_markers[slot]];
        }
        _markers[slot].affineTransform = coop_overlay_transform(&frame, i, picture.size);
        _markers[slot].lineWidth = frame.arrows[i].stroke;
        _markers[slot].opacity = frame.arrows[i].opacity;
    }
    for (int slot = 0; slot < COOP_OVERLAY_SLOTS; ++slot) {
        if (visible[slot]) continue;
        [_markers[slot] removeFromSuperlayer];
        _markers[slot] = nil;
    }
    [CATransaction commit];
}
@end

// 主线程随出图层一起挂接。仅显式启用时创建视图，虚拟手柄与诊断面板仍在背景之上。
void s2a_ios_coop_overlay_attach(UIView *background, CALayer *game) {
    BOOL enabled = coop_overlay_enabled(getenv("S2A_COOP_OVERLAY"));
    if (enabled && overlay.superview == background && overlay.game == game) return;
    [overlay removeFromSuperview];
    if (!enabled) return;
    S2ACoopOverlay *view = [S2ACoopOverlay new];
    view.game = game;
    view.opaque = NO;
    view.hidden = YES;
    view.clipsToBounds = YES;
    view.userInteractionEnabled = NO;
    view.accessibilityElementsHidden = YES;
    overlay = view;
    [background addSubview:view];
}
#endif
