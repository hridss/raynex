package com.hrids.android;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;

/**
 * 游戏库界面看「放这里导入」用的 ImportFolder（宿主 JDK 真跑，期望都按约定手写）：
 *   ① 给玩家看的位置：存储根下写相对路径 Android/media/&lt;包名&gt;/放这里导入；media 拿不到按包名写约定位置；不在存储根下给绝对路径
 *   ② 文件名里的游戏名：去掉 .s2arm / .img（不分大小写），别的原样
 *   ③ 用 S2Arm 打开落进去的文件名：与 TwoFileImport.receive 真落下的名字逐个相同（过场按它认结论）
 */
public final class ImportFolderTest {
    private static int failures, checks;

    private static void check(boolean ok, String what) {
        checks++;
        System.out.println((ok ? "✓ " : "✗ ") + what);
        if (!ok) failures++;
    }

    private static void eq(Object got, Object want, String what) { check(want == null ? got == null : want.equals(got), what + "：" + got); }

    public static void main(String[] args) throws IOException {
        Path tmp = Files.createTempDirectory("s2a-import-folder");
        // ①
        File root = new File("/storage/emulated/0"), media = new File(root, "Android/media/com.hrids.android");
        eq(ImportFolder.shown(media, root, "com.hrids.android"), "Android/media/com.hrids.android/放这里导入", "位置：存储根下写相对路径");
        eq(ImportFolder.shown(null, root, "com.hrids.android"), "Android/media/com.hrids.android/放这里导入", "位置：media 拿不到按包名写约定位置");
        eq(ImportFolder.shown(new File("/storage/ABCD-1234/Android/media/x"), root, "x"), "/storage/ABCD-1234/Android/media/x/放这里导入",
            "位置：不在存储根下（SD 卡）给绝对路径");
        // ②
        eq(ImportFolder.gameName("塞外.s2arm"), "塞外", "游戏名：去掉 .s2arm");
        eq(ImportFolder.gameName("Game One.IMG"), "Game One", "游戏名：去掉 .img 不分大小写");
        eq(ImportFolder.gameName("notes.txt"), "notes.txt", "游戏名：别的扩展名原样");
        eq(ImportFolder.gameName(".s2arm"), ".s2arm", "游戏名：只有扩展名时原样");
        // ③ 与 TwoFileImport.receive 真落下的名字比
        File opened = tmp.resolve("opened-media").toFile();
        for (String name : new String[] {"Game.s2arm", "Game.S2ARM", "Game", "dir/sub/Game.s2arm", ".hidden.s2arm", "", null, "a\u0000b.s2arm"}) {
            File got = TwoFileImport.receive(opened, name, new ByteArrayInputStream(new byte[] {1}));
            eq(ImportFolder.openedFile(name), got.getName(), "打开的文件名同 receive（" + name + "）");
            got.delete();
        }
        System.out.println((failures == 0 ? "PASS" : "FAIL") + " ImportFolderTest: " + checks + " checks, " + failures + " failed");
        if (failures != 0) System.exit(1);
    }
}
