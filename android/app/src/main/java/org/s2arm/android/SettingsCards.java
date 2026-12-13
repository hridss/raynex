// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package org.s2arm.android;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.CompoundButton;
import android.widget.LinearLayout;
import android.widget.Switch;
import android.widget.TextView;

import java.util.List;
import java.util.function.Consumer;

/**
 * 设置页的分组卡片（同设计图 / 游戏内菜单同一套样式）：分组标题 + 卡片行。
 * App 设置先用；游戏设置、游戏内菜单后续复用同一套行模型。
 */
final class SettingsCards {
    static final class Row {
        static final int ACTION = 0, TOGGLE = 1, CHOICE = 2, VALUE = 3;
        final String label;
        String note;
        final int kind;
        final Runnable action;
        final Consumer<Boolean> onToggle;
        final Consumer<Integer> onChoice;
        final String[] options;
        String value;
        boolean on;
        int selected;
        CompoundButton toggle;
        TextView valueView;
        TextView noteView;
        View view;
        boolean syncing;   // 代码摆开关状态时不再回调
        boolean danger;    // 危险行：标签和箭头用红字
        boolean todo;      // 设计稿里有、这版还没接入的行：挂「临时」标签，不响应点击

        private Row(String label, String note, int kind, Runnable action, Consumer<Boolean> onToggle,
                    Consumer<Integer> onChoice, String[] options, String value, boolean on, int selected) {
            this.label = label;
            this.note = note;
            this.kind = kind;
            this.action = action;
            this.onToggle = onToggle;
            this.onChoice = onChoice;
            this.options = options;
            this.value = value;
            this.on = on;
            this.selected = selected;
        }

        static Row action(String label, Runnable action) { return action(label, null, action); }

        static Row action(String label, String note, Runnable action) {
            return new Row(label, note, ACTION, action, null, null, null, null, false, 0);
        }

        /** 动作行右侧再带一个当前值（如「游戏音量 … 75%」）；值可之后 setValue 更新。 */
        static Row action(String label, String note, String value, Runnable action) {
            return new Row(label, note, ACTION, action, null, null, null, value, false, 0);
        }

        static Row toggle(String label, String note, boolean on, Consumer<Boolean> change) {
            return new Row(label, note, TOGGLE, null, change, null, null, null, on, 0);
        }

        static Row choice(String label, String note, String[] options, int selected, Consumer<Integer> change) {
            return new Row(label, note, CHOICE, null, null, change, options, null, false, selected);
        }

        static Row value(String label, String note, String value) {
            return new Row(label, note, VALUE, null, null, null, null, value, false, 0);
        }

        /** 危险动作（删除游戏之类）：标签用红字，确认框仍由动作自己弹。 */
        static Row danger(String label, String note, Runnable action) {
            Row row = action(label, note, action);
            row.danger = true;
            return row;
        }

        /** 设计稿里有、这版还没接入的行：静态显示值，挂「临时」标签。 */
        static Row todoValue(String label, String note, String value) {
            Row row = value(label, note, value);
            row.todo = true;
            return row;
        }

        /** 还没接入的开关：显示关，开关不可点。 */
        static Row todoToggle(String label, String note, boolean on) {
            Row row = toggle(label, note, on, checked -> { });
            row.todo = true;
            return row;
        }

        /** 还没接入的动作：点了先说明当前在哪做（不给假开关）。 */
        static Row todoAction(String label, String note, Runnable action) {
            Row row = action(label, note, action);
            row.todo = true;
            return row;
        }

        void setVisible(boolean visible) {
            if (view != null) view.setVisibility(visible ? View.VISIBLE : View.GONE);
        }

        void setEnabled(boolean enabled) {
            if (view != null) {
                view.setEnabled(enabled);
                view.setAlpha(enabled ? 1f : 0.45f);
            }
            if (toggle != null) toggle.setEnabled(enabled);
        }

        /** 更新行说明（null / 空串就收起）；行说明的 TextView 始终建着，晚到的状态也能显示。 */
        void setNote(String text) {
            note = text;
            if (noteView == null) return;
            noteView.setText(text == null ? "" : text);
            noteView.setVisibility(text == null || text.isEmpty() ? View.GONE : View.VISIBLE);
        }

        void setValue(String text) {
            value = text;
            if (valueView != null) valueView.setText(text == null ? "" : text);
        }

        /** 代码摆开关：不触发 onToggle（读到的状态不算玩家点）。 */
        void setChecked(boolean checked) {
            on = checked;
            if (toggle == null) return;
            syncing = true;
            toggle.setChecked(checked);
            syncing = false;
        }
    }

    static final class Section {
        final String title;
        final String note;
        final List<Row> rows;
        final View custom;   // 行后面接的自定义内容（mod 列表之类）
        boolean danger;      // 危险区：分组标题用红字

