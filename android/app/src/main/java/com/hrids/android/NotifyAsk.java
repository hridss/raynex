// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

/**
 * 「开始出包」前问一次通知权限（安卓 13+ 运行时授权，通知栏看出包进度用）的判定，不碰 android.*，宿主单测直接跑。
 *
 * <ul>
 * <li>已授权：直接开始。</li>
 * <li>只问一次：问过（偏好里记着）或系统说拒绝过（shouldShowRequestPermissionRationale）就不再问，直接开始。</li>
 * <li>要问：先记「问过」、再发请求，<b>等回答</b>才开始；允许、禁止、被取消（结果为空）都照常开始。</li>
 * <li>回答前本页被重建（旋转 / 退后台被回收）：{@link #waiting()} 存进实例状态、重建后 {@link #restore} 回来，系统把回答投给新实例，
 *     不重复请求；回答始终没到（授权页随进程一起没了），再点「开始出包」就直接开始，也不再问。</li>
 * </ul>
 */
final class NotifyAsk {
    /** 页面这边的能力：PackActivity 用框架 API 实现，单测用记账的假实现。 */
    interface Host {
        boolean granted();
        boolean deniedBefore();   // shouldShowRequestPermissionRationale
        boolean asked();          // 偏好里「问过一次」
        void markAsked();
        void request();
        void startPack();
    }

    private final Host host;
    private boolean waiting;

    NotifyAsk(Host host) { this.host = host; }

    /** 重建后接上：实例状态里存的「在等回答」。 */
    void restore(boolean waiting) { this.waiting = waiting; }

    boolean waiting() { return waiting; }

    void startClicked() {
        if (waiting) {   // 回答没到却又能点到按钮：授权页已不在，别再等、也不再问
            waiting = false;
            host.startPack();
            return;
        }
        if (host.granted() || host.asked() || host.deniedBefore()) {
            host.startPack();
            return;
        }
        host.markAsked();
        waiting = true;
        host.request();
    }

    /** onRequestPermissionsResult：不论答了什么都开始；不是本页在等的回答（重复投递）不动。 */
    void answered() {
        if (!waiting) return;
        waiting = false;
        host.startPack();
    }
}
