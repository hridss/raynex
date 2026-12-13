// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package org.s2arm.android;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.drawable.GradientDrawable;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.LinearLayout;

/**
 * 游戏内右上角常驻的两颗钮（同 iOS vpad.m _gear / _reportBtn）：齿轮开游戏内菜单，紧挨着左边的报修钮开报修页。
 * 同一套样式：36 见方、黑 45% 底、圆角 18、白色线条图标、间隔 8；放在安全区右上角，往里再让 4（短边 ≥ 500 dp 的大屏让 20）。
 * 淡出同 iOS wakeGear：刚显示时 0.9，3 秒后 0.4 秒淡到 0.35；点任一颗回到 0.9 重新计时。编辑按键位置期间收起。
 */
final class InGameButtons extends LinearLayout {
    static final float SHOWN_ALPHA = 0.9f, IDLE_ALPHA = 0.35f;
    static final long IDLE_AFTER_MS = 3000, FADE_MS = 400;
    private static final int SIZE_DP = 36, GAP_DP = 8, CORNER_DP = 18, BACKGROUND = 0x73000000;   // 0x73 = 黑 45%

    private final float dp;
    private final Runnable idle = () -> animate().alpha(IDLE_ALPHA).setDuration(FADE_MS);

    InGameButtons(Context context, Runnable openMenu, Runnable openReport) {
        super(context);
        dp = context.getResources().getDisplayMetrics().density;
        setOrientation(HORIZONTAL);
        // 报修在左、齿轮在最右边：设置钮贴着屏幕右边缘
        addView(button(context, Glyph.REPORT, R.string.report_title, openReport));
        View gear = button(context, Glyph.GEAR, R.string.ingame_settings, openMenu);
        LayoutParams gap = new LayoutParams(size(), size());
        gap.leftMargin = Math.round(GAP_DP * dp);
        addView(gear, gap);
        wake();
    }

    /** 回到看得清（0.9），3 秒后再淡出。 */
    void wake() {
        removeCallbacks(idle);
        animate().cancel();
        setAlpha(SHOWN_ALPHA);
        postDelayed(idle, IDLE_AFTER_MS);
    }

    /** 编辑按键位置期间收起，结束后回来并重新计时。 */
    void setShown(boolean shown) {
        setVisibility(shown ? VISIBLE : GONE);
        if (shown) wake();
        else removeCallbacks(idle);
    }

    /** 系统栏 / 刘海 / 挖孔的安全区（右、上），再往里让 4 dp（大屏 20 dp，同 iOS）。 */
    void setInsets(int right, int top) {
        android.util.DisplayMetrics m = getResources().getDisplayMetrics();
        int inset = Math.round((Math.min(m.widthPixels, m.heightPixels) / dp >= 500 ? 20 : 4) * dp);
        FrameLayout.LayoutParams lp = (FrameLayout.LayoutParams) getLayoutParams();
        lp.rightMargin = right + inset;
        lp.topMargin = top + inset;
        setLayoutParams(lp);
    }

    private int size() { return Math.round(SIZE_DP * dp); }

    private View button(Context context, int kind, int label, Runnable open) {
        View b = new Glyph(context, kind);
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(BACKGROUND);
        bg.setCornerRadius(CORNER_DP * dp);
        b.setBackground(bg);
        b.setContentDescription(context.getString(label));
        b.setClickable(true);
        b.setOnClickListener(v -> { wake(); open.run(); });
        b.setLayoutParams(new LayoutParams(size(), size()));
        return b;
    }

    /** 白色线条图标（系统图标 gearshape.fill / exclamationmark.bubble.fill 的同义画法，同 LibraryShelf 三个圆钮的画法）。 */
    private final class Glyph extends View {
        static final int GEAR = 0, REPORT = 1;
        private final int kind;
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);

        Glyph(Context c, int kind) {
            super(c);
            this.kind = kind;
            p.setColor(0xFFFFFFFF); p.setStrokeWidth(1.8f * dp); p.setStrokeCap(Paint.Cap.ROUND); p.setStrokeJoin(Paint.Join.ROUND);
        }

        @Override protected void onDraw(Canvas k) {
            float w = getWidth(), h = getHeight(), cx = w / 2, cy = h / 2, s = w * 0.56f;   // 图标占钮的 56%（20 / 36）
            p.setStyle(Paint.Style.STROKE);
            if (kind == GEAR) {
                float r = s * 0.3f;
                k.drawCircle(cx, cy, r, p); k.drawCircle(cx, cy, s * 0.11f, p);
                p.setStrokeWidth(3.2f * dp);
                for (int i = 0; i < 8; i++) {
                    double a = Math.PI / 4 * i;
                    k.drawLine(cx + (float) Math.cos(a) * r, cy + (float) Math.sin(a) * r,
                        cx + (float) Math.cos(a) * s * 0.44f, cy + (float) Math.sin(a) * s * 0.44f, p);
                }
                p.setStrokeWidth(1.8f * dp);
                return;
            }
            // 气泡：圆角框 + 左下角小尾巴，中间一个感叹号
            float l = cx - s * 0.45f, t = cy - s * 0.4f, r = cx + s * 0.45f, b = cy + s * 0.22f;
            k.drawRoundRect(l, t, r, b, s * 0.16f, s * 0.16f, p);
            k.drawLine(l + s * 0.2f, b, l + s * 0.12f, cy + s * 0.42f, p);
            k.drawLine(l + s * 0.12f, cy + s * 0.42f, l + s * 0.42f, b, p);
            k.drawLine(cx, t + s * 0.13f, cx, b - s * 0.24f, p);
            p.setStyle(Paint.Style.FILL);
            k.drawCircle(cx, b - s * 0.12f, 1.2f * dp, p);
        }
    }
}
