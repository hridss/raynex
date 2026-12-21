// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import android.app.Activity;
import android.app.Dialog;
import android.graphics.Color;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.os.Looper;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.util.List;
import java.util.function.Supplier;

/**
 * 游戏内菜单（Android）：底部面板 + 分组卡片（同设计图；iOS 齿轮菜单同一套分组）。
 * 只负责呈现；每行动作由 {@link MainActivity} 传入，行为不变。
 * 分组：联机 / 按键 / 操控 / 画面 / 优化 / 危险区；空组不显示。
 */
final class IngameMenuSheet {
    static final class Row {
        final String label;
        final String note;
        final String value;
        final Runnable action;
        final java.util.function.Consumer<Boolean> onToggle;
        final boolean on;
        final boolean danger;
        final boolean todo;

        Row(String label, Runnable action) { this(label, null, null, action, null, false, false, false); }

        Row(String label, Runnable action, boolean danger) { this(label, null, null, action, null, false, danger, false); }

        private Row(String label, String note, String value, Runnable action,
                    java.util.function.Consumer<Boolean> onToggle, boolean on, boolean danger, boolean todo) {
            this.label = label;
            this.note = note;
            this.value = value;
            this.action = action;
            this.onToggle = onToggle;
            this.on = on;
            this.danger = danger;
            this.todo = todo;
        }

        static Row action(String label, Runnable action) {
            return new Row(label, null, null, action, null, false, false, false);
        }

        static Row action(String label, String note, Runnable action) {
            return new Row(label, note, null, action, null, false, false, false);
        }

        static Row value(String label, String note, String value, Runnable action) {
            return new Row(label, note, value, action, null, false, false, false);
        }

        static Row toggle(String label, String note, boolean on, java.util.function.Consumer<Boolean> change) {
            return new Row(label, note, null, null, change, on, false, false);
        }

        /** 设计稿里有、这版没接的开关：显示成不可拨的开关。 */
        static Row todo(String label, String note, boolean on) {
            return new Row(label, note, null, null, checked -> { }, on, false, true);
        }

        /** 临时动作行：点了先说明当前在哪做。 */
        static Row todoAction(String label, String note, Runnable action) {
            return new Row(label, note, null, action, null, false, false, true);
        }

        /** 临时值行：只显示设计稿里的值，不可点、不写设置。 */
        static Row todoValue(String label, String note, String value) {
            return new Row(label, note, value, null, null, false, false, true);
        }

        static Row danger(String label, String note, Runnable action) {
            return new Row(label, note, null, action, null, false, true, false);
        }
    }

    static final class Section {
        final String title;
        final String note;
        final boolean danger;
        final List<Row> rows;

        Section(String title, List<Row> rows) { this(title, null, false, rows); }

        Section(String title, String note, List<Row> rows) { this(title, note, false, rows); }

        Section(String title, String note, boolean danger, List<Row> rows) {
            this.title = title;
            this.note = note;
            this.danger = danger;
            this.rows = rows;
        }
    }

    private static final int SURFACE = Color.parseColor("#1A1A1C");
    private static final int CARD = Color.parseColor("#202024");
    private static final int DANGER_CARD = Color.parseColor("#2A1A1C");
    private static final int CREAM = Color.parseColor("#FFF0D6");
    private static final int CREAM_SECTION = Color.parseColor("#B3FFF0D6");
    private static final int MUTED = Color.parseColor("#9A9AA2");
    private static final int DANGER = Color.parseColor("#FF8A7A");
    private static final int HAIRLINE = Color.parseColor("#14FFFFFF");
    private static final int CHEVRON = Color.parseColor("#55FFFFFF");
    private static final int DANGER_STROKE = Color.parseColor("#59FF8A7A");
    private static final int TODO = Color.parseColor("#FFC73D");
    private static final int TRACK = Color.parseColor("#40FFF0D6");

    private final Activity activity;
    private final Supplier<String> warm;
    private final List<Section> sections;
    private final Dialog dialog;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private LinearLayout warmCard;
    private TextView warmText;

    private final Runnable tick = new Runnable() {
        @Override public void run() {
            if (!dialog.isShowing()) return;
            updateWarm();
            handler.postDelayed(this, 1000);
        }
    };

    private IngameMenuSheet(Activity activity, Supplier<String> warm, List<Section> sections) {
        this.activity = activity;
        this.warm = warm;
        this.sections = sections;
        this.dialog = new Dialog(activity, android.R.style.Theme_Translucent_NoTitleBar);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        dialog.setCanceledOnTouchOutside(true);
        dialog.setOnDismissListener(d -> handler.removeCallbacks(tick));
        dialog.setContentView(build());
    }

