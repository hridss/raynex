// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.view.View;

/** 游戏画面上方、触控区下方的透明图层。只在 UI 线程绘制，不接管输入。 */
final class CoopHudView extends View {
    final CoopHud frames = new CoopHud(this::postInvalidateOnAnimation);
    private final Path arrow = new Path();
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);

    CoopHudView(Context context) {
        super(context);
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        arrow.moveTo(0, 10);
        arrow.lineTo(-7, -7);
        arrow.lineTo(0, -4);
        arrow.lineTo(7, -7);
        arrow.close();
        paint.setStrokeWidth(1.6f);
        paint.setStrokeJoin(Paint.Join.ROUND);
    }

    @Override protected void onDraw(Canvas canvas) {
        CoopHud.Frame frame = frames.take();
        if (frame == null) return;
        CoopHud.Layout layout = frame.layout(getWidth(), getHeight());
        for (CoopHud.Arrow peer : frame.arrows()) {
            int save = canvas.save();
            canvas.translate(layout.x(peer), layout.y(peer));
            float size = frame.size(peer);
            canvas.scale(layout.sx() * size, -layout.sy() * size);
            canvas.rotate(peer.degrees());
            int alpha = peer.nearby() ? 194 : 255;
            paint.setStyle(Paint.Style.FILL);
            paint.setARGB(alpha, 15, 122, 255);
            canvas.drawPath(arrow, paint);
            paint.setStyle(Paint.Style.STROKE);
            paint.setARGB(alpha, 13, 10, 8);
            canvas.drawPath(arrow, paint);
            canvas.restoreToCount(save);
        }
    }
}
