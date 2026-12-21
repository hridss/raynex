package com.hrids.android;

/**
 * 档位梯子压回 / 放开 60 帧时的屏上提示该显示哪一条（runtime/src/qladder_host.c → s2a_ios_fps_capped → bridge.cpp
 * → NativeBridge.fpsCapped；#48 P8）。不依赖 Android，宿主单测 FpsCapNoticeTest 直接测；显示由 MainActivity 做。
 * 口径同 iOS（ios/app.m s2a_ios_fps_capped）：
 *   原因 4（这一局跑不稳 60 帧，梯子压回原帧率）：说明原因，带「改回 60 帧，本局不再自动降」按钮，15 秒收；
 *     本构建号开 60 帧会加速（s2a_caps_fps_fast）时不给按钮、只说明，8 秒收（11-24 #2201 维护者：点了就加速，是坏选项）；
 *   原因 0（60 帧恢复）：一行提示，6 秒收；
 *   别的原因（热 / 低电量自动降档的 1 / 2，11-13 已删）不显示。
 * 后来的提示盖掉前面的。按钮只在压回那条显示时算数：点一次就收、只回一次（返回 true 才调 native 重试）。
 */
final class FpsCapNotice {
    static final int NONE = 0, LADDER = 1, FAST = 2, RESTORED = 3;   // 显示哪一条
    static final int REASON_RESTORED = 0, REASON_LADDER = 4;          // s2a_ios_fps_capped 的原因（runtime/include/s2a_qladder.h s2a_ql_fps_note）
    private int kind;
    private long until;   // 单调毫秒；到这一刻收

    /** 一条提示显示几秒（同 iOS：压回 15、加速说明 8、恢复 6）。 */
    static int seconds(int kind) { return kind == LADDER ? 15 : kind == FAST ? 8 : kind == RESTORED ? 6 : 0; }

    /** 来一件事：reason = s2a_ios_fps_capped 的原因；fast = 本构建号开 60 帧会加速；now = 单调毫秒。返回要不要显示。 */
    boolean on(int reason, boolean fast, long now) {
        int k = reason == REASON_LADDER ? (fast ? FAST : LADDER) : reason == REASON_RESTORED ? RESTORED : NONE;
        if (k == NONE) return false;
        kind = k;
        until = now + seconds(k) * 1000L;
        return true;
    }

    /** 此刻显示哪一条：LADDER / FAST / RESTORED / NONE。 */
    int visible(long now) { return now < until ? kind : NONE; }

    /** 玩家点了「改回 60 帧」：只有压回那条正显示时算数，收掉提示；返回 true 时调用方调 native 重试（只一次）。 */
    boolean retry(long now) {
        if (visible(now) != LADDER) return false;
        kind = NONE;
        until = 0;
        return true;
    }

    /** 过多久显示内容会自己变（到时间收）；-1 = 不会自己变。 */
    long changeIn(long now) { return now < until ? until - now : -1; }
}