        Section(String title, List<Row> rows) { this(title, null, rows, null); }

        Section(String title, String note, List<Row> rows) { this(title, note, rows, null); }

        Section(String title, String note, List<Row> rows, View custom) {
            this.title = title;
            this.note = note;
            this.rows = rows;
            this.custom = custom;
        }

        static Section danger(String title, List<Row> rows) {
            Section section = new Section(title, rows);
            section.danger = true;
            return section;
        }
    }

    private static final int CARD = Color.parseColor("#202024");
    private static final int CREAM = Color.parseColor("#FFF0D6");
    private static final int CREAM_SECTION = Color.parseColor("#B3FFF0D6");
    private static final int MUTED = Color.parseColor("#9A9AA2");
    private static final int CHEVRON = Color.parseColor("#55FFFFFF");
    private static final int HAIRLINE = Color.parseColor("#14FFFFFF");
    private static final int TRACK = Color.parseColor("#40FFF0D6");
    private static final int DANGER = Color.parseColor("#FF8A7A");
    private static final int TODO = Color.parseColor("#FFC73D");

    private SettingsCards() { }

    static LinearLayout build(Activity activity, List<Section> sections) {
        LinearLayout root = new LinearLayout(activity);
        root.setOrientation(LinearLayout.VERTICAL);
        for (Section section : sections) {
            TextView title = text(activity, section.title, 10.5f, section.danger ? DANGER : CREAM_SECTION);
            title.setLetterSpacing(0.12f);
            title.setTypeface(title.getTypeface(), Typeface.BOLD);
            LinearLayout.LayoutParams tp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            tp.leftMargin = dp(activity, 4);
            tp.topMargin = dp(activity, 18);
            tp.bottomMargin = dp(activity, 8);
            root.addView(title, tp);
            root.addView(card(activity, section.rows, section.custom));

            if (section.note != null && !section.note.isEmpty()) {
                TextView note = text(activity, section.note, 11f, MUTED);
                LinearLayout.LayoutParams np = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
                np.leftMargin = dp(activity, 4);
                np.topMargin = dp(activity, 8);
                root.addView(note, np);
            }
        }
        return root;
    }

    /** 只有一张卡片、没有分组标题时的行组（mod 弹窗用）。 */
    static LinearLayout buildRows(Activity activity, List<Row> rows) {
        return card(activity, rows, null);
    }

    private static LinearLayout card(Activity activity, List<Row> rows, View custom) {
        LinearLayout card = new LinearLayout(activity);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setBackground(rounded(activity, CARD, 14));
        for (int i = 0; i < rows.size(); i++) {
            if (i > 0) card.addView(divider(activity));
            card.addView(row(activity, rows.get(i)));
        }
        if (custom != null) {
            card.addView(divider(activity));
            card.addView(custom);
        }
        return card;
    }

    private static View row(Activity activity, Row row) {
        LinearLayout line = new LinearLayout(activity);
        line.setOrientation(LinearLayout.HORIZONTAL);
        line.setGravity(Gravity.CENTER_VERTICAL);
        line.setPadding(dp(activity, 14), dp(activity, 13), dp(activity, 14), dp(activity, 13));
        line.setClickable(row.kind != Row.VALUE);

        LinearLayout labels = new LinearLayout(activity);
        labels.setOrientation(LinearLayout.VERTICAL);
        LinearLayout titleLine = new LinearLayout(activity);
        titleLine.setOrientation(LinearLayout.HORIZONTAL);
        titleLine.setGravity(Gravity.CENTER_VERTICAL);
        TextView label = text(activity, row.label, 14.5f, row.danger ? DANGER : Color.WHITE);
        titleLine.addView(label);
        if (row.todo) {
            TextView tag = text(activity, activity.getString(R.string.settings_todo_tag), 9f, TODO);
            tag.setTypeface(tag.getTypeface(), Typeface.BOLD);
            tag.setPadding(dp(activity, 5), dp(activity, 1), dp(activity, 5), dp(activity, 1));
            tag.setBackground(rounded(activity, 0x1AFFC73D, 999));
            LinearLayout.LayoutParams tagParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            tagParams.leftMargin = dp(activity, 7);
            titleLine.addView(tag, tagParams);
        }
        labels.addView(titleLine);
        TextView note = text(activity, row.note == null ? "" : row.note, 11.5f, MUTED);
        note.setPadding(0, dp(activity, 3), 0, 0);
        note.setVisibility(row.note == null || row.note.isEmpty() ? View.GONE : View.VISIBLE);
        row.noteView = note;
        labels.addView(note);
        line.addView(labels, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));

