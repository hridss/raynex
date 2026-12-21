package com.hrids.android;

import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * 局内菜单的后台预热行（WarmLine，#502）的宿主回归。期望按定好的格式手算，用例与 iOS runtime/tests/t_warm_line.m 一一对应
 * （iOS 的速率是每秒行数，这里是 warmProgress 的 rate×1000）。另核文案：warm_* 五条在 6 种语言里逐字等于 iOS ios/l10n 的 vpad.warm.*
 * （占位符 %1$@ / %2$@ / %ld 对应 %1$s / %2$s / %d），两端说的是同一句话。参数：res 目录、ios/l10n 目录。
 */
public final class WarmLineTest {
    private static int checks;
    private static void eq(String got, String want, String what) {
        checks++;
        if (want == null ? got != null : !want.equals(got)) throw new AssertionError(what + ": got " + got + " want " + want);
    }

    private static String xml(Path res, String dir, String name) throws Exception {
        String s = new String(Files.readAllBytes(res.resolve(dir).resolve("strings.xml")), StandardCharsets.UTF_8);
        Matcher m = Pattern.compile("<string name=\"" + name + "\">([^<]*)</string>").matcher(s);
        if (!m.find()) throw new AssertionError(dir + " has no " + name);
        return androidText(m.group(1));
    }
    /** 照 Android 资源的读法还原字串：外层引号可有可无（有就去掉），反斜杠转义解开（反斜杠加 u 加 4 位十六进制是一个字符，其余反斜杠加一个字符就是那个字符；字串首尾的空格写成反斜杠 u0020 才保得住）。 */
    static String androidText(String raw) {
        String v = raw.length() >= 2 && raw.startsWith("\"") && raw.endsWith("\"") ? raw.substring(1, raw.length() - 1) : raw;
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < v.length(); i++) {
            char c = v.charAt(i);
            if (c != '\\' || i + 1 >= v.length()) { b.append(c); continue; }
            char n = v.charAt(++i);
            if (n == 'u' && i + 4 < v.length()) { b.append((char) Integer.parseInt(v.substring(i + 1, i + 5), 16)); i += 4; }
            else b.append(n);
        }
        return b.toString();
    }
    private static String ios(Path l10n, String lproj, String key) throws Exception {
        String s = new String(Files.readAllBytes(l10n.resolve(lproj).resolve("RaynexHost.strings")), StandardCharsets.UTF_8);
        Matcher m = Pattern.compile("\"" + Pattern.quote(key) + "\"\\s*=\\s*\"((?:[^\"\\\\]|\\\\.)*)\";").matcher(s);
        if (!m.find()) throw new AssertionError(lproj + " has no " + key);
        return m.group(1).replace("%1$@", "%1$s").replace("%2$@", "%2$s").replace("%ld", "%d");
    }

    private static String[] t;   // zh 模板：progress, title, etaSeconds, etaMinutes, first
    private static String line(long phase, long total, long done, long rate1000, long first) {
        return WarmLine.line(new long[] {phase, 0, total, done, rate1000, 0, first}, t[0], t[1], t[2], t[3], t[4]);
    }

    public static void main(String[] args) throws Exception {
        Path res = Path.of(args[0]), l10n = Path.of(args[1]);
        String[] keys = {"warm_progress", "warm_title", "warm_eta_seconds", "warm_eta_minutes", "warm_first"};
        String[] iosKeys = {"vpad.warm.progress", "vpad.warm.title", "vpad.warm.etaSeconds", "vpad.warm.etaMinutes", "vpad.warm.first"};
        String[][] locales = {{"values", "en.lproj"}, {"values-es", "es.lproj"}, {"values-fr", "fr.lproj"}, {"values-ja", "ja.lproj"},
                              {"values-zh", "zh-Hans.lproj"}, {"values-b+zh+Hant", "zh-Hant.lproj"}};
        for (String[] loc : locales)
            for (int i = 0; i < keys.length; i++) eq(xml(res, loc[0], keys[i]), ios(l10n, loc[1], iosKeys[i]), loc[0] + " " + keys[i] + " = iOS " + iosKeys[i]);
        t = new String[keys.length];
        for (int i = 0; i < keys.length; i++) t[i] = xml(res, "values-zh", keys[i]);

        // 后台（phase 2）：40000 行编了 35000，每秒 500 行 → 剩 5000 行 = 10 秒
        eq(line(2, 40000, 35000, 500_000, 0), "后台预热 35k/40k，约 10 秒", "预热中：数量 + 剩余秒数");
        eq(line(2, 40000, 35000, 500_000, 12), "后台预热 35k/40k，约 10 秒 + 首遇 12", "首遇在编不为 0：后面接首遇");
        eq(line(1, 40000, 35000, 500_000, 0), "后台预热 35k/40k，约 10 秒", "加载页阶段同样算");
        eq(line(2, 40000, 35000, 0, 0), "后台预热 35k/40k", "速率没测出来：不写剩余时间");
        eq(line(2, 40000, 4000, 100_000, 0), "后台预热 4k/40k，约 6 分钟", "剩 360 秒 = 6 分钟");
        eq(line(2, 1119, 1000, 1000, 0), "后台预热 1k/1.2k，约 119 秒", "剩 119 秒仍写秒");
        eq(line(2, 1120, 1000, 1000, 0), "后台预热 1k/1.2k，约 2 分钟", "剩 120 秒改写分钟");
        eq(line(2, 1121, 1000, 1000, 0), "后台预热 1k/1.2k，约 3 分钟", "剩 121 秒进到 3 分钟");
        eq(line(2, 500, 499, 1_000_000, 0), "后台预热 499/500，约 1 秒", "不足 1 秒写 1 秒");
        eq(line(2, 40000, 39950, 50_000, 0), "后台预热 39k/40k，约 1 秒", "快编完：已完成往下取，不显示成 40k/40k");
        // 消失：清单编完且首遇为 0
        eq(line(3, 40000, 40000, 0, 0), null, "全部完成、首遇 0：这一行消失");
        eq(line(2, 40000, 40000, 500_000, 0), null, "后台阶段但已编完、首遇 0：消失");
        eq(line(0, 0, 0, 0, 0), null, "没有清单、首遇 0：不出");
        eq(WarmLine.line(null, t[0], t[1], t[2], t[3], t[4]), null, "取不到进度（JNI 没接上）：不出");
        // 清单完了首遇还在编：只写首遇
        eq(line(3, 40000, 40000, 0, 5), "后台预热 + 首遇 5", "清单完、首遇还在编：照样显示");
        eq(line(0, 0, 0, 0, 3), "后台预热 + 首遇 3", "没有清单、只有首遇：照样显示");
        // 行数短写
        eq(WarmLine.count(999, false), "999", "999 原样");
        eq(WarmLine.count(1540, false), "1.5k", "1540 往下取 1.5k");
        eq(WarmLine.count(1540, true), "1.6k", "1540 往上取 1.6k");
        eq(WarmLine.count(2000, true), "2k", "整千不带小数");
        eq(WarmLine.count(9990, true), "10k", "9990 往上取到 10k");
        eq(WarmLine.count(40001, true), "41k", "40001 往上取 41k");
        eq(WarmLine.count(-5, false), "0", "负数按 0");
        System.out.println("WarmLineTest: " + checks + " checks passed");
    }
}
