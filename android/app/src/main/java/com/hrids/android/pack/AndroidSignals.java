package com.hrids.android.pack;

import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;

/** GlibcProcess 取消用的信号：发给整个进程组（kill(-pgid)；App 只能给自己 uid 的进程发；组已空的 ESRCH 忽略）。 */
public final class AndroidSignals implements GlibcProcess.Signals {
    @Override public void stopGroup(int pgid) { send(pgid, OsConstants.SIGSTOP); }

    @Override public void killGroup(int pgid) { send(pgid, OsConstants.SIGKILL); }

    private static void send(int pgid, int sig) {
        if (pgid <= 0) return;   // kill(0 / -1, …) 会打到本进程组 / 全部进程
        try {
            Os.kill(-pgid, sig);
        } catch (ErrnoException ignored) {
            // 已退出
        }
    }
}
