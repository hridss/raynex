// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * 游戏语言（GameLanguages，同 iOS 按款选）的宿主单测。参数：仓库根、安卓资源目录。
 * <ul>
 * <li>列表、位序、各语言写法对 iOS（ios/settings.m、ios/l10n）、pack/jobs/community.py 和宿主枚举（compat/.../SystemLanguage.cs、TitleLanguage.cs）；</li>
 * <li>起局：跟随系统 / 认不出什么都不设；选了某种只设 S2A_SYSTEM_LANGUAGE = 枚举名，回它的标签，标签过 BootSpec 的语言校验不被改写；</li>
 * <li>control.nacp 支持位、合成件、长度边界；下拉列哪些、「这款不支持 X，起局用 Y」那一行；文案中英逐字等于 iOS。</li>
 * </ul>
 * 标签经服务层 SystemLocale.Map 映射回同一种、fromTag 与 Map 逐个对、支持位与 community.py 逐个对：game_language_reference_test.py（C# / Python 当参照）。
 */
public final class GameLanguagesTest {
    private static int checks;

    private static void eq(Object got, Object want, String what) { checks++; if (!java.util.Objects.equals(want, got)) throw new AssertionError(what + ": got " + got + " want " + want); }
    private static void demand(boolean ok, String what) { checks++; if (!ok) throw new AssertionError(what); }
    private static String read(Path p) throws Exception { return new String(Files.readAllBytes(p), StandardCharsets.UTF_8); }

    private static List<String> quoted(String text) {   // @"x" / "x" 依次取出
        List<String> out = new ArrayList<>();
        Matcher m = Pattern.compile("@?\"([^\"]*)\"").matcher(text);
        while (m.find()) out.add(m.group(1));
        return out;
    }
    private static String between(String text, String start, String end) {
        int a = text.indexOf(start);
        if (a < 0) throw new AssertionError("no " + start);
        int b = text.indexOf(end, a + start.length());
        if (b < 0) throw new AssertionError("no " + end + " after " + start);
        return text.substring(a + start.length(), b);
    }
    private static List<String> enumNames(Path cs) throws Exception {   // enum 体里的名字，按声明顺序
        String text = read(cs);
        int a = text.indexOf('{', text.indexOf(" enum ")), b = text.indexOf('}', a);
        List<String> out = new ArrayList<>();
        for (String item : text.substring(a + 1, b).split(",")) if (!item.trim().isEmpty()) out.add(item.trim());
        return out;
    }
    private static String xml(Path res, String dir, String name) throws Exception {
        Matcher m = Pattern.compile("<string name=\"" + name + "\">([^<]*)</string>").matcher(read(res.resolve(dir).resolve("strings.xml")));
        if (!m.find()) throw new AssertionError(dir + " has no " + name);
        return m.group(1).replace("\\'", "'");
    }
    private static String ios(Path l10n, String lproj, String key) throws Exception {
        Matcher m = Pattern.compile("\"" + Pattern.quote(key) + "\"\\s*=\\s*\"((?:[^\"\\\\]|\\\\.)*)\";").matcher(read(l10n.resolve(lproj).resolve("RaynexHost.strings")));
        if (!m.find()) throw new AssertionError(lproj + " has no " + key);
        return m.group(1).replace("\\\"", "\"");
    }
    private static String numbered(String ios) {   // %@ → %1$s、%2$s …
        StringBuilder out = new StringBuilder(); int n = 0, from = 0;
        for (int at; (at = ios.indexOf("%@", from)) >= 0; from = at + 2) out.append(ios, from, at).append('%').append(++n).append("$s");
        return out.append(ios.substring(from)).toString();
    }
    private static byte[] nacp(int length, long flag, boolean synthesized) {
        byte[] b = new byte[length];
        for (int i = 0; i < 4 && 0x302C + i < length; i++) b[0x302C + i] = (byte) (flag >>> (8 * i));
        if (synthesized && length > 0x3060) b[0x3060] = '?';
        return b;
    }

