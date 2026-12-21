// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.Intent;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;

import java.io.IOException;

/**
 * 游戏音量的安卓这一层（取值与存取在 GameVolume）：起局设环境变量、游戏库滑条、局内五档。
 * <ul>
 * <li>:game 进程起宿主前调 {@link #apply} 一次：这款的值不是 100 就设 S2A_AUDIO_VOLUME（共用 runtime/src/game_volume.c 读它）。</li>
 * <li>游戏库：0–100 滑条（同 iOS 游戏设置），存了下次起局生效。</li>
 * <li>局内四指菜单：一行五档（同 iOS 齿轮菜单「声音」），存下来并当场生效（JNI 调 S2A_AudioSetVolume）。</li>
 * </ul>
 */
final class GameVolumeSettings {
    private static boolean applied;

    private GameVolumeSettings() {}

    static int saved(Context context, String titleId) {
        return GameVolume.read(context.getFilesDir(), titleId);
    }

    /** :game 进程起宿主前调一次（同 GameLanguageSettings.apply：一个进程只设一次）。 */
    static synchronized void apply(Context context, Intent intent) {
        if (applied) return;
        applied = true;
        String titleId = intent != null ? intent.getStringExtra(GameActivity.TITLE_EXTRA) : null;
        String value = GameVolume.launch(saved(context, titleId));
        if (value == null) return;
        try {
            Os.setenv(GameVolume.ENV, value, true);
        } catch (ErrnoException error) {
            throw new IllegalStateException("Cannot set " + GameVolume.ENV, error);
        }
        Log.i("S2Arm", "Game volume: " + value + "% (" + GameVolume.ENV + " set)");
    }

    static String label(Context context, int percent) {
        return percent == 0 ? context.getString(R.string.game_volume_mute) : percent + "%";
    }

    /** 四指菜单那一行的字：「声音：75%」。 */
    static String item(Context context, String titleId) {
        return context.getString(R.string.game_volume_item, label(context, saved(context, titleId)));
    }

    private static boolean save(Context context, String titleId, int percent) {
        try {
            GameVolume.write(context.getFilesDir(), titleId, percent);
            Log.i("S2Arm", "Game volume for " + titleId + ": " + GameVolume.clamp(percent) + "%");
            return true;
        } catch (IOException e) {
            Log.w("S2Arm", "Game volume not saved for " + titleId, e);
            Toast.makeText(context, R.string.game_volume_save_failed, Toast.LENGTH_LONG).show();
            return false;
        }
    }

    /** 局内五档（同 iOS 齿轮菜单「声音」）：选了就存、当场生效。 */
    static void showInGame(Activity activity, String titleId) {
        int current = saved(activity, titleId);
        String[] labels = new String[GameVolume.STEPS.length];
        for (int i = 0; i < labels.length; i++) labels[i] = label(activity, GameVolume.STEPS[i]);
        new AlertDialog.Builder(activity).setTitle(R.string.game_volume)
            .setSingleChoiceItems(labels, GameVolume.stepIndex(current), (dialog, which) -> {
                dialog.dismiss();
                int v = GameVolume.STEPS[which];
                if (v == current) return;
                NativeBridge.setGameVolume(v);   // 当场生效；存不下来也照样生效这一局
                save(activity, titleId, v);
            })
            .setNegativeButton(android.R.string.cancel, null).show();
    }

    /** 游戏库滑条（同 iOS 游戏设置 0–100）：确定才存，下次起局生效。changed 在存了以后调。 */
    static void showLibrary(Activity activity, String titleId, Runnable changed) {
        int current = saved(activity, titleId);
        LinearLayout content = new LinearLayout(activity);
        content.setOrientation(LinearLayout.VERTICAL);
        int pad = Math.round(16 * activity.getResources().getDisplayMetrics().density);
        content.setPadding(pad, pad / 2, pad, 0);
        TextView value = new TextView(activity);
        value.setText(label(activity, current));
        SeekBar bar = new SeekBar(activity);
        bar.setMax(GameVolume.FULL);
        bar.setProgress(current);
        bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) { value.setText(label(activity, progress)); }
            @Override public void onStartTrackingTouch(SeekBar seekBar) { }
            @Override public void onStopTrackingTouch(SeekBar seekBar) { }
        });
        content.addView(value);
        content.addView(bar);
        new AlertDialog.Builder(activity).setTitle(R.string.game_volume).setView(content)
            .setPositiveButton(android.R.string.ok, (dialog, which) -> {
                int v = bar.getProgress();
                if (v != current && save(activity, titleId, v)) changed.run();
            })
            .setNegativeButton(android.R.string.cancel, null).show();
    }
}
