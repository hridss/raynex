// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Arrays;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * 游戏音量（GameVolume，同 iOS #1186）宿主单测：
 * 五档对 ios/vpad.m、起局变量名与「100 不设」对 ios/settings.m 和 runtime/src/game_volume.c、文案对 iOS l10n；
 * 读写：没有文件 = 100、坏值当 100、超范围截、100 删文件、换名写入不留临时文件、程序号不合规不存。
 * 用法：java com.hrids.android.GameVolumeTest &lt;仓库根&gt; &lt;android/app/src/main/res&gt;
 */
public final class GameVolumeTest {
    private static int checks;

    private static void eq(Object got, Object want, String what) { checks++; if (!java.util.Objects.equals(want, got)) throw new AssertionError(what + ": got " + got + " want " + want); }
    private static void demand(boolean ok, String what) { checks++; if (!ok) throw new AssertionError(what); }

    private static String read(Path p) throws Exception { return new String(Files.readAllBytes(p), StandardCharsets.UTF_8); }

    private static String iosString(Path l10n, String lang, String key) throws Exception {
        Matcher m = Pattern.compile("\"" + Pattern.quote(key) + "\"\\s*=\\s*\"([^\"]*)\";").matcher(read(l10n.resolve(lang + ".lproj/RaynexHost.strings")));
        if (!m.find()) throw new AssertionError("iOS " + lang + " has no " + key);
        return m.group(1);
    }

    private static String androidString(Path res, String dir, String name) throws Exception {
        Matcher m = Pattern.compile("<string name=\"" + Pattern.quote(name) + "\">([^<]*)</string>").matcher(read(res.resolve(dir + "/strings.xml")));
        if (!m.find()) throw new AssertionError(dir + " has no " + name);
        return m.group(1);
    }

