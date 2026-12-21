// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.DirectoryStream;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.Locale;
import java.util.Map;
import java.util.UUID;

/**
 * 游戏库「导出当前存档…」/「导出恢复前备份…」（#528 第 12 项，导出那一半；导入是 #1832 的 SaveImport）。
 * 只用共用存档服务已有的操作（services/S2A.Services/SaveTransfer*.cs），口径同 iOS ios/save_transfer.m：
 * <ul>
 * <li>当前存档：先 status，没有存档就不导（save_none）；有就 export 到 App 缓存 save-exports/&lt;titleId&gt;-&lt;UUID&gt;.s2asave，
 *     再由游戏库交给系统「保存到文件」，拷完删掉这份临时副本。每次导出前先清上次留下的临时副本，删不掉不挡这次（同 iOS clearExport）。</li>
 * <li>恢复前备份：status 的 previousBackup（服务在恢复前写的 before-restore.s2asave，在 App 私有目录里），直接交给系统拷出去，不复制、不删。
 *     路径只认本 App 私有目录里、名为 before-restore.s2asave 的普通文件，别的一律当服务返回不对（save_bridge）。</li>
 * </ul>
 * 调服务的是调用方给的 {@link Service}（生产里是 SaveImport.withService）。游戏在跑时也能导（维护方 #528 定）：
 * 这一款的游戏在 :game 进程里跑（锁在那个进程手里）时库页不拿锁，请求带 hostRunning=true（{@link #whileGameRuns}），
 * 服务只放只读的操作、不跑会换存档的 Recover；导出的是最近一次存盘的存档，库页如实说明。导出前后服务各算一次存档指纹，赶上游戏存盘报 save_changed：
 * 隔 1 秒重试，共 3 次，还不行就报 save_changed（库页提示「游戏正在存盘，请稍后再导出」）。
 * 不依赖 Android，宿主单测 SaveExportTest 直接测；按钮、系统文件选择器、提示由 LibraryActivity 做。
 */
final class SaveExport {
    /** 一款游戏的共用存档服务：operation + 追加的 JSON 字段（以逗号开头），回服务的 result；服务的错以 {@link Failure}（带服务的错码）抛出。 */
    interface Service { Map<String, Object> call(String operation, String fields) throws IOException; }

    interface Sleeper { void sleep(long ms) throws InterruptedException; }

    /** 包一层：每个请求都带 hostRunning=true（游戏在 :game 进程里跑，库页进程自己的宿主没在跑，服务靠这一项只放只读操作）。 */
    static Service whileGameRuns(Service service) {
        return (operation, fields) -> service.call(operation, fields + ",\"hostRunning\":true");
    }

    static final class Failure extends IOException {
        final String code;
        Failure(String code, String message) { super(message); this.code = code; }
        Failure(String code, String message, Throwable cause) { super(message, cause); this.code = code; }
    }

    static final class Result {
        final Path archive;        // 交给系统拷出去的那份
        final String suggestedName; // 系统文件选择器里预填的文件名
        final long files;          // 存档文件数；恢复前备份不知道，-1
        final boolean temporary;   // true = 缓存里的临时副本，拷完删
        Result(Path archive, String suggestedName, long files, boolean temporary) {
            this.archive = archive; this.suggestedName = suggestedName; this.files = files; this.temporary = temporary;
        }
    }

    static final String DIR = "save-exports", BACKUP = "before-restore.s2asave";
    static final int TRIES = 3;          // save_changed（赶上游戏存盘）时一共试几次
    static final long RETRY_MS = 1000;   // 两次之间隔多久
    private final Path dir, privateRoot;
    private final Sleeper sleeper;

    SaveExport(Path cacheDir, Path privateRoot) { this(cacheDir, privateRoot, Thread::sleep); }
    SaveExport(Path cacheDir, Path privateRoot, Sleeper sleeper) { this.dir = cacheDir.resolve(DIR); this.privateRoot = privateRoot; this.sleeper = sleeper; }

