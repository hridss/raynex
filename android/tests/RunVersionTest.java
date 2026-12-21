package com.hrids.android;

import java.util.Arrays;

/** RunVersion：出包版本 / 运行版本两行的原文（期望照 iOS runtime/src/launchctx.c s2a_version_lines 的格式手写，不跑被测实现算）。 */
public final class RunVersionTest {
    private static int failures, checks;

    private static void expect(String what, String[] got, String packed, String run) {
        checks++;
        if (!packed.equals(got[0]) || !run.equals(got[1])) {
            failures++;
            System.out.println("FAIL: " + what + "\n  期望 " + packed + " / " + run + "\n  实测 " + Arrays.toString(got));
        }
    }

    public static void main(String[] args) {
        expect("记了、同一构建（运行侧整串只比前 9 位）", RunVersion.lines("v0.6.13", "5bcee33ab", "v0.6.13", "5bcee33abcdef0123"),
            "出包版本：v0.6.13（构建 5bcee33ab）", "运行版本：v0.6.13（构建 5bcee33ab）");
        expect("记了、构建不同", RunVersion.lines("v0.6.12", "abc123456", "v0.6.13", "def456789"),
            "出包版本：v0.6.12（构建 abc123456）", "运行版本：v0.6.13（构建 def456789），与出包版本不同");
        expect("没记（旧启动器出的包）", RunVersion.lines(null, null, "v0.6.13", "def456789"),
            "出包版本：未记（出这款程序包的启动器早于记出包版本的那一版）", "运行版本：v0.6.13（构建 def456789）");
        expect("空串同没记", RunVersion.lines("", "", "v0.6.13", "def456789"),
            "出包版本：未记（出这款程序包的启动器早于记出包版本的那一版）", "运行版本：v0.6.13（构建 def456789）");
        expect("运行版本取不到：写 ?、不比", RunVersion.lines("v0.6.12", "abc123456", "", ""),
            "出包版本：v0.6.12（构建 abc123456）", "运行版本：?（构建 ?）");
        expect("只记了构建号", RunVersion.lines(null, "abc123456", "v0.6.13", "abc123456"),
            "出包版本：?（构建 abc123456）", "运行版本：v0.6.13（构建 abc123456）");
        expect("只记了版本字：没构建号不比", RunVersion.lines("v0.6.12", null, "v0.6.13", "def456789"),
            "出包版本：v0.6.12（构建 ?）", "运行版本：v0.6.13（构建 def456789）");
        expect("清单记 7 位：按 7 位比前缀", RunVersion.lines("v0.6.13", "abc1234", "v0.6.13", "abc1234ff"),
            "出包版本：v0.6.13（构建 abc1234）", "运行版本：v0.6.13（构建 abc1234ff）");
        expect("运行侧比清单短：算不同", RunVersion.lines("v0.6.13", "abc123456", "v0.6.13", "abc12"),
            "出包版本：v0.6.13（构建 abc123456）", "运行版本：v0.6.13（构建 abc12），与出包版本不同");
        System.out.println("RunVersion: " + checks + " checks, " + failures + " failures");
        if (failures != 0) System.exit(1);
    }
}