    public static void main(String[] args) throws Exception {
        Path repo = Path.of(args[0]), res = Path.of(args[1]), l10n = repo.resolve("ios/l10n");

        // 五档逐个对 iOS 齿轮菜单（ios/vpad.m 「for (NSNumber *p in @[@0, @25, …])」那一行）
        Matcher steps = Pattern.compile("for \\(NSNumber \\*p in @\\[([^\\]]*)\\]\\)[^\\n]*\\n[^\\n]*NSInteger v = p.integerValue;").matcher(read(repo.resolve("ios/vpad.m")));
        demand(steps.find(), "ios/vpad.m volume steps found");
        int[] ios = Arrays.stream(steps.group(1).split(",")).map(s -> s.trim().replace("@", "")).mapToInt(Integer::parseInt).toArray();
        eq(Arrays.toString(GameVolume.STEPS), Arrays.toString(ios), "five steps = iOS");
        // 起局变量名：iOS 落成它、共用 game_volume.c 读它
        demand(read(repo.resolve("ios/settings.m")).contains("\"" + GameVolume.ENV + "\""), "ios/settings.m sets " + GameVolume.ENV);
        demand(read(repo.resolve("runtime/src/game_volume.c")).contains("getenv(\"" + GameVolume.ENV + "\")"), "game_volume.c reads " + GameVolume.ENV);
        eq(GameVolume.FULL, 100, "100 = unchanged");

        // 取值
        eq(GameVolume.clamp(-5), 0, "clamp low");
        eq(GameVolume.clamp(150), 100, "clamp high");
        eq(GameVolume.clamp(37), 37, "clamp keeps");
        eq(GameVolume.parse(null), 100, "parse null");
        eq(GameVolume.parse(""), 100, "parse empty");
        eq(GameVolume.parse("abc"), 100, "parse garbage");
        eq(GameVolume.parse("50\n"), 50, "parse newline");
        eq(GameVolume.parse(" 0 "), 0, "parse zero");
        eq(GameVolume.parse("-3"), 0, "parse negative clamps");
        eq(GameVolume.parse("250"), 100, "parse high clamps");
        eq(GameVolume.parse("99999999999"), 100, "parse overflow = unset");
        eq(GameVolume.launch(100), null, "100: no env (same as iOS)");
        eq(GameVolume.launch(130), null, "over 100 clamps to no env");
        eq(GameVolume.launch(50), "50", "50: env 50");
        eq(GameVolume.launch(0), "0", "mute: env 0");
        eq(GameVolume.stepIndex(0), 0, "step mute");
        eq(GameVolume.stepIndex(75), 3, "step 75");
        eq(GameVolume.stepIndex(100), 4, "step 100");
        eq(GameVolume.stepIndex(60), -1, "slider value off the steps");

        // 存取（真文件）
        Path root = Files.createTempDirectory("s2a-game-volume");
        File dir = root.toFile();
        String id = "0100abcd12345678";
        eq(GameVolume.file(dir, id), new File(new File(dir, "game_volume"), "0100ABCD12345678"), "file per game, upper-case id");
        eq(GameVolume.file(dir, "../etc/passwd0000"), null, "bad id: no file");
        eq(GameVolume.file(dir, null), null, "no id: no file");
        eq(GameVolume.read(dir, id), 100, "never set = 100");
        GameVolume.write(dir, id, 50);
        eq(GameVolume.read(dir, id), 50, "write 50 read 50");
        eq(GameVolume.read(dir, "0100ABCD12345678"), 50, "same game either case");
        eq(read(root.resolve("game_volume/0100ABCD12345678")), "50\n", "stored as a plain number");
        String[] left = new File(dir, "game_volume").list();
        eq(left == null ? 0 : left.length, 1, "no temporary file left");
        GameVolume.write(dir, id, 0);
        eq(GameVolume.read(dir, id), 0, "mute is stored");
        GameVolume.write(dir, id, 140);
        eq(GameVolume.read(dir, id), 100, "over 100 = back to unset");
        demand(!Files.exists(root.resolve("game_volume/0100ABCD12345678")), "100 deletes the file");
        GameVolume.write(dir, id, 100);
        demand(!Files.exists(root.resolve("game_volume/0100ABCD12345678")), "100 when already unset: still nothing");
        eq(GameVolume.read(dir, "0100000000000001"), 100, "another game untouched");
        Files.createDirectories(root.resolve("game_volume"));
        Files.write(root.resolve("game_volume/0100000000000002"), "loud".getBytes(StandardCharsets.US_ASCII));
        eq(GameVolume.read(dir, "0100000000000002"), 100, "unreadable value = 100");
        boolean refused = false;
        try { GameVolume.write(dir, "nope", 50); } catch (java.io.IOException e) { refused = true; }
        demand(refused, "bad id: write refused");

        // 文案逐字同 iOS（vpad.menu.volume / vpad.volume.mute）
        eq(androidString(res, "values", "game_volume"), iosString(l10n, "en", "vpad.menu.volume"), "en title = iOS");
        eq(androidString(res, "values-zh", "game_volume"), iosString(l10n, "zh-Hans", "vpad.menu.volume"), "zh title = iOS");
        eq(androidString(res, "values", "game_volume_mute"), iosString(l10n, "en", "vpad.volume.mute"), "en mute = iOS");
        eq(androidString(res, "values-zh", "game_volume_mute"), iosString(l10n, "zh-Hans", "vpad.volume.mute"), "zh mute = iOS");
        String[][] more = {{"values-ja", "ja"}, {"values-fr", "fr"}, {"values-es", "es"}, {"values-b+zh+Hant", "zh-Hant"}};
        for (String[] m : more) {
            eq(androidString(res, m[0], "game_volume"), iosString(l10n, m[1], "vpad.menu.volume"), m[1] + " title = iOS");
            eq(androidString(res, m[0], "game_volume_mute"), iosString(l10n, m[1], "vpad.volume.mute"), m[1] + " mute = iOS");
            demand(androidString(res, m[0], "game_volume_item").startsWith(iosString(l10n, m[1], "vpad.menu.volume"))
                && androidString(res, m[0], "game_volume_item").endsWith("%1$s"), m[1] + " menu row");
            demand(!androidString(res, m[0], "game_volume_save_failed").isEmpty(), m[1] + " save failure text");
        }
        eq(androidString(res, "values", "game_volume_item"), iosString(l10n, "en", "vpad.menu.volume") + ": %1$s", "en menu row");
        eq(androidString(res, "values-zh", "game_volume_item"), iosString(l10n, "zh-Hans", "vpad.menu.volume") + "：%1$s", "zh menu row");

        try (java.util.stream.Stream<Path> walk = Files.walk(root)) {
            walk.sorted(java.util.Comparator.reverseOrder()).forEach(p -> p.toFile().delete());
        }
        System.out.println("PASS GameVolumeTest: " + checks + " checks");
    }
}
