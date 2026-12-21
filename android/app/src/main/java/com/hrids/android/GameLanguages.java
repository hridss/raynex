// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.List;
import java.util.Locale;

/**
 * 游戏语言（按款选，同 iOS ios/settings.m / ios/game_options.m）的纯逻辑，不依赖 Android；宿主单测 GameLanguagesTest 直接测，
 * game_language_reference_test.py 拿服务层 SystemLocale.Map 与 pack/jobs/community.py 当参照逐个对。
 * <ul>
 * <li>值 = 宿主 SystemLanguage 枚举名，「跟随系统」是 system；列表顺序同 iOS s2a_ios_game_languages。</li>
 * <li>只列这款支持的：control.nacp 支持语言标志（0x302C，位序 = 宿主 TitleLanguage）；读不到、标志为 0、合成件（0x3060 是「?」）= 不知道，全列；
 *     已选的这款不支持也留着（同 iOS）。</li>
 * <li>起局怎么交给宿主（安卓带配置的会话，android/core-runtime/README.md）：语言只认 HostApi 的语言标签（经 SystemLocale.Map），
 *     所以选了的语言换成 {@link #tag} 的标签；另设 S2A_SYSTEM_LANGUAGE = 枚举名，只当「玩家明确选了」的标记（S2AHooks.ExplicitSystemLanguage，
 *     合成件 / 支持位为 0 时听玩家的）。跟随系统两样都不设。</li>
 * </ul>
 */
final class GameLanguages {
    static final String SYSTEM = "system";
    static final String ENV = "S2A_SYSTEM_LANGUAGE";

    /** 下拉的全部值，顺序同 iOS s2a_ios_game_languages。 */
    static final List<String> VALUES = Collections.unmodifiableList(Arrays.asList(
        SYSTEM, "SimplifiedChinese", "TraditionalChinese", "AmericanEnglish", "BritishEnglish", "Japanese", "Korean", "French", "CanadianFrench",
        "German", "Spanish", "LatinAmericanSpanish", "Italian", "Dutch", "Portuguese", "BrazilianPortuguese", "Russian", "Polish", "Thai"));

    /** control.nacp 支持语言标志的位序（宿主 TitleLanguage，同 pack/jobs/community.py NACP_LANGUAGES）。 */
    static final List<String> NACP = Collections.unmodifiableList(Arrays.asList(
        "AmericanEnglish", "BritishEnglish", "Japanese", "French", "German", "LatinAmericanSpanish", "Spanish", "Italian", "Dutch",
        "CanadianFrench", "Portuguese", "Russian", "Korean", "TraditionalChinese", "SimplifiedChinese", "BrazilianPortuguese", "Polish", "Thai"));

    /** 每种语言交给宿主的 BCP 47 标签：经 SystemLocale.Map 映射回同一种（game_language_reference_test 逐个对）。下标同 VALUES。 */
    private static final String[] TAGS = {
        null, "zh-Hans", "zh-Hant", "en-US", "en-GB", "ja", "ko", "fr-FR", "fr-CA",
        "de", "es-ES", "es-419", "it", "nl", "pt-PT", "pt-BR", "ru", "pl", "th"};

    /** 各语言自己的写法，同 iOS s2a_ios_game_language_label（简 / 繁 / 日三项 iOS 取自 l10n，各语言里都是这个写法）。下标同 VALUES，跟随系统由调用方按界面语言给。 */
    private static final String[] NAMES = {
        null, "简体中文", "繁體中文", "English (US)", "English (UK)", "日本語", "한국어", "Français", "Français (Canada)",
        "Deutsch", "Español", "Español (Latinoamérica)", "Italiano", "Nederlands", "Português", "Português (Brasil)", "Русский", "Polski", "ไทย"};

    private GameLanguages() {}

    /** 存值 → 认得的值；没存过、认不出 → 跟随系统（同 iOS：不在列表里的当跟随系统）。 */
    static String normalize(String stored) {
        return stored != null && VALUES.contains(stored) ? stored : SYSTEM;
    }

    /** 选了这种语言时交给宿主的标签；跟随系统 / 认不出 → null（不换，照旧是手机第一个系统语言）。 */
    static String tag(String value) {
        int i = value == null ? -1 : VALUES.indexOf(value);
        return i > 0 ? TAGS[i] : null;
    }

    /** 这种语言自己的写法；跟随系统 / 认不出 → null。 */
    static String name(String value) {
        int i = value == null ? -1 : VALUES.indexOf(value);
        return i > 0 ? NAMES[i] : null;
    }

    /** 环境变量的写入口（:game 进程里是 Os.setenv，宿主单测是表）。 */
    interface Environment { void set(String key, String value); }

