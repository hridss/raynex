package org.s2arm.android;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.util.Log;
import java.util.concurrent.CountDownLatch;

/**
 * 直连安全网提示页（安卓侧 UI 胶水；判定与记录在共用 runtime/src/dguard.c）：
 * 连续失败满限时 native 的 s2a_android_dguard_prompt 经 JNI 调进来，游戏线程阻塞
 * 在这里，玩家选「仍然启动」才返回——同 iOS 提示页只有一个出口。
 * 标题与按钮文案与 runtime/include/s2a_dguard.h 对齐（提示语是安卓版路径，
 * 共用头里那条是 Mac/iPhone 的安装口径）；spec 检查只认 S2A_DPROMPT_* / S2A_DGUARD_*
 * 宏，平台差异文案不进共用头。
 */
final class DguardNotice {
    // 文案在 strings.xml（dguard_*，跟界面语言）：标题 / 仍然启动逐字同 S2A_DGUARD_TITLE(_EN) / S2A_DGUARD_GO(_EN)
    private final Activity activity;
    private final Object lock = new Object();
    private boolean active = true;
    private CountDownLatch pending;
    private AlertDialog dialog;   // UI thread only

    DguardNotice(Activity activity) { this.activity = activity; }

    void resume() { synchronized (lock) { active = true; } }
    void pause() {
        CountDownLatch latch;
        synchronized (lock) { active = false; latch = pending; }
        if (latch != null) latch.countDown();   // Activity 退走就当「仍然启动」继续：提示是提醒不是闸门
        activity.runOnUiThread(() -> { if (dialog != null) dialog.dismiss(); });
    }

    /** Blocks the caller (game thread) until the player taps Start anyway (dguard_go) or the Activity pauses. */
    void show(String diag) {
        Log.i("S2Arm", "dguard: " + diag);
        if (android.os.Looper.myLooper() == android.os.Looper.getMainLooper()) return;   // 主线程等闩死锁，不该到这里
        final CountDownLatch done = new CountDownLatch(1);
        synchronized (lock) {
            if (!active) return;
            pending = done;
        }
        activity.runOnUiThread(() -> {
            synchronized (lock) {
                if (!active || pending != done || activity.isFinishing() || activity.isDestroyed()) {
                    done.countDown();
                    return;
                }
            }
            try {
                AlertDialog d = new AlertDialog.Builder(activity)
                    .setTitle(R.string.dguard_title)
                    .setMessage(R.string.dguard_message)
                    .setPositiveButton(R.string.dguard_go, (which, button) -> done.countDown())
                    .create();
                d.setOnDismissListener(which -> { dialog = null; done.countDown(); });
                d.setCancelable(false);
                dialog = d;
                d.show();
            } catch (RuntimeException error) {
                dialog = null;
                done.countDown();
                Log.e("S2Arm", "dguard notice could not be shown", error);
            }
        });
        try { done.await(); }
        catch (InterruptedException interrupted) { Thread.currentThread().interrupt(); }
        synchronized (lock) { if (pending == done) pending = null; }
    }
}
