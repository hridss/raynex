// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import java.io.BufferedReader;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * 游戏库导出存档（SaveExport，#528 第 12 项）的宿主回归：假的共用存档服务记下每次调用，期望按 iOS ios/save_transfer.m 的口径手写：
 * - 当前存档：先 status；没有存档 → save_none、不调 export、不留文件；有 → export 到 save-exports/&lt;titleId&gt;-&lt;UUID&gt;.s2asave（路径按 JSON 转义），
 *   服务回的 outputPath 对不上 / fileCount 不对 / 没写出文件 → save_bridge 且删掉半截副本；服务报错原样往上抛、也不留副本；
 *   导出前清掉上次的临时副本；导出目录建不了 → save_export_dir。
 * - 恢复前备份：status 的 previousBackup 为空 → save_no_backup；不在 App 私有目录里 / 名字不对 / 是符号链接 → save_bridge；
 *   对的 → 直接交出去（不是临时副本，拷完不删）。
 * - 拷给玩家选的文件逐字节一致；临时副本拷完删、恢复前备份不删；上次留下的临时副本和服务没收尾的 .partial 导出前清掉。
 * - 游戏在跑时（维护方 #528 定，期望照那条决定手写）：whileGameRuns 让每个请求都带 hostRunning=true，不包就不带；
 *   export 报 save_changed 隔 1 秒重试、共 3 次（第 3 次成功就成功；3 次都报 → save_changed、不留文件、最后一次之后不再等），
 *   别的错不重试；等的时候被打断 → save_changed 并保留打断标记。
 * - 存储锁（GameStorage.acquireUnlessRunning）：本进程拿着（在装 / 在清）→ Busy；另一个进程拿着（这一款的游戏在 :game 里跑）→ null，
 *   导出不拿锁；那个进程退出后照常拿到锁。另一个进程是本测试用 --hold 起的子 JVM。
 * - 文案：export_save* 前八条中英逐字等于 iOS 的 save.*；「游戏正在存盘，请稍后再导出。」「游戏正在运行：导出的是最近一次存盘的存档。」照维护方原话。
 * 参数：res 目录、ios/l10n 目录（或 --hold 私有目录 程序号：子进程拿着这一款的锁，读到标准输入关闭才放）。
 */
public final class SaveExportTest {
    private static int checks;
    private static void eq(Object got, Object want, String what) { checks++; if (!want.equals(got)) throw new AssertionError(what + ": got " + got + " want " + want); }
    private static void demand(boolean ok, String what) { checks++; if (!ok) throw new AssertionError(what); }

    /**
     * 假服务：status 回给定内容，export 按 mode 写文件 / 回错值 / 报错。同真服务（SaveTransferArchive.WriteArchive）：路径上已有东西报 save_exists；
     * 报 save_changed 时写的是 .partial、已删，路径上不留东西。
     */
    static final class FakeService implements SaveExport.Service {
        final List<String> calls = new ArrayList<>();
        Map<String, Object> status = new HashMap<>();
        String exportMode = "ok";   // ok / wrongPath / noFile / badCount / fail / space
        int changedTimes;           // 前几次 export 报 save_changed；-1 一直报
        int exports;
        public Map<String, Object> call(String operation, String fields) throws IOException {
            calls.add(operation + fields);
            if (operation.equals("status")) return status;
            if (!operation.equals("export")) throw new AssertionError("unexpected operation " + operation);
            Matcher m = Pattern.compile("^,\"path\":\"((?:[^\"\\\\]|\\\\.)*)\"(?:,\"hostRunning\":true)?$").matcher(fields);
            if (!m.find()) throw new AssertionError("export fields " + fields);
            String path = m.group(1).replace("\\\\", "\\").replace("\\\"", "\"");
            if (Files.exists(Path.of(path), LinkOption.NOFOLLOW_LINKS)) throw new SaveExport.Failure("save_exists", "A backup with the same name already exists.");
            exports++;
            if (changedTimes < 0 || exports <= changedTimes) throw new SaveExport.Failure("save_changed", "The save changed during the backup.");
            Map<String, Object> result = new HashMap<>();
            switch (exportMode) {
                case "fail" -> { Files.writeString(Path.of(path), "half"); throw new IOException("save_space: not enough space"); }
                case "space" -> throw new SaveExport.Failure("save_space", "Not enough storage on the device.");
                case "noFile" -> { result.put("outputPath", path); result.put("fileCount", 3L); }
                case "wrongPath" -> { Files.writeString(Path.of(path), "x"); result.put("outputPath", path + ".other"); result.put("fileCount", 3L); }
                case "real" -> { Files.writeString(Path.of(path), "x"); result.put("outputPath", Path.of(path).toRealPath().toString()); result.put("fileCount", 3L); }
                case "badCount" -> { Files.writeString(Path.of(path), "x"); result.put("outputPath", path); result.put("fileCount", -1L); }
                default -> { Files.write(Path.of(path), new byte[]{'S', '2', 'A', 0, 1, 2}); result.put("outputPath", path); result.put("fileCount", 3L); }
            }
            return result;
        }
    }

