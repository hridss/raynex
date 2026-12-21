package com.hrids.android;

import java.util.Locale;

/**
 * 局内菜单最上面那一行「后台预热 35k/40k，约 N 秒」（#502），口径逐字同 iOS ios/warm_line.m：
 * 预热清单还没编完、或首遇的管线还在后台编时才有，后者不为 0 时接「 + 首遇 n」；全部编完且首遇为 0 → null（整行消失，不留「完成」）。
 * 数从 NativeBridge.warmProgress() 来：[phase, why, total, done, rate×1000, elapsed 毫秒, pending_first]（phase 0 没清单 / 1 加载页 / 2 后台 / 3 全部完成）。
 * 不依赖 Android：模板由 MainActivity 从 strings.xml 取进来（warm_progress / title / eta_seconds / eta_minutes / first），宿主单测 WarmLineTest 直接测。
 */
final class WarmLine {
    private WarmLine() { }

    /** 行数的短写（同 iOS s2a_warm_count）：< 1000 原样；< 10000 一位小数的 k（1.5k，整千写 2k）；再大取整的 k。roundUp = 往上取（总数用）。 */
    static String count(long n, boolean roundUp) {
        if (n < 0) n = 0;
        if (n < 1000) return Long.toString(n);
        if (n < 10000) {
            long tenths = roundUp ? (n + 99) / 100 : n / 100;
            return tenths % 10 != 0 ? (tenths / 10) + "." + (tenths % 10) + "k" : (tenths / 10) + "k";
        }
        return (roundUp ? (n + 999) / 1000 : n / 1000) + "k";
    }

    /** p = warmProgress() 的 7 个数（null / 不足 7 个 = 取不到 → 不出这一行）；其余五个是 strings.xml 的模板。 */
    static String line(long[] p, String progress, String title, String etaSeconds, String etaMinutes, String first) {
        if (p == null || p.length < 7) return null;
        long phase = p[0], total = p[2], done = p[3], rate1000 = p[4], firstPending = p[6];
        boolean listLeft = (phase == 1 || phase == 2) && total > 0 && done < total;
        if (!listLeft && firstPending <= 0) return null;
        StringBuilder s = new StringBuilder();
        if (listLeft) {
            s.append(String.format(Locale.ROOT, progress, count(done, false), count(total, true)));
            if (rate1000 > 0) {   // 速率还没测出来（刚开始 / 停住）就不写剩余时间
                long secs = (long) Math.ceil((double) (total - done) * 1000.0 / rate1000);
                if (secs < 120) s.append(String.format(Locale.ROOT, etaSeconds, Math.max(secs, 1)));
                else s.append(String.format(Locale.ROOT, etaMinutes, (secs + 59) / 60));
            }
        } else {
            s.append(title);
        }
        if (firstPending > 0) s.append(String.format(Locale.ROOT, first, firstPending));
        return s.toString();
    }
}
