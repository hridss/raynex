// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package org.s2arm.android;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.IBinder;
import android.util.Log;

/**
 * 登录期间把启动器进程固定在 foreground-service 优先级。
 *
 * OAuth 回调只能由本进程监听的回环端口收到（Nextendo 只接受 http://127.0.0.1:<port>/callback）。
 * 启动器切到浏览器后是后台进程：安卓 12+ 的 cached app freezer 会冻结它，国产 ROM 也可能直接回收，
 * 之后浏览器跳转回调地址会一直挂起或连接被拒，玩家看到「点了授权没反应」。这里只保活，登录流程仍在
 * {@link AndroidNextendoSettings#signIn} 的线程里；完成、失败或超时后由它停止。
 */
public final class NextendoSignInService extends Service {
    private static final String CHANNEL = "nextendo_sign_in";
    private static final int NOTIFICATION = 2;

    static void start(Context context) {
        try {
            context.startForegroundService(new Intent(context, NextendoSignInService.class));
        } catch (IllegalStateException | SecurityException error) {
            // 启动失败不挡登录：退回无保活的原流程，回调仍可能成功。
            Log.w("S2Arm", "Cannot start Nextendo sign-in keepalive", error);
        }
    }

    static void stop(Context context) {
        try {
            context.stopService(new Intent(context, NextendoSignInService.class));
        } catch (RuntimeException error) {
            Log.w("S2Arm", "Cannot stop Nextendo sign-in keepalive", error);
        }
    }

    private Notification notification() {
        NotificationManager manager = getSystemService(NotificationManager.class);
        NotificationChannel channel = new NotificationChannel(CHANNEL, getString(R.string.nextendo_sign_in_channel),
                NotificationManager.IMPORTANCE_LOW);
        channel.setShowBadge(false);
        manager.createNotificationChannel(channel);
        Intent open = new Intent(this, IconEntryActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        PendingIntent tap = PendingIntent.getActivity(this, 0, open, PendingIntent.FLAG_IMMUTABLE);
        return new Notification.Builder(this, CHANNEL)
                .setSmallIcon(R.drawable.ic_stat_raynex)
                .setContentTitle(getApplicationInfo().loadLabel(getPackageManager()))
                .setContentText(getString(R.string.nextendo_sign_in_waiting))
                .setContentIntent(tap).setOngoing(true).setOnlyAlertOnce(true).build();
    }

    @Override public int onStartCommand(Intent intent, int flags, int startId) {
        try {
            if (Build.VERSION.SDK_INT >= 34)
                startForeground(NOTIFICATION, notification(), ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE);
            else   // 安卓 11–13 没有 specialUse 类型常量：用两参版本，类型取清单里声明的
                startForeground(NOTIFICATION, notification());
        } catch (IllegalStateException | SecurityException error) {
            Log.w("S2Arm", "Cannot promote Nextendo sign-in keepalive", error);
            stopSelf();
        }
        return START_NOT_STICKY;
    }

    @Override public IBinder onBind(Intent intent) {
        return null;
    }
}