    /**
     * 起局：选了某种语言 → 设 S2A_SYSTEM_LANGUAGE = 枚举名，回交给宿主的标签；跟随系统 / 认不出 → 什么都不设，回 null。
     */
    static String launch(String value, Environment environment) {
        String tag = tag(value);
        if (tag == null) return null;
        environment.set(ENV, value);
        return tag;
    }

    /**
     * 语言标签 → 宿主会落成的语言（照抄服务层 services/S2A.Services/SystemLocale.cs Map）；认不出 → null。
     * 只用来算「跟随系统」时宿主用哪种：安卓按配置传的是手机第一个系统语言的标签，认不出时宿主用美式英语（AndroidGameRuntime）。
     */
    static String fromTag(String tag) {
        if (tag == null || tag.isEmpty()) return null;
        String[] p = tag.replace('_', '-').toLowerCase(Locale.ROOT).split("-", -1);   // -1：同 C# Split，结尾的空段也算一段
        List<String> rest = Arrays.asList(p).subList(1, p.length);
        switch (p[0]) {
            case "zh":
                if (rest.contains("hant")) return "TraditionalChinese";
                if (rest.contains("hans")) return "SimplifiedChinese";
                return rest.contains("tw") || rest.contains("hk") || rest.contains("mo") ? "TraditionalChinese" : "SimplifiedChinese";
            case "ja": return "Japanese";
            case "ko": return "Korean";
            case "en":
                for (String r : new String[] {"gb", "au", "nz", "ie", "in", "za"}) if (rest.contains(r)) return "BritishEnglish";
                return "AmericanEnglish";
            case "fr": return rest.contains("ca") ? "CanadianFrench" : "French";
            case "es": return p.length == 1 || rest.contains("es") ? "Spanish" : "LatinAmericanSpanish";
            case "pt": return rest.contains("br") ? "BrazilianPortuguese" : "Portuguese";
            case "de": return "German";
            case "it": return "Italian";
            case "nl": return "Dutch";
            case "ru": return "Russian";
            case "pl": return "Polish";
            case "th": return "Thai";
            default: return null;
        }
    }

    /** control.nacp 原文 → 这款支持的语言（NACP 位序）；读不到 / 标志为 0 / 合成件 → 空表（不知道）。同 community.py nacp_languages。 */
    static List<String> supported(byte[] nacp) {
        List<String> out = new ArrayList<>();
        if (nacp == null || nacp.length < 0x3030 || (nacp.length > 0x3060 && nacp[0x3060] == '?')) return out;
        int flag = (nacp[0x302C] & 0xff) | (nacp[0x302D] & 0xff) << 8 | (nacp[0x302E] & 0xff) << 16 | (nacp[0x302F] & 0xff) << 24;
        for (int i = 0; i < NACP.size(); i++) if ((flag >>> i & 1) != 0) out.add(NACP.get(i));
        return out;
    }

    /** 下拉列哪些：跟随系统 + 这款支持的；不知道支持什么就全列；已选的这款不支持也留着（同 iOS game_options.m / app_settings.m）。 */
    static List<String> choices(List<String> supported, String current) {
        List<String> out = new ArrayList<>();
        for (int i = 0; i < VALUES.size(); i++) {
            String v = VALUES.get(i);
            if (i == 0 || supported.isEmpty() || supported.contains(v) || v.equals(current)) out.add(v);
        }
        return out;
    }

    /** 起局想要的语言：选了的那种；跟随系统 = 手机第一个系统语言的标签映射出的那种，认不出 = 美式英语（同宿主）。 */
    static String wanted(String value, String systemTag) {
        String v = normalize(value);
        if (!SYSTEM.equals(v)) return v;
        String mapped = fromTag(systemTag);
        return mapped != null ? mapped : "AmericanEnglish";
    }

    /** 起局实际用的语言：想要的 → 美式 / 英式英语 → 支持表第一项；不知道支持表就是想要的（同 community.py effective_language）。 */
    static String effective(String want, List<String> supported) {
        if (supported.isEmpty()) return want;
        for (String l : new String[] {want, "AmericanEnglish", "BritishEnglish"}) if (supported.contains(l)) return l;
        return supported.get(0);
    }

    /** 「这款不支持 X，起局用 Y」那一行要不要显示：要 → {X, Y}（枚举名），不要 → null（同 iOS s2a_ios_game_language_note_with）。 */
    static String[] fallback(String value, String systemTag, List<String> supported) {
        if (supported.isEmpty()) return null;
        String want = wanted(value, systemTag), got = effective(want, supported);
        return got.equals(want) ? null : new String[] {want, got};
    }
}