        switch (row.kind) {
            case Row.TOGGLE: {
                Switch toggle = new Switch(activity);
                toggle.setShowText(false);
                toggle.setChecked(row.on);
                toggle.setThumbTintList(ColorStateList.valueOf(CREAM));
                toggle.setTrackTintList(ColorStateList.valueOf(TRACK));
                toggle.setOnCheckedChangeListener((button, checked) -> {
                    if (row.syncing) return;
                    row.on = checked;
                    if (row.onToggle != null) row.onToggle.accept(checked);
                });
                row.toggle = toggle;
                line.addView(toggle);
                if (row.todo) {
                    toggle.setEnabled(false);
                    toggle.setAlpha(0.45f);
                    line.setClickable(false);
                } else {
                    line.setOnClickListener(v -> toggle.toggle());
                }
                break;
            }
            case Row.CHOICE: {
                // 320dp 抽屉里放不下三颗长标签分段（面键布局那组会挤出卡片）：两选项才用分段，其余走选择框
                if (row.options.length <= 2) {
                    LinearLayout segments = new LinearLayout(activity);
                    segments.setOrientation(LinearLayout.HORIZONTAL);
                    segments.setPadding(dp(activity, 3), dp(activity, 3), dp(activity, 3), dp(activity, 3));
                    segments.setBackground(rounded(activity, Color.parseColor("#14FFFFFF"), 9));
                    TextView[] chips = new TextView[row.options.length];
                    for (int i = 0; i < row.options.length; i++) {
                        final int index = i;
                        TextView chip = text(activity, row.options[i], 11.5f, Color.WHITE);
                        chip.setGravity(Gravity.CENTER);
                        chip.setPadding(dp(activity, 10), dp(activity, 6), dp(activity, 10), dp(activity, 6));
                        chips[i] = chip;
                        chip.setOnClickListener(v -> select(row, chips, index));
                        LinearLayout.LayoutParams cp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
                        if (i > 0) cp.leftMargin = dp(activity, 2);
                        segments.addView(chip, cp);
                    }
                    select(row, chips, row.selected);
                    line.addView(segments);
                    line.setOnClickListener(null);
                } else {
                    TextView value = text(activity, row.options[row.selected], 12.5f, MUTED);
                    value.setPadding(0, 0, dp(activity, 4), 0);
                    row.valueView = value;
                    line.addView(value);
                    line.addView(text(activity, "›", 20f, CHEVRON));
                    line.setOnClickListener(v -> choose(activity, row));
                }
                break;
            }
            case Row.VALUE: {
                if (row.value != null && !row.value.isEmpty()) line.addView(text(activity, row.value, 12.5f, MUTED));
                line.setOnClickListener(null);
                break;
            }
            default: {
                if (row.value != null) {
                    row.valueView = text(activity, row.value, 12.5f, MUTED);
                    row.valueView.setPadding(0, 0, dp(activity, 4), 0);
                    line.addView(row.valueView);
                }
                line.addView(text(activity, "›", 20f, CHEVRON));
                line.setOnClickListener(v -> { if (row.action != null) row.action.run(); });
                break;
            }
        }
        row.view = line;
        return line;
    }

    private static void select(Row row, TextView[] chips, int index) {
        row.selected = index;
        for (int i = 0; i < chips.length; i++) {
            boolean chosen = i == index;
            chips[i].setTextColor(chosen ? Color.BLACK : Color.WHITE);
            chips[i].setTypeface(chips[i].getTypeface(), chosen ? Typeface.BOLD : Typeface.NORMAL);
            chips[i].setBackground(rounded(chips[i].getContext(), chosen ? CREAM : Color.TRANSPARENT, 7));
        }
        if (row.onChoice != null) row.onChoice.accept(index);
    }

    private static void choose(Activity activity, Row row) {
        new AlertDialog.Builder(activity)
            .setTitle(row.label)
            .setSingleChoiceItems(row.options, row.selected, (dialog, which) -> {
                dialog.dismiss();
                row.selected = which;
                if (row.valueView != null) row.valueView.setText(row.options[which]);
                if (row.onChoice != null) row.onChoice.accept(which);
            })
            .setNegativeButton(android.R.string.cancel, null)
            .show();
    }

    private static TextView text(Activity activity, String value, float sizeSp, int color) {
        TextView text = new TextView(activity);
        text.setText(value);
        text.setTextSize(TypedValue.COMPLEX_UNIT_SP, sizeSp);
        text.setTextColor(color);
        return text;
    }

    private static View divider(Activity activity) {
        View divider = new View(activity);
        divider.setLayoutParams(new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, dp(activity, 1)));
        divider.setBackgroundColor(HAIRLINE);
        return divider;
    }

    private static GradientDrawable rounded(android.content.Context context, int color, int radiusDp) {
        GradientDrawable drawable = new GradientDrawable();
        drawable.setColor(color);
        drawable.setCornerRadius(radiusDp * context.getResources().getDisplayMetrics().density);
        return drawable;
    }

    private static int dp(Activity activity, int value) {
        return Math.round(value * activity.getResources().getDisplayMetrics().density);
    }
}