    private static String code(ThrowingRun run) {
        try { run.run(); return "none"; }
        catch (SaveExport.Failure f) { return f.code; }
        catch (IOException e) { return "io:" + e.getMessage(); }
    }
    interface ThrowingRun { void run() throws IOException; }

    private static String xml(Path res, String dir, String name) throws Exception {
        String s = new String(Files.readAllBytes(res.resolve(dir).resolve("strings.xml")), StandardCharsets.UTF_8);
        Matcher m = Pattern.compile("<string name=\"" + name + "\">([^<]*)</string>").matcher(s);
        if (!m.find()) throw new AssertionError(dir + " has no " + name);
        return m.group(1).replace("\\'", "'");
    }
    private static String ios(Path l10n, String lproj, String key) throws Exception {
        String s = new String(Files.readAllBytes(l10n.resolve(lproj).resolve("RaynexHost.strings")), StandardCharsets.UTF_8);
        Matcher m = Pattern.compile("\"" + Pattern.quote(key) + "\"\\s*=\\s*\"((?:[^\"\\\\]|\\\\.)*)\";").matcher(s);
        if (!m.find()) throw new AssertionError(lproj + " has no " + key);
        return m.group(1).replace("\\\"", "\"");
    }
    private static long count(Path dir) throws IOException {
        if (!Files.isDirectory(dir)) return 0;
        try (var s = Files.list(dir)) { return s.count(); }
    }

    /** 子进程：拿着这一款的存储锁（同游戏的 :game 进程），说一声 held，读到标准输入关闭才放。 */
    private static void hold(String privateRoot, String title) throws IOException {
        try (GameStorage lease = GameStorage.acquire(new File(privateRoot), title)) {
            System.out.println("held");
            System.out.flush();
            while (System.in.read() >= 0) { }
        }
    }

