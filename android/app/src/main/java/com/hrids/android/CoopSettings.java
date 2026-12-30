// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;

/**
 * 游戏库「合作联机…」的安卓这一层：按款开关 / 对端地址 / 房间码 / 昵称，存偏好 coop 的「<程序号>.<键>」（旧 App 级键只作迁移读取）。
 * <ul>
 * <li>起局时库页把这款的值与开关放进启动 intent（同 CommunityPatchSettings：游戏在 :game 进程，偏好不跨进程刷新），
 *     :game 进程起宿主前设 S2A_COOP_PEER / S2A_COOP_CODE / S2A_COOP_NAME（runtime/src/s2a_coop_net.c 读）。
 *     开关关着或对端为空就一个都不设，宿主只报一次「未配置」。</li>
 * <li>下次起局生效；调试环境通道在这之后设，照样能盖。</li>
 * </ul>
 */
final class CoopSettings {
    private static final String PREFS = "coop";
    private static final String KEY_ENABLED = "enabled", KEY_PEER = "peer", KEY_CODE = "code", KEY_NAME = "name";
    private static final String KEY_HUD = "hud";
    private static final String EXTRA_HUD = "com.hrids.android.COOP_HUD";
    static final String EXTRA_ENABLED = "com.hrids.android.COOP_ENABLED";
    static final String EXTRA_PEER = "com.hrids.android.COOP_PEER";
    static final String EXTRA_CODE = "com.hrids.android.COOP_CODE";
    static final String EXTRA_NAME = "com.hrids.android.COOP_NAME";
    private static boolean applied;

    private CoopSettings() {}

    private static SharedPreferences preferences(Context context) {
        return context.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    private static String key(String titleId, String name) { return titleId.toUpperCase(java.util.Locale.ROOT) + "." + name; }

    static boolean enabled(Context context, String titleId) {
        if (titleId == null || titleId.isEmpty()) return false;
        SharedPreferences p = preferences(context);
        String k = key(titleId, KEY_ENABLED);
        return p.contains(k) ? p.getBoolean(k, false) : p.getBoolean(KEY_ENABLED, false);
    }
    static String value(Context context, String titleId, String key) {
        if (titleId == null || titleId.isEmpty()) return "";
        SharedPreferences p = preferences(context);
        String k = key(titleId, key);
        String v = p.contains(k) ? p.getString(k, "") : p.getString(key, "");
        return v == null ? "" : v.trim();
    }

    private static boolean showArrows(Context context, String titleId) {
        return preferences(context).getBoolean(key(titleId, KEY_HUD), false);
    }

    static boolean hudEnabled(Intent intent) {
        return intent != null && intent.getBooleanExtra(EXTRA_ENABLED, false)
            && intent.getBooleanExtra(EXTRA_HUD, false);
    }

    private static void save(Context context, String titleId, boolean enabled, boolean hud,
            String peer, String code, String name) {
        String id = titleId.toUpperCase(java.util.Locale.ROOT);
        preferences(context).edit()
            .putBoolean(key(id, KEY_ENABLED), enabled)
            .putBoolean(key(id, KEY_HUD), hud)
            .putString(key(id, KEY_PEER), peer.trim()).putString(key(id, KEY_CODE), code.trim()).putString(key(id, KEY_NAME), name.trim()).apply();
        Log.i("S2Arm", "Co-op for " + id + ": " + (enabled ? "on" : "off"));
    }

    static void copyToLaunch(Context context, Intent intent, String titleId) {
        if (titleId == null || titleId.isEmpty() || !enabled(context, titleId)) return;
        String peer = value(context, titleId, KEY_PEER);
        if (peer.isEmpty()) return;
        intent.putExtra(EXTRA_ENABLED, true);
        intent.putExtra(EXTRA_HUD, showArrows(context, titleId));
        intent.putExtra(EXTRA_PEER, peer);
        String code = value(context, titleId, KEY_CODE), name = value(context, titleId, KEY_NAME);
        if (!code.isEmpty()) intent.putExtra(EXTRA_CODE, code);
        if (!name.isEmpty()) intent.putExtra(EXTRA_NAME, name);
    }

    /** :game 进程起宿主前调一次（同 CommunityPatchSettings.apply）：intent 带着且开着才设 S2A_COOP_*，没带不动。 */
    static synchronized void apply(Intent intent) {
        if (applied) return;
        applied = true;
        if (intent == null || !intent.getBooleanExtra(EXTRA_ENABLED, false)) return;
        String peer = intent.getStringExtra(EXTRA_PEER);
        if (peer == null || peer.isEmpty()) return;
        String code = intent.getStringExtra(EXTRA_CODE), name = intent.getStringExtra(EXTRA_NAME);
        try {
            Os.setenv("S2A_COOP_PEER", peer, true);
            if (code != null && !code.isEmpty()) Os.setenv("S2A_COOP_CODE", code, true);
            if (name != null && !name.isEmpty()) Os.setenv("S2A_COOP_NAME", name, true);
        } catch (ErrnoException error) {
            throw new IllegalStateException("Cannot set S2A_COOP_*", error);
        }
        Log.i("S2Arm", "Co-op: 对端已配置（地址不打印）");
    }

    /** 游戏库那一行：开关 + 对端 / 房间码 / 昵称，确定才存（下次起局生效）；按款存。 */
    static void show(Activity activity, String titleId) {
        if (titleId == null || titleId.isEmpty()) return;
        Context context = activity;
        float density = activity.getResources().getDisplayMetrics().density;
        int pad = Math.round(16 * density);
        LinearLayout content = new LinearLayout(activity);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(pad, pad / 2, pad, 0);

        Switch toggle = new Switch(activity);
        toggle.setText(R.string.coop_enabled);
        toggle.setChecked(enabled(context, titleId));
        content.addView(toggle);
        content.addView(note(activity, R.string.coop_enabled_note));

        Switch arrows = new Switch(activity);
        arrows.setText(R.string.coop_arrows);
        arrows.setChecked(showArrows(context, titleId));
        content.addView(arrows);

        EditText peer = field(activity, R.string.coop_peer, R.string.coop_peer_hint, value(context, titleId, KEY_PEER));
        EditText code = field(activity, R.string.coop_code, R.string.coop_code_hint, value(context, titleId, KEY_CODE));
        EditText name = field(activity, R.string.coop_name, R.string.coop_name_hint, value(context, titleId, KEY_NAME));
        content.addView(peer);
        content.addView(code);
        content.addView(name);

        ScrollView scroll = new ScrollView(activity);
        scroll.addView(content);
        new AlertDialog.Builder(activity).setTitle(R.string.coop_title).setView(scroll)
            .setPositiveButton(android.R.string.ok, (dialog, which) -> save(context, titleId, toggle.isChecked(), arrows.isChecked(),
                peer.getText().toString(), code.getText().toString(), name.getText().toString()))
            .setNegativeButton(android.R.string.cancel, null).show();
    }

    private static EditText field(Context context, int label, int hint, String value) {
        EditText field = new EditText(context);
        field.setHint(hint);
        field.setText(value);
        field.setContentDescription(context.getString(label));
        field.setSingleLine(true);
        field.setInputType(android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_VARIATION_URI);
        return field;
    }

    private static TextView note(Context context, int text) {
        TextView note = new TextView(context);
        note.setText(text);
        note.setTextSize(android.util.TypedValue.COMPLEX_UNIT_SP, 12);
        note.setAlpha(0.7f);
        return note;
    }
}
