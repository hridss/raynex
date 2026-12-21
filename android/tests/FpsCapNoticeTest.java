package com.hrids.android;

import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * 档位梯子屏上提示（FpsCapNotice，#48 P8）的宿主回归，期望按 iOS ios/app.m s2a_ios_fps_capped 的口径手写：
 * 原因 4 → 压回那条带按钮、15 秒收；开 60 帧会加速 → 只说明、不给按钮、8 秒收；原因 0 → 恢复、6 秒收；别的原因不显示；
 * 后来的盖掉前面的；按钮只在压回那条显示时算数、只回一次。
 * 另核文案：fps_cap_* 四条中英文逐字等于 iOS ios/l10n 的 app.fpsCap.*（zh-Hans / en），两端说的是同一件事。
 * 参数：res 目录、ios/l10n 目录。
 */
public final class FpsCapNoticeTest {
    private static int checks;
    private static void eq(long got, long want, String what) { checks++; if (got != want) throw new AssertionError(what + ": got " + got + " want " + want); }
    private static void demand(boolean ok, String what) { checks++; if (!ok) throw new AssertionError(what); }

    private static String xml(Path res, String dir, String name) throws Exception {
        String s = new String(Files.readAllBytes(res.resolve(dir).resolve("strings.xml")), StandardCharsets.UTF_8);
        Matcher m = Pattern.compile("<string name=\"" + name + "\">([^<]*)</string>").matcher(s);
        if (!m.find()) throw new AssertionError(dir + " has no " + name);
        return m.group(1).replace("\\n", "\n").replace("\\'", "'");
    }
    private static String ios(Path l10n, String lproj, String key) throws Exception {
        String s = new String(Files.readAllBytes(l10n.resolve(lproj).resolve("RaynexHost.strings")), StandardCharsets.UTF_8);
        Matcher m = Pattern.compile("\"" + Pattern.quote(key) + "\"\\s*=\\s*\"((?:[^\"\\\\]|\\\\.)*)\";").matcher(s);
        if (!m.find()) throw new AssertionError(lproj + " has no " + key);
        return m.group(1).replace("\\\"", "\"");
    }

    public static void main(String[] args) throws Exception {
        FpsCapNotice n = new FpsCapNotice();
        eq(n.visible(0), FpsCapNotice.NONE, "nothing at start");
        demand(!n.retry(0), "no button to press at start");

        demand(n.on(FpsCapNotice.REASON_LADDER, false, 1000), "ladder cap shows");
        eq(n.visible(1000), FpsCapNotice.LADDER, "ladder notice with the retry button");
        eq(n.changeIn(1000), 15_000, "ladder notice changes in 15 s");
        eq(n.visible(15_999), FpsCapNotice.LADDER, "still up just before 15 s");
        eq(n.visible(16_000), FpsCapNotice.NONE, "gone at 15 s");
        demand(!n.retry(16_000), "button does not count after the notice is gone");

        demand(n.on(FpsCapNotice.REASON_LADDER, false, 20_000), "ladder cap again");
        demand(n.retry(21_000), "pressing the button counts while it shows");
        eq(n.visible(21_000), FpsCapNotice.NONE, "pressing the button takes the notice away");
        demand(!n.retry(21_001), "a second press does not retry again");
        eq(n.changeIn(21_000), -1, "nothing pending after the press");

        demand(n.on(FpsCapNotice.REASON_LADDER, true, 30_000), "ladder cap on a build that speeds up at 60 still explains");
        eq(n.visible(30_000), FpsCapNotice.FAST, "explanation only, no retry");
        eq(n.changeIn(30_000), 8_000, "explanation changes in 8 s");
        demand(!n.retry(30_000), "no retry for a build that speeds up at 60");
        eq(n.visible(30_000), FpsCapNotice.FAST, "a press elsewhere does not take the explanation away");

        demand(n.on(FpsCapNotice.REASON_RESTORED, false, 40_000), "restored shows");
        eq(n.visible(40_000), FpsCapNotice.RESTORED, "restored notice");
        eq(n.changeIn(40_000), 6_000, "restored changes in 6 s");
        demand(!n.retry(40_000), "no retry on the restored notice");

        demand(n.on(FpsCapNotice.REASON_LADDER, false, 41_000), "a newer cap replaces the restored notice");
        eq(n.visible(41_000), FpsCapNotice.LADDER, "newest notice shows");
        demand(!n.on(1, false, 42_000) && !n.on(2, false, 42_000) && !n.on(3, false, 42_000), "thermal / low power / A-B reasons show nothing");
        eq(n.visible(42_000), FpsCapNotice.LADDER, "an ignored reason does not replace what shows");

        Path res = Path.of(args[0]), l10n = Path.of(args[1]);
        String[][] pairs = {{"fps_cap_ladder", "app.fpsCap.ladder"}, {"fps_cap_fast", "app.fpsCap.fast"},
                            {"fps_cap_restored", "app.fpsCap.restored"}, {"fps_cap_retry", "app.fpsCap.retry"}};
        for (String[] p : pairs) {
            demand(xml(res, "values-zh", p[0]).equals(ios(l10n, "zh-Hans.lproj", p[1])), "zh " + p[0] + " = iOS " + p[1]);
            demand(xml(res, "values", p[0]).equals(ios(l10n, "en.lproj", p[1])), "en " + p[0] + " = iOS " + p[1]);
        }
        System.out.println("PASS FpsCapNoticeTest: " + checks + " checks");
    }
}