    static void show(Activity activity, Supplier<String> warm, List<Section> sections) {
        new IngameMenuSheet(activity, warm, sections).present();
    }

    private void present() {
        android.util.DisplayMetrics metrics = activity.getResources().getDisplayMetrics();
        int width = Math.min(metrics.widthPixels, dp(480));   // 横屏不要铺满；竖屏/手机宽度不变
        int height = (int) (metrics.heightPixels * 0.78f);
        Window window = dialog.getWindow();
        if (window != null) layout(window, width, height);
        dialog.show();
        window = dialog.getWindow();
        if (window != null) layout(window, width, height);
        updateWarm();
        handler.postDelayed(tick, 1000);
    }

    private void layout(Window window, int width, int height) {
        window.setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
        window.setGravity(Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
        window.addFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND);
        window.setDimAmount(0.55f);
        window.setLayout(width, height);
    }

    private View build() {
        LinearLayout root = new LinearLayout(activity);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackground(rounded(SURFACE, 24, true));
        root.setLayoutParams(new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        View grabber = new View(activity);
        LinearLayout.LayoutParams grab = new LinearLayout.LayoutParams(dp(36), dp(4));
        grab.gravity = Gravity.CENTER_HORIZONTAL;
        grab.topMargin = dp(8);
        grabber.setLayoutParams(grab);
        grabber.setBackground(rounded(Color.parseColor("#33FFFFFF"), 2, false));
        root.addView(grabber);

        root.addView(header());

        ScrollView scroll = new ScrollView(activity);
        scroll.setFillViewport(true);
        LinearLayout content = new LinearLayout(activity);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(dp(16), dp(4), dp(16), dp(24));
        scroll.addView(content, new ScrollView.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        content.addView(menuNote());
        content.addView(warmBanner());

        for (Section section : sections) {
            if (section.rows.isEmpty()) continue;
            TextView title = text(section.title, 10.5f, CREAM_SECTION);
            title.setLetterSpacing(0.12f);
            title.setTypeface(title.getTypeface(), android.graphics.Typeface.BOLD);
            LinearLayout.LayoutParams tp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            tp.leftMargin = dp(4);
            tp.topMargin = dp(18);
            tp.bottomMargin = dp(8);
            content.addView(title, tp);

            LinearLayout card = new LinearLayout(activity);
            card.setOrientation(LinearLayout.VERTICAL);
            card.setBackground(section.danger ? dangerCard() : rounded(CARD, 14, false));
            for (int i = 0; i < section.rows.size(); i++) {
                if (i > 0) card.addView(divider());
                card.addView(row(section.rows.get(i)));
            }
            content.addView(card);

            if (section.note != null && !section.note.isEmpty()) {
                TextView note = text(section.note, 11f, MUTED);
                LinearLayout.LayoutParams np = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
                np.leftMargin = dp(4);
                np.topMargin = dp(8);
                content.addView(note, np);
            }
        }

        root.addView(scroll, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
        return root;
    }

    private View header() {
        LinearLayout header = new LinearLayout(activity);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        header.setPadding(dp(18), dp(6), dp(18), dp(8));

        LinearLayout titles = new LinearLayout(activity);
        titles.setOrientation(LinearLayout.VERTICAL);
        TextView eyebrow = text(activity.getString(R.string.ingame_menu_eyebrow), 9.5f, CREAM_SECTION);
        eyebrow.setLetterSpacing(0.18f);
        eyebrow.setTypeface(eyebrow.getTypeface(), android.graphics.Typeface.BOLD);
        titles.addView(eyebrow);
        TextView title = text(activity.getString(R.string.ingame_menu_title), 20f, Color.WHITE);
        title.setTypeface(title.getTypeface(), android.graphics.Typeface.BOLD);
        titles.addView(title);
        header.addView(titles, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));

        TextView close = text(activity.getString(R.string.ingame_menu_continue), 12f, CREAM);
        close.setTypeface(close.getTypeface(), android.graphics.Typeface.BOLD);
        close.setPadding(dp(12), dp(8), dp(12), dp(8));
        close.setBackground(rounded(Color.parseColor("#1AFFF0D6"), 999, false));
        close.setOnClickListener(v -> dialog.dismiss());
        header.addView(close);
        return header;
    }

    /** 设计图的局内说明：这页只做本局调整，持久项指向游戏设置。 */
    private View menuNote() {
        TextView note = text(activity.getString(R.string.ingame_menu_note), 11.5f, MUTED);
        note.setLineSpacing(0, 1.25f);
        note.setPadding(0, 0, 0, dp(2));
        return note;
    }

    private View warmBanner() {
        warmCard = new LinearLayout(activity);
        warmCard.setOrientation(LinearLayout.VERTICAL);
        warmCard.setPadding(dp(12), dp(10), dp(12), dp(10));
        warmCard.setBackground(rounded(Color.parseColor("#1AFFF0D6"), 12, false));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(8);
        lp.bottomMargin = dp(2);
        warmCard.setLayoutParams(lp);
        warmText = text("", 12f, CREAM);
        warmCard.addView(warmText);
        warmCard.setVisibility(View.GONE);
        return warmCard;
    }

    private void updateWarm() {
        if (warmCard == null || warmText == null) return;
        String line = warm == null ? null : warm.get();
        if (line == null || line.isEmpty()) {
            warmCard.setVisibility(View.GONE);
        } else {
            warmText.setText(line);
            warmCard.setVisibility(View.VISIBLE);
        }
    }

    private View row(Row row) {
        LinearLayout line = new LinearLayout(activity);
        line.setOrientation(LinearLayout.HORIZONTAL);
        line.setGravity(Gravity.CENTER_VERTICAL);
        line.setPadding(dp(14), dp(13), dp(14), dp(13));
        line.setClickable(true);

        LinearLayout labels = new LinearLayout(activity);
        labels.setOrientation(LinearLayout.VERTICAL);
        LinearLayout titleLine = new LinearLayout(activity);
        titleLine.setOrientation(LinearLayout.HORIZONTAL);
        titleLine.setGravity(Gravity.CENTER_VERTICAL);
        TextView label = text(row.label, 14.5f, row.danger ? DANGER : Color.WHITE);
        titleLine.addView(label);
        if (row.todo) {
            TextView tag = text(activity.getString(R.string.ingame_menu_todo_tag), 9f, TODO);
            tag.setTypeface(tag.getTypeface(), android.graphics.Typeface.BOLD);
            tag.setPadding(dp(5), dp(1), dp(5), dp(1));
            tag.setBackground(rounded(Color.parseColor("#1AFFC73D"), 999, false));
            LinearLayout.LayoutParams tagParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            tagParams.leftMargin = dp(7);
            titleLine.addView(tag, tagParams);
        }
        labels.addView(titleLine);
        if (row.note != null && !row.note.isEmpty()) {
            TextView note = text(row.note, 11.5f, MUTED);
            note.setPadding(0, dp(3), 0, 0);
            note.setLineSpacing(0, 1.2f);
            labels.addView(note);
        }
        line.addView(labels, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));

        if (row.onToggle != null) {
            android.widget.Switch toggle = new android.widget.Switch(activity);
            toggle.setShowText(false);
            toggle.setChecked(row.on);
            toggle.setThumbTintList(android.content.res.ColorStateList.valueOf(CREAM));
            toggle.setTrackTintList(android.content.res.ColorStateList.valueOf(TRACK));
            toggle.setOnCheckedChangeListener((button, checked) -> row.onToggle.accept(checked));
            line.addView(toggle);
            if (row.todo) {
                toggle.setEnabled(false);
                toggle.setAlpha(0.45f);
                line.setClickable(false);
            } else {
                line.setOnClickListener(v -> toggle.toggle());
            }
            return line;
        }

        if (row.value != null) {
            TextView value = text(row.value, 12.5f, MUTED);
            value.setPadding(0, 0, dp(4), 0);
            line.addView(value);
        }
        if (row.action != null) {
            line.addView(text("›", 20f, CHEVRON));
            line.setOnClickListener(v -> {
                dialog.dismiss();
                row.action.run();
            });
        } else {
            line.setClickable(false);
        }
        return line;
    }

    private View divider() {
        View divider = new View(activity);
        divider.setLayoutParams(new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, dp(1)));
        divider.setBackgroundColor(HAIRLINE);
        return divider;
    }

    private TextView text(String value, float sizeSp, int color) {
        TextView text = new TextView(activity);
        text.setText(value);
        text.setTextSize(TypedValue.COMPLEX_UNIT_SP, sizeSp);
        text.setTextColor(color);
        return text;
    }

    private GradientDrawable rounded(int color, int radiusDp, boolean topOnly) {
        GradientDrawable drawable = new GradientDrawable();
        drawable.setColor(color);
        float radius = dp(radiusDp);
        if (topOnly) drawable.setCornerRadii(new float[] { radius, radius, radius, radius, 0, 0, 0, 0 });
        else drawable.setCornerRadius(radius);
        return drawable;
    }

    private GradientDrawable dangerCard() {
        GradientDrawable drawable = rounded(DANGER_CARD, 14, false);
        drawable.setStroke(dp(1), DANGER_STROKE);
        return drawable;
    }

    private int dp(int value) {
        return Math.round(value * activity.getResources().getDisplayMetrics().density);
    }
}
