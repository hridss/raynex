// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.AtomicMoveNotSupportedException;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.NoSuchFileException;
import java.nio.file.StandardCopyOption;
import java.util.Locale;
import java.util.regex.Pattern;

/**
 * 游戏音量（同 iOS #1186，按款 0–100，只压游戏自己的声音、不动系统音量）：取值与存取，不碰 Android 接口（宿主单测直接跑）。
 * <ul>
 * <li>值在私有目录 game_volume/&lt;程序号&gt;，一个十进制数；没有这个文件 = 100（同 iOS 没设过 S2AGameVolume）。
 *     游戏库（主进程）和局内菜单（:game 进程）都改它，所以不用 SharedPreferences（偏好不跨进程刷新），每次现读这个文件。</li>
 * <li>起局：不是 100 才设 S2A_AUDIO_VOLUME（同 ios/settings.m）；局中改走 S2A_AudioSetVolume，当场生效。
 *     两样都进共用的 runtime/src/game_volume.c，安卓输出层 AAudioHardwareDeviceSession 每次写环前乘它。</li>
 * <li>局内一行五档（同 ios/vpad.m）：静音 / 25 / 50 / 75 / 100；游戏库是 0–100 滑条（同 iOS 游戏设置）。</li>
 * </ul>
 */
final class GameVolume {
    static final int FULL = 100;
    static final int[] STEPS = {0, 25, 50, 75, 100};
    static final String ENV = "S2A_AUDIO_VOLUME";
    static final String DIR = "game_volume";
    private static final Pattern TITLE_ID = Pattern.compile("[0-9A-Fa-f]{16}");

    private GameVolume() {}

    static int clamp(int percent) {
        return Math.max(0, Math.min(FULL, percent));
    }

    /** 文件里的数：读不出来（空、不是数）当没设过 = 100；超范围截到 0–100。 */
    static int parse(String text) {
        if (text == null) return FULL;
        String t = text.trim();
        if (t.isEmpty() || t.length() > 9 || !t.matches("-?[0-9]+")) return FULL;
        return clamp(Integer.parseInt(t));
    }

    /** 这款的值放在哪；程序号不是 16 位十六进制 → null（不存、按 100）。 */
    static File file(File privateRoot, String titleId) {
        if (privateRoot == null || titleId == null || !TITLE_ID.matcher(titleId).matches()) return null;
        return new File(new File(privateRoot, DIR), titleId.toUpperCase(Locale.ROOT));
    }

    static int read(File privateRoot, String titleId) {
        File f = file(privateRoot, titleId);
        if (f == null) return FULL;
        try {
            if (!Files.isRegularFile(f.toPath(), LinkOption.NOFOLLOW_LINKS)) return FULL;
            return parse(new String(Files.readAllBytes(f.toPath()), StandardCharsets.US_ASCII));
        } catch (IOException e) {
            return FULL;
        }
    }

    /** 存这款的值；100 删文件（回到没设过）。先写临时文件再换名，另一进程不会读到半份。 */
    static void write(File privateRoot, String titleId, int percent) throws IOException {
        File f = file(privateRoot, titleId);
        if (f == null) throw new IOException("bad title id: " + titleId);
        int v = clamp(percent);
        if (v == FULL) {
            try {
                Files.deleteIfExists(f.toPath());
            } catch (NoSuchFileException ignored) {
                // 已经没有
            }
            return;
        }
        Files.createDirectories(f.getParentFile().toPath());
        File tmp = new File(f.getParentFile(), "." + f.getName() + ".tmp");
        Files.write(tmp.toPath(), (v + "\n").getBytes(StandardCharsets.US_ASCII));
        try {
            Files.move(tmp.toPath(), f.toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE);
        } catch (AtomicMoveNotSupportedException e) {
            Files.move(tmp.toPath(), f.toPath(), StandardCopyOption.REPLACE_EXISTING);
        }
    }

    /** 起局交给宿主的 S2A_AUDIO_VOLUME：100 不设（null），同 ios/settings.m。 */
    static String launch(int percent) {
        int v = clamp(percent);
        return v == FULL ? null : Integer.toString(v);
    }

    /** 局内五档里选中哪一档；值不在五档上（游戏库滑条调出来的）→ -1，五档都不勾。 */
    static int stepIndex(int percent) {
        for (int i = 0; i < STEPS.length; i++) if (STEPS[i] == percent) return i;
        return -1;
    }
}
