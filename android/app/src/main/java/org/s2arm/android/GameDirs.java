// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package org.s2arm.android;

import android.content.Context;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.Environment;
import android.provider.DocumentsContract;

import java.io.File;
import java.util.ArrayList;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Set;

/**
 * 玩家在设置里指定的「游戏目录」（同 iOS 壳的「游戏来源」）：可加多个文件夹，App 启动 / 回前台 / 点刷新时
 * 扫其中的 &lt;名字&gt;.s2arm + &lt;名字&gt;.img 两件套原地导入（.img 不挪、文件不删）。
 *
 * 目录用 SAF 树 URI 存（{@link #add}），带持久化读权限；真实路径经 {@link GameDirPath} 折算（只认本机存储 / SD 卡）。
 * 导入成功按 .s2arm + .img 的大小与修改时间记在偏好里（{@link #isImported}），文件没变就不再重导；
 * 换了任意一件就重新导入。玩家在设置里移除目录只删记录、不碰文件。
 */
final class GameDirs {
    private static final String PREFS = "game_dirs", URIS = "uris", IMPORTED = "imported:";

    /** 一个已添加的目录；path 为 null = 这个 URI 认不出成路径（界面让玩家换一个）。 */
    static final class Dir {
        final String uri, name;
        final File path;
        Dir(String uri, String name, File path) { this.uri = uri; this.name = name; this.path = path; }
        boolean readable() { return path != null && path.isDirectory() && path.canRead(); }
    }

    private GameDirs() { }

    private static SharedPreferences prefs(Context context) { return context.getSharedPreferences(PREFS, Context.MODE_PRIVATE); }

    /** 已添加且权限还在的目录（权限被玩家收回的条目直接清掉）。 */
    static List<Dir> list(Context context) {
        SharedPreferences prefs = prefs(context);
        Set<String> stored = prefs.getStringSet(URIS, Set.of());
        List<Dir> out = new ArrayList<>();
        List<String> stale = new ArrayList<>();
        for (String value : stored) {
            Uri uri = Uri.parse(value);
            if (!context.getContentResolver().getPersistedUriPermissions().stream()
                    .anyMatch(p -> p.isReadPermission() && p.getUri().equals(uri))) {
                stale.add(value);
                continue;
            }
            String docId;
            try { docId = DocumentsContract.getTreeDocumentId(uri); }
            catch (RuntimeException notATree) { docId = null; }
            File path = GameDirPath.resolve(docId, Environment.getExternalStorageDirectory(), new File("/storage"));
            out.add(new Dir(value, GameDirPath.name(docId), path));
        }
        if (!stale.isEmpty()) {
            Set<String> keep = new LinkedHashSet<>(stored);
            keep.removeAll(stale);
            prefs.edit().putStringSet(URIS, keep).apply();
        }
        return out;
    }

    /** 添加一个目录：拿持久化读权限、折算成路径；认不出的 URI 不存（回 false）。 */
    static boolean add(Context context, Uri tree) {
        String docId;
        try { docId = DocumentsContract.getTreeDocumentId(tree); }
        catch (RuntimeException notATree) { return false; }
        File path = GameDirPath.resolve(docId, Environment.getExternalStorageDirectory(), new File("/storage"));
        if (path == null) return false;
        try {
            context.getContentResolver().takePersistableUriPermission(tree, android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (SecurityException revoked) {
            return false;   // 选择器没给持久权限：当这次没选
        }
        Set<String> uris = new LinkedHashSet<>(prefs(context).getStringSet(URIS, Set.of()));
        uris.add(tree.toString());
        prefs(context).edit().putStringSet(URIS, uris).apply();
        return true;
    }

    /** 移除目录：只删记录与持久权限，不碰文件、不卸载已导入的游戏。 */
    static void remove(Context context, Dir dir) {
        Set<String> uris = new LinkedHashSet<>(prefs(context).getStringSet(URIS, Set.of()));
        if (!uris.remove(dir.uri)) return;
        prefs(context).edit().putStringSet(URIS, uris).apply();
        try {
            context.getContentResolver().releasePersistableUriPermission(Uri.parse(dir.uri), android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (SecurityException alreadyReleased) { /* 玩家在系统里先收回了：没有可释放的 */ }
    }

    /** 配置目录顶层文件的样子（名字 / 大小 / 修改时间），前台轮询拿它和上次比；没有目录回空串。只列目录，不读文件内容。 */
    static String signature(Context context) {
        StringBuilder out = new StringBuilder();
        for (Dir dir : list(context)) {
            out.append(dir.uri).append('|');
            if (dir.path == null || !dir.path.isDirectory()) { out.append("-\n"); continue; }
            File[] files = dir.path.listFiles(f -> !f.getName().startsWith("."));
            if (files == null) { out.append("?\n"); continue; }
            java.util.Arrays.sort(files);
            for (File file : files)
                out.append(file.getName()).append(':').append(file.length()).append(':').append(file.lastModified()).append(';');
            out.append('\n');
        }
        return out.toString();
    }

    /** 这一对导入过而且两个文件都没变（大小 / 修改时间）：不再重导。 */
    static boolean isImported(Context context, File pack, File img) {
        String was = prefs(context).getString(IMPORTED + pack.getAbsolutePath(), null);
        return was != null && was.equals(stamp(pack, img));
    }

    /** 记下这一对已导入；文件换了任意一件，戳就变，下次扫描照常重导。 */
    static void rememberImported(Context context, File pack, File img) {
        prefs(context).edit().putString(IMPORTED + pack.getAbsolutePath(), stamp(pack, img)).apply();
    }

    private static String stamp(File pack, File img) {
        return pack.length() + ":" + pack.lastModified() + ":" + (img == null ? "-" : img.length() + ":" + img.lastModified());
    }
}