    public static void main(String[] args) throws Exception {
        if (args.length == 3 && args[0].equals("--hold")) { hold(args[1], args[2]); return; }
        String title = "0100ABCD00010000";
        Path tmp = Files.createTempDirectory("s2a-save-export").toRealPath();
        Path cache = Files.createDirectories(tmp.resolve("cache")), root = Files.createDirectories(tmp.resolve("files"));
        Path exports = cache.resolve(SaveExport.DIR);
        SaveExport export = new SaveExport(cache, root);

        // 当前存档：没有存档
        FakeService none = new FakeService(); none.status.put("hasSave", false);
        eq(code(() -> export.current(title, none)), "save_none", "no save → save_none");
        eq(none.calls, List.of("status"), "no save → only status, no export");
        eq(count(exports), 0L, "no save → nothing written");

        // 真机：App 进程里 /data/user/0 是链接，真服务按解开链接后的路径回（SaveTransfer.Real）。缓存目录经链接给，照常导出；
        //   链接目录下回别的文件仍是 save_bridge
        {
            Path link = Files.createSymbolicLink(tmp.resolve("cache-link"), cache);
            SaveExport linked = new SaveExport(link, root);
            FakeService real = new FakeService(); real.status.put("hasSave", true); real.exportMode = "real";
            SaveExport.Result lr = linked.current(title, real);
            demand(Files.isRegularFile(lr.archive), "linked cache dir: export accepted");
            SaveExport.discard(lr);
            FakeService wrong = new FakeService(); wrong.status.put("hasSave", true); wrong.exportMode = "wrongPath";
            eq(code(() -> linked.current(title, wrong)), "save_bridge", "linked cache dir: another path still refused");
            eq(count(exports), 0L, "linked cache dir: nothing left");
        }

        // 当前存档：正常
        FakeService ok = new FakeService(); ok.status.put("hasSave", true);
        SaveExport.Result r = export.current(title, ok);
        eq(ok.calls.size(), 2, "status then export");
        demand(ok.calls.get(1).startsWith("export,\"path\":\"" + exports + "/" + title + "-"), "export path under save-exports/<title>-");
        demand(r.archive.getFileName().toString().matches(title + "-[0-9a-f-]{36}\\.s2asave"), "temporary name <title>-<UUID>.s2asave");
        eq(r.files, 3L, "file count from the service");
        demand(r.temporary, "current save export is a temporary copy");
        eq(r.suggestedName, title + ".s2asave", "picker suggests <title>.s2asave");

        // 拷给玩家选的文件、临时副本拷完删
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        SaveExport.copyTo(r.archive, out);
        demand(java.util.Arrays.equals(out.toByteArray(), new byte[]{'S', '2', 'A', 0, 1, 2}), "copy is byte-identical");
        SaveExport.discard(r);
        demand(!Files.exists(r.archive), "temporary copy deleted after the copy");

        // 导出前清掉上次的临时副本和服务没收尾的 .partial
        Files.writeString(exports.resolve(title + "-stale.s2asave"), "old");
        Files.writeString(exports.resolve(title + "-stale.s2asave.0123abcd.partial"), "half");
        SaveExport.Result again = export.current(title, ok);
        eq(count(exports), 1L, "leftover copy and service .partial from an earlier export cleared before the new one");
        SaveExport.discard(again);
        demand(ok.calls.stream().noneMatch(c -> c.contains("hostRunning")), "game not running: no hostRunning in any request");

        // 游戏在跑：每个请求都带 hostRunning=true
        FakeService live = new FakeService(); live.status.put("hasSave", true);
        SaveExport.Result lr = export.current(title, SaveExport.whileGameRuns(live));
        eq(live.calls.get(0), "status,\"hostRunning\":true", "game running: status carries hostRunning=true");
        demand(live.calls.get(1).startsWith("export,\"path\":\"") && live.calls.get(1).endsWith("\",\"hostRunning\":true"), "game running: export carries hostRunning=true");
        SaveExport.discard(lr);

        // 赶上游戏存盘（save_changed）：隔 1 秒重试，共 3 次
        eq(SaveExport.TRIES, 3, "3 tries in all");
        eq(SaveExport.RETRY_MS, 1000L, "1 s between tries");
        List<Long> slept = new ArrayList<>();
        SaveExport retrying = new SaveExport(cache, root, slept::add);
        FakeService twice = new FakeService(); twice.status.put("hasSave", true); twice.changedTimes = 2;
        SaveExport.Result third = retrying.current(title, twice);
        eq(twice.exports, 3, "save_changed twice → the third export succeeds");
        eq(slept, List.of(1000L, 1000L), "waits 1 s before each retry");
        demand(Files.isRegularFile(third.archive), "the third try's copy is there");
        SaveExport.discard(third);
        slept.clear();
        FakeService always = new FakeService(); always.status.put("hasSave", true); always.changedTimes = -1;
        eq(code(() -> retrying.current(title, always)), "save_changed", "still changing after 3 tries → save_changed");
        eq(always.exports, 3, "no fourth try");
        eq(slept, List.of(1000L, 1000L), "no wait after the last try");
        eq(count(exports), 0L, "gave up → nothing left");
        slept.clear();
        FakeService full = new FakeService(); full.status.put("hasSave", true); full.exportMode = "space";
        eq(code(() -> retrying.current(title, full)), "save_space", "other service errors pass through");
        eq(full.exports, 1, "other service errors are not retried");
        eq(slept, List.of(), "no wait for other errors");
        FakeService once = new FakeService(); once.status.put("hasSave", true); once.changedTimes = 1;
        SaveExport interrupted = new SaveExport(cache, root, ms -> { throw new InterruptedException(); });
        eq(code(() -> interrupted.current(title, once)), "save_changed", "interrupted while waiting → save_changed");
        demand(Thread.interrupted(), "interrupt flag kept");
        eq(once.exports, 1, "no retry after an interrupt");
        eq(count(exports), 0L, "interrupted → nothing left");

        // 服务回的结果不对 / 报错：都不留半截副本
        for (String mode : new String[]{"wrongPath", "noFile", "badCount"}) {
            FakeService bad = new FakeService(); bad.status.put("hasSave", true); bad.exportMode = mode;
            eq(code(() -> export.current(title, bad)), "save_bridge", mode + " → save_bridge");
            eq(count(exports), 0L, mode + " → no partial copy left");
        }
        FakeService failing = new FakeService(); failing.status.put("hasSave", true); failing.exportMode = "fail";
        eq(code(() -> export.current(title, failing)), "io:save_space: not enough space", "service error passes through");
        eq(count(exports), 0L, "service error → no partial copy left");

        // 导出目录建不了（同名的是个文件）
        Path blockedCache = Files.createDirectories(tmp.resolve("blocked"));
        Files.writeString(blockedCache.resolve(SaveExport.DIR), "not a folder");
        eq(code(() -> new SaveExport(blockedCache, root).current(title, ok)), "save_export_dir", "export folder blocked → save_export_dir");

        // 路径要按 JSON 转义（缓存目录名里带引号）
        Path quoted = Files.createDirectories(tmp.resolve("ca\"che"));
        FakeService q = new FakeService(); q.status.put("hasSave", true);
        SaveExport.Result qr = new SaveExport(quoted, root).current(title, q);
        demand(q.calls.get(1).contains("ca\\\"che"), "quote in the path is escaped in the request");
        demand(Files.isRegularFile(qr.archive), "export written through the escaped path");
        SaveExport.discard(qr);

        // 恢复前备份
        FakeService nob = new FakeService(); nob.status.put("previousBackup", "");
        eq(code(() -> export.backup(title, nob)), "save_no_backup", "empty previousBackup → save_no_backup");
        FakeService missing = new FakeService();
        eq(code(() -> export.backup(title, missing)), "save_no_backup", "no previousBackup field → save_no_backup");
        Path backups = Files.createDirectories(root.resolve("save-transfer/" + title + "/backups/20261130"));
        Path good = backups.resolve(SaveExport.BACKUP);
        Files.write(good, new byte[]{9, 8, 7});
        FakeService b = new FakeService(); b.status.put("previousBackup", good.toString());
        SaveExport.Result br = export.backup(title, b);
        eq(br.archive, good, "backup handed over as is");
        demand(!br.temporary, "backup is not a temporary copy");
        eq(br.suggestedName, title + "-before-restore.s2asave", "picker suggests <title>-before-restore.s2asave");
        SaveExport.discard(br);
        demand(Files.exists(good), "backup kept after the copy");
        Path outside = Files.createDirectories(tmp.resolve("elsewhere")).resolve(SaveExport.BACKUP);
        Files.write(outside, new byte[]{1});
        FakeService o = new FakeService(); o.status.put("previousBackup", outside.toString());
        eq(code(() -> export.backup(title, o)), "save_bridge", "backup outside the app's private folder → save_bridge");
        Path renamed = backups.resolve("other.s2asave"); Files.write(renamed, new byte[]{1});
        FakeService n = new FakeService(); n.status.put("previousBackup", renamed.toString());
        eq(code(() -> export.backup(title, n)), "save_bridge", "wrong backup file name → save_bridge");
        Path linkDir = Files.createDirectories(root.resolve("links"));
        Path link = linkDir.resolve(SaveExport.BACKUP);
        Files.createSymbolicLink(link, outside);
        FakeService l = new FakeService(); l.status.put("previousBackup", link.toString());
        eq(code(() -> export.backup(title, l)), "save_bridge", "symbolic link → save_bridge");
        FakeService rel = new FakeService(); rel.status.put("previousBackup", "save-transfer/" + title + "/backups/20261130/" + SaveExport.BACKUP);
        eq(code(() -> export.backup(title, rel)), "save_bridge", "relative path → save_bridge");
        FakeService liveBackup = new FakeService(); liveBackup.status.put("previousBackup", good.toString());
        eq(export.backup(title, SaveExport.whileGameRuns(liveBackup)).archive, good, "game running: backup export works");
        eq(liveBackup.calls, List.of("status,\"hostRunning\":true"), "game running: backup status carries hostRunning=true");

        // 存储锁：本进程拿着 → Busy；另一个进程拿着（这一款的游戏在跑）→ null；那个进程退出后照常拿到
        File lockRoot = Files.createDirectories(tmp.resolve("lock-root")).toFile();
        try (GameStorage mine = GameStorage.acquire(lockRoot, title)) {
            String local;
            try (GameStorage again2 = GameStorage.acquireUnlessRunning(lockRoot, title)) { local = again2 == null ? "null" : "lease"; }
            catch (GameStorage.Busy busy) { local = busy.otherProcess ? "busy:other" : "busy:local"; }
            eq(local, "busy:local", "lease held by this process (install / sweep) → Busy, not treated as a running game");
        }
        Process child = new ProcessBuilder(Path.of(System.getProperty("java.home"), "bin", "java").toString(),
            "-cp", System.getProperty("java.class.path"), SaveExportTest.class.getName(), "--hold", lockRoot.getPath(), title)
            .redirectErrorStream(true).start();
        try {
            BufferedReader said = new BufferedReader(new InputStreamReader(child.getInputStream(), StandardCharsets.UTF_8));
            eq(said.readLine(), "held", "the other process holds the game's lease");
            eq(String.valueOf(GameStorage.acquireUnlessRunning(lockRoot, title)), "null", "lease held by another process (the game) → null: export without it");
            String plain;
            try (GameStorage ignored = GameStorage.acquire(lockRoot, title)) { plain = "lease"; }
            catch (GameStorage.Busy busy) { plain = busy.otherProcess ? "busy:other" : "busy:local"; }
            eq(plain, "busy:other", "plain acquire still refuses, marked as another process");
            child.getOutputStream().close();
            demand(child.waitFor(20, java.util.concurrent.TimeUnit.SECONDS), "the other process exits");
            eq(child.exitValue(), 0, "the other process exits cleanly");
        } finally {
            child.destroyForcibly();
        }
        try (GameStorage after = GameStorage.acquireUnlessRunning(lockRoot, title)) {
            demand(after != null, "after the game exits: a normal lease");
        }

        // 文案对 iOS
        Path res = Path.of(args[0]), l10n = Path.of(args[1]);
        String[][] pairs = {{"export_save", "save.export"}, {"export_save_backup", "save.exportBackup"}, {"export_save_running", "save.processing"},
            {"export_save_ready", "save.exportReady"}, {"export_save_done", "save.exported"}, {"export_save_cancelled", "save.exportCancelled"},
            {"export_save_none", "save.status.noSave"}, {"export_save_dir_failed", "save.exportDirFailed"}};
        for (String[] p : pairs) {
            eq(xml(res, "values-zh", p[0]), ios(l10n, "zh-Hans.lproj", p[1]), "zh " + p[0] + " = iOS " + p[1]);
            eq(xml(res, "values", p[0]), ios(l10n, "en.lproj", p[1]), "en " + p[0] + " = iOS " + p[1]);
        }
        eq(xml(res, "values-zh", "export_save_changed"), "游戏正在存盘，请稍后再导出。", "zh export_save_changed = the maintainer's wording");
        eq(xml(res, "values-zh", "export_save_running_game"), "游戏正在运行：导出的是最近一次存盘的存档。%1$s", "zh export_save_running_game = the maintainer's wording + the message");
        demand(xml(res, "values", "export_save_running_game").endsWith(" %1$s"), "en export_save_running_game ends with the message");
        System.out.println("PASS SaveExportTest: " + checks + " checks");
    }
}