    public static void main(String[] args) throws Exception {
        Path repo = Path.of(args[0]), res = Path.of(args[1]), l10n = repo.resolve("ios/l10n");
        String settings = read(repo.resolve("ios/settings.m"));

        // ① 列表与位序：iOS / community.py / 宿主枚举
        eq(GameLanguages.VALUES, quoted(between(settings, "NSArray<NSString *> *s2a_ios_game_languages(void) {", "}")), "① values = iOS s2a_ios_game_languages");
        eq(GameLanguages.NACP, quoted(between(settings, "static NSArray<NSString *> *nacp_language_names(void) {", "}")), "① NACP bits = iOS nacp_language_names");
        eq(GameLanguages.NACP, quoted(between(read(repo.resolve("pack/jobs/community.py")), "NACP_LANGUAGES = (", ")")), "① NACP bits = community.py");
        Path state = repo.resolve("compat/tree/src/Ryujinx.HLE/HOS/SystemState");
        eq(GameLanguages.NACP, enumNames(state.resolve("TitleLanguage.cs")), "① NACP bits = TitleLanguage enum order");
        List<String> system = new ArrayList<>(enumNames(state.resolve("SystemLanguage.cs")));
        system.removeAll(Arrays.asList("Chinese", "Taiwanese"));   // 旧版中文两项 Switch 菜单里没有，iOS 也不列
        eq(new java.util.TreeSet<>(GameLanguages.VALUES.subList(1, 19)), new java.util.TreeSet<>(system), "① 18 values = SystemLanguage without Chinese / Taiwanese");
        eq(system.size(), 18, "① SystemLanguage has 18 menu languages");

        // ② 各语言写法 = iOS s2a_ios_game_language_label（S2AL 的键按中英 l10n 解开，两边必须一样）
        String labels = between(settings, "NSDictionary *names = @{", "};");
        Matcher pair = Pattern.compile("@\"(\\w+)\":\\s*(?:S2AL\\(@\"([\\w.]+)\"\\)|@\"([^\"]*)\")").matcher(labels);
        Map<String, String> iosNames = new HashMap<>();
        while (pair.find()) {
            String name = pair.group(3);
            if (pair.group(2) != null) {
                name = ios(l10n, "zh-Hans.lproj", pair.group(2));
                eq(ios(l10n, "en.lproj", pair.group(2)), name, "② " + pair.group(2) + " is the same in en and zh-Hans");
            }
            iosNames.put(pair.group(1), name);
        }
        eq(iosNames.size(), 18, "② iOS label table has 18 languages");
        for (String v : GameLanguages.VALUES.subList(1, 19)) eq(GameLanguages.name(v), iosNames.get(v), "② name " + v);
        eq(GameLanguages.name(GameLanguages.SYSTEM), null, "② system has no fixed name");
        eq(GameLanguages.name("Klingon"), null, "② unknown has no name");
        eq(GameLanguages.name(null), null, "② null has no name");

        // ③ 存值、标签、起局
        eq(GameLanguages.normalize(null), GameLanguages.SYSTEM, "③ never chosen = system");
        eq(GameLanguages.normalize("Klingon"), GameLanguages.SYSTEM, "③ unknown = system");
        eq(GameLanguages.normalize("Chinese"), GameLanguages.SYSTEM, "③ old Chinese enum not offered = system");
        eq(GameLanguages.normalize("japanese"), GameLanguages.SYSTEM, "③ names are case-sensitive");
        for (String v : GameLanguages.VALUES) eq(GameLanguages.normalize(v), v, "③ normalize keeps " + v);
        eq(GameLanguages.tag(GameLanguages.SYSTEM), null, "③ system: no tag");
        eq(GameLanguages.tag("Klingon"), null, "③ unknown: no tag");
        eq(GameLanguages.tag(null), null, "③ null: no tag");
        List<String> tags = new ArrayList<>();
        for (String v : GameLanguages.VALUES.subList(1, 19)) {
            String tag = GameLanguages.tag(v);
            demand(tag != null, "③ tag for " + v);
            tags.add(tag);
            BootSpec spec = new BootSpec();
            eq(spec.language(tag), tag, "③ BootSpec keeps tag " + tag);
            eq(spec.diagnostics, new ArrayList<String>(), "③ BootSpec has no complaint about " + tag);
            eq(GameLanguages.fromTag(tag), v, "③ fromTag(tag(" + v + "))");
            Map<String, String> env = new HashMap<>();
            eq(GameLanguages.launch(v, env::put), tag, "③ launch " + v + " returns its tag");
            eq(env, Map.of("S2A_SYSTEM_LANGUAGE", v), "③ launch " + v + " sets only S2A_SYSTEM_LANGUAGE = enum name");
        }
        eq(new LinkedHashSet<>(tags).size(), 18, "③ 18 distinct tags");
        for (String v : new String[] {GameLanguages.SYSTEM, "Klingon", null, "", "Chinese"}) {
            Map<String, String> env = new HashMap<>();
            eq(GameLanguages.launch(v, env::put), null, "③ launch " + v + ": no tag");
            eq(env.size(), 0, "③ launch " + v + ": environment untouched");
        }

        // ④ control.nacp 支持位
        eq(GameLanguages.supported(null), List.of(), "④ no file = unknown");
        eq(GameLanguages.supported(nacp(0x302F, 0xffffffffL, false)), List.of(), "④ too short = unknown");
        eq(GameLanguages.supported(nacp(0x4000, 0, false)), List.of(), "④ zero flags = unknown");
        eq(GameLanguages.supported(nacp(0x4000, 0x3ffff, true)), List.of(), "④ synthesized (0x3060 = ?) = unknown");
        eq(GameLanguages.supported(nacp(0x3030, 1 << 2, false)), List.of("Japanese"), "④ exactly 0x3030 bytes read");
        eq(GameLanguages.supported(nacp(0x3061, 1 << 2, false)), List.of("Japanese"), "④ 0x3061 bytes, not synthesized");
        eq(GameLanguages.supported(nacp(0x3060, 1 << 2, true)), List.of("Japanese"), "④ 0x3060 bytes: no marker byte to read");
        for (int bit = 0; bit < 18; bit++) eq(GameLanguages.supported(nacp(0x4000, 1L << bit, false)), List.of(GameLanguages.NACP.get(bit)), "④ bit " + bit);
        eq(GameLanguages.supported(nacp(0x4000, 0xfffc0000L, false)), List.of(), "④ bits 18..31 are not languages");
        eq(GameLanguages.supported(nacp(0x4000, 0xffffffffL, false)), GameLanguages.NACP, "④ all bits = all 18 in bit order");
        eq(GameLanguages.supported(nacp(0x4000, (1 << 14) | (1 << 13) | 1, false)), List.of("AmericanEnglish", "TraditionalChinese", "SimplifiedChinese"), "④ zh + en");

        // ⑤ 下拉列哪些
        eq(GameLanguages.choices(List.of(), GameLanguages.SYSTEM), GameLanguages.VALUES, "⑤ unknown: all");
        eq(GameLanguages.choices(List.of("Japanese", "AmericanEnglish"), GameLanguages.SYSTEM), List.of("system", "AmericanEnglish", "Japanese"), "⑤ supported only, in menu order");
        eq(GameLanguages.choices(List.of("Japanese", "AmericanEnglish"), "French"), List.of("system", "AmericanEnglish", "Japanese", "French"), "⑤ current kept though unsupported");
        eq(GameLanguages.choices(List.of("Japanese"), "Japanese"), List.of("system", "Japanese"), "⑤ current supported: once");

        // ⑥ 起局想要哪种、实际用哪种、那一行提示（跟随系统时按手机第一个系统语言的标签）
        eq(GameLanguages.wanted(GameLanguages.SYSTEM, "zh-Hans-CN"), "SimplifiedChinese", "⑥ follow: device tag");
        eq(GameLanguages.wanted(null, "ja-JP"), "Japanese", "⑥ never chosen = follow");
        eq(GameLanguages.wanted(GameLanguages.SYSTEM, "xx"), "AmericanEnglish", "⑥ unknown device language = American English (host)");
        eq(GameLanguages.wanted("Korean", "zh-Hans-CN"), "Korean", "⑥ chosen wins");
        eq(GameLanguages.wanted("Klingon", "de-DE"), "German", "⑥ unknown stored = follow");
        eq(GameLanguages.effective("Korean", List.of()), "Korean", "⑥ unknown list: wanted");
        eq(GameLanguages.effective("Korean", List.of("Japanese", "Korean")), "Korean", "⑥ supported: wanted");
        eq(GameLanguages.effective("Korean", List.of("Japanese", "BritishEnglish", "AmericanEnglish")), "AmericanEnglish", "⑥ American English first");
        eq(GameLanguages.effective("Korean", List.of("Japanese", "BritishEnglish")), "BritishEnglish", "⑥ then British English");
        eq(GameLanguages.effective("Korean", List.of("Japanese", "French")), "Japanese", "⑥ then the game's first");
        eq(GameLanguages.effective("SimplifiedChinese", List.of("TraditionalChinese", "Japanese")), "TraditionalChinese", "⑥ no English: the game's first (bit order)");
        eq(GameLanguages.fallback(GameLanguages.SYSTEM, "zh-Hans-CN", List.of()), null, "⑥ unknown list: no line");
        eq(GameLanguages.fallback(GameLanguages.SYSTEM, "zh-Hans-CN", List.of("AmericanEnglish", "SimplifiedChinese")), null, "⑥ supported: no line");
        demand(Arrays.equals(GameLanguages.fallback(GameLanguages.SYSTEM, "zh-Hans-CN", List.of("AmericanEnglish", "Japanese")),
            new String[] {"SimplifiedChinese", "AmericanEnglish"}), "⑥ follow zh, game has en/ja: line zh → en");
        demand(Arrays.equals(GameLanguages.fallback("French", "zh-Hans-CN", List.of("Japanese")), new String[] {"French", "Japanese"}), "⑥ chosen fr, game has ja only: line fr → ja");
        eq(GameLanguages.fallback("Japanese", "zh-Hans-CN", List.of("Japanese")), null, "⑥ chosen and supported: no line");

        // ⑦ 文案中英逐字等于 iOS
        String[][] keys = {{"game_language", "settings.gameLanguage"}, {"game_language_system", "settings.gameLanguage.system"},
            {"game_language_restart", "settings.gameLanguage.restart"}, {"game_language_fallback", "settings.gameLanguage.fallback"},
            {"game_language_got_it", "common.gotIt"}};
        for (String[] k : keys) {
            eq(xml(res, "values-zh", k[0]), numbered(ios(l10n, "zh-Hans.lproj", k[1])), "⑦ zh " + k[0] + " = iOS " + k[1]);
            eq(xml(res, "values", k[0]), numbered(ios(l10n, "en.lproj", k[1])), "⑦ en " + k[0] + " = iOS " + k[1]);
        }
        System.out.println("PASS GameLanguagesTest: " + checks + " checks");
    }
}