    /** 导出当前存档到缓存里的临时副本。没有存档：save_none；建不了导出目录：save_export_dir；save_changed 重试见类注释；服务别的错原样往上抛。 */
    Result current(String title, Service service) throws IOException {
        Map<String, Object> status = service.call("status", "");
        if (!Boolean.TRUE.equals(status.get("hasSave"))) throw new Failure("save_none", "This game has no save to export yet.");
        clearLeftovers();
        try {
            Files.createDirectories(dir);
        } catch (IOException error) {
            throw new Failure("save_export_dir", "Could not create the export folder.");
        }
        Path out = dir.resolve(title + "-" + UUID.randomUUID() + ".s2asave");
        try {
            Map<String, Object> result = null;
            for (int attempt = 1; result == null; attempt++) {
                try {
                    result = service.call("export", ",\"path\":" + quote(out.toString()));
                } catch (Failure changed) {
                    // 服务先写 <路径>.<GUID>.partial、核过指纹才挪到路径上，报错时 partial 已删、路径上没有东西，重试直接再导
                    if (!"save_changed".equals(changed.code) || attempt >= TRIES) throw changed;
                    try {
                        sleeper.sleep(RETRY_MS);
                    } catch (InterruptedException interrupted) {
                        Thread.currentThread().interrupt();
                        throw changed;
                    }
                }
            }
            // 服务按真实路径回（App 进程里 /data/user/0 是指向 /data/data 的链接，服务逐级解开），所以比解开链接后的路径
            if (!(result.get("outputPath") instanceof String written) || !(result.get("fileCount") instanceof Long files) || files < 0
                    || !Files.isRegularFile(out, LinkOption.NOFOLLOW_LINKS) || !out.toRealPath().toString().equals(written) && !out.toString().equals(written))
                throw new Failure("save_bridge", "The save service returned an invalid export.");
            return new Result(out, title + ".s2asave", files, true);
        } catch (IOException | RuntimeException error) {
            deleteQuietly(out);   // 不留半截副本
            throw error;
        }
    }

    /** 恢复前备份（服务 status 的 previousBackup）。没有：save_no_backup；路径不在本 App 私有目录里或不是那个文件：save_bridge。 */
    Result backup(String title, Service service) throws IOException {
        Map<String, Object> status = service.call("status", "");
        if (!(status.get("previousBackup") instanceof String backup) || backup.isEmpty())
            throw new Failure("save_no_backup", "This game has no pre-restore backup.");
        Path path = Paths.get(backup);
        Path root = privateRoot.toRealPath();
        if (!path.isAbsolute() || Files.isSymbolicLink(path) || !Files.isRegularFile(path, LinkOption.NOFOLLOW_LINKS)
                || !BACKUP.equals(String.valueOf(path.getFileName())) || !path.toRealPath().startsWith(root))
            throw new Failure("save_bridge", "The save service returned an invalid backup path.");
        return new Result(path.toRealPath(), title + "-" + BACKUP, -1, false);
    }

    /** 把导出的这份拷进玩家在系统文件选择器里建的文件。 */
    static void copyTo(Path archive, OutputStream out) throws IOException {
        try (InputStream in = Files.newInputStream(archive, LinkOption.NOFOLLOW_LINKS)) {
            Streams.transferTo(in, out);
        }
        out.flush();
    }

    /** 拷完 / 取消之后：临时副本删掉，恢复前备份不动。 */
    static void discard(Result result) {
        if (result != null && result.temporary) deleteQuietly(result.archive);
    }

    /** 上次导出留下的临时副本和服务没收尾的 .partial（拷到一半 / 导到一半 App 被杀等）：删不掉不挡这次。 */
    void clearLeftovers() {
        if (!Files.isDirectory(dir, LinkOption.NOFOLLOW_LINKS)) return;
        try (DirectoryStream<Path> old = Files.newDirectoryStream(dir, "*.{s2asave,partial}")) {
            for (Path path : old) deleteQuietly(path);
        } catch (IOException ignored) {
            // 同 iOS：清不掉只是多占一点缓存，这次照常导
        }
    }

    /** JSON 字符串（规则同 BootSpec.quote：引号、反斜杠转义，控制字符写 \\uXXXX）；不依赖 BootSpec，宿主单测不用连 BootContract。 */
    static String quote(String s) {
        StringBuilder q = new StringBuilder("\"");
        for (char c : s.toCharArray()) {
            if (c == '"' || c == '\\') q.append('\\').append(c);
            else if (c < 0x20) q.append(String.format(Locale.ROOT, "\\u%04x", (int) c));
            else q.append(c);
        }
        return q.append('"').toString();
    }

    private static void deleteQuietly(Path path) {
        try {
            Files.deleteIfExists(path);
        } catch (IOException ignored) {
            // 下次 clearLeftovers 再清
        }
    }
}
