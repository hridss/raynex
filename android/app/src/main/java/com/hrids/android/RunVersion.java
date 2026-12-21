package com.hrids.android;

/**
 * 出包版本 / 运行版本两行（12-03，与 iOS 同口径：runtime/src/launchctx.c s2a_version_lines 原文）。起局日志第一屏两行对照，
 * 诊断卡头（private-tools ops/diag_card.py）认成对的「出包版本：」与「运行版本：…（构建 …）」。
 * 安卓没有「程序在 App 包里」那一档：每款都有资源包，出包版本只看它的 game-build-artifact.json 记没记。
 * 纯逻辑、不依赖 Android；宿主单测 android/tests/RunVersionTest.java。
 */
final class RunVersion {
    private RunVersion() {}

    /**
     * packedVersion / packedBuild：资源包 artifact 的 packed_by_version / packed_by_build（null 或空 = 没记）；
     * runVersion / runBuild：本 APK 的 BuildConfig.S2A_DISPLAY_VERSION / S2A_COMMIT（空 = 取不到，写 ?）。回 {出包行, 运行行}。
     */
    static String[] lines(String packedVersion, String packedBuild, String runVersion, String runBuild) {
        boolean pv = present(packedVersion), pb = present(packedBuild);
        String packed = pv || pb
            ? "出包版本：" + (pv ? packedVersion : "?") + "（构建 " + (pb ? packedBuild : "?") + "）"
            : "出包版本：未记（出这款程序包的启动器早于记出包版本的那一版）";
        String rb = present(runBuild) ? runBuild : "?";
        // 构建号比前 9 位（清单记 9 位）；两边都读到才比，同 launchctx.c
        int n = pb ? Math.min(packedBuild.length(), 9) : 0;
        boolean differ = pb && present(runBuild) && !runBuild.regionMatches(0, packedBuild, 0, n);
        String run = "运行版本：" + (present(runVersion) ? runVersion : "?") + "（构建 " + (rb.length() > 9 ? rb.substring(0, 9) : rb) + "）"
            + (differ ? "，与出包版本不同" : "");
        return new String[] {packed, run};
    }

    private static boolean present(String s) { return s != null && !s.isEmpty(); }
}
