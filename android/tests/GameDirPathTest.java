// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package org.s2arm.android;

import java.io.File;

/** GameDirPath：SAF 文档 ID → 真实路径 / 目录名（宿主 JDK 直接跑，不碰安卓类型）。 */
public final class GameDirPathTest {
    private static int checks;
    private static void eq(Object got, Object want, String what) {
        checks++;
        if (want == null ? got != null : !want.equals(got)) throw new AssertionError(what + ": got " + got + " want " + want);
    }

    public static void main(String[] args) throws Exception {
        File base = java.nio.file.Files.createTempDirectory("s2a-game-dir-path").toFile();
        File primary = new File(base, "primary"), storage = new File(base, "storage");
        // 主存储：primary:相对路径；根目录 primary: 就是卷根
        eq(GameDirPath.resolve("primary:Games/MyGames", primary, storage), new File(primary, "Games/MyGames"), "primary subfolder");
        eq(GameDirPath.resolve("primary:", primary, storage), primary, "primary root");
        // SD 卡：卷号:相对路径
        eq(GameDirPath.resolve("1A2B-3C4D:Games", primary, storage), new File(new File(storage, "1A2B-3C4D"), "Games"), "sdcard subfolder");
        // 认不出的提供方 / 逻辑目录
        eq(GameDirPath.resolve("home:Documents", primary, storage), null, "home volume is not a real root");
        eq(GameDirPath.resolve("downloads:Downloads", primary, storage), null, "downloads volume is not a real root");
        eq(GameDirPath.resolve("no-colon", primary, storage), null, "no volume");
        eq(GameDirPath.resolve(null, primary, storage), null, "null id");
        eq(GameDirPath.resolve(":x", primary, storage), null, "empty volume");
        eq(GameDirPath.resolve("primary:a/../../../etc", primary, storage), null, "path traversal refused");
        // 名字：最后一段；根目录回卷名
        eq(GameDirPath.name("primary:Games/MyGames"), "MyGames", "name of subfolder");
        eq(GameDirPath.name("primary:"), "primary", "name of root");
        eq(GameDirPath.name("1A2B-3C4D:Games"), "Games", "name of sdcard folder");
        System.out.println("PASS GameDirPath: " + checks + " checks");
    }
}
