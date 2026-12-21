package com.hrids.android;

import java.nio.file.*;
import java.util.List;

/** Actual production native callback + actual admission/digest, using authored bytes on a host JVM. */
public final class VerifiedSourceProbe {
    private static native int read(String path);
    private static native int readRule(String moduleRoot, String name);
    static final int ENOENT = 2, EIO = 5;   // Linux / macOS 同值

    /** 随包金手指原文（cheat-src.list + cheat-src.<名>）在导入的版本目录（game_data，asset_root 空）这一支经真读面读：
     *  名单和原文随整包索引准入、按名字规则在 module_root 下读；名字规则不认的不读；不在索引里的、准入后被改的不收；没带名单 = 没有（不挡起局）。 */
    static int cheatSources(Path root) throws Exception {
        int checks = 0;
        byte[] body = "[x]\n04100000 00000010 00000001\n".getBytes(java.nio.charset.StandardCharsets.UTF_8);
        String list = "# 原文件名\tSHA-256\t字节\na.txt\t" + GamePack.sha256(body) + "\t" + body.length + "\n";
        Path app = Files.createDirectories(root.resolve("cheats"));
        Path game = GameSessionAdmissionTest.fixture(app, true, java.util.Map.of("modules/cheat-src.list", list.getBytes(java.nio.charset.StandardCharsets.UTF_8),
            "modules/cheat-src.a.txt", body, "modules/cheat-src.a b.txt", body));
        try (GameSession session = GameSession.load(GameSessionAdmissionTest.spec(app,game),app.toFile(),null,true)) {
            var start = session.begin(true,true,1280,720,320,60,BootSpec.ConsoleMode.HANDHELD);
            if (!start.assetRoot.isEmpty()) throw new AssertionError("revision package must not bind APK assets");
            String modules = Path.of(start.revisionDir,"modules").toString() + "/";
            if (readRule(modules,"cheat-src.list") != 0) throw new AssertionError("admitted cheat list rejected"); checks++;
            if (readRule(modules,"cheat-src.a.txt") != 0) throw new AssertionError("admitted cheat source rejected"); checks++;
            if (readRule(modules,"cheat-src.a b.txt") != ENOENT) throw new AssertionError("name outside the reader rule was read"); checks++;
            Files.write(Path.of(modules,"cheat-src.unlisted.txt"),body);
            if (readRule(modules,"cheat-src.unlisted.txt") != EIO) throw new AssertionError("file outside the package index accepted"); checks++;
            Path source = Path.of(modules,"cheat-src.a.txt").toRealPath(); source.toFile().setWritable(true);
            Files.write(source,"[x]\n04100000 00000010 00000063\n".getBytes(java.nio.charset.StandardCharsets.UTF_8));
            if (readRule(modules,"cheat-src.a.txt") != EIO) throw new AssertionError("cheat source changed after admission accepted"); checks++;
        }
        Path plainApp = Files.createDirectories(root.resolve("no-cheats"));
        Path plain = GameSessionAdmissionTest.fixture(plainApp);
        try (GameSession session = GameSession.load(GameSessionAdmissionTest.spec(plainApp,plain),plainApp.toFile(),null,true)) {
            var start = session.begin(true,true,1280,720,320,60,BootSpec.ConsoleMode.HANDHELD);
            if (readRule(Path.of(start.revisionDir,"modules").toString() + "/","cheat-src.list") != ENOENT)
                throw new AssertionError("a package without a cheat list must read as absent"); checks++;
        }
        return checks;
    }
    public static void main(String[] args) throws Exception {
        System.load(args[0]);
        Path root = Files.createTempDirectory("s2a-verified-source-");
        int checks = 0;
        try {
            for (String suffix : List.of("patched.bin","fixups.tsv","gates.tsv")) {
                for (boolean symlink : new boolean[]{false,true}) {
                    Path app = Files.createDirectories(root.resolve(suffix + symlink));
                    Path game = GameSessionAdmissionTest.fixture(app);
                    try (GameSession session = GameSession.load(GameSessionAdmissionTest.spec(app,game),app.toFile(),null,true)) {
                        var start = session.begin(true,true,1280,720,320,60,BootSpec.ConsoleMode.HANDHELD);
                        Path path = Path.of(start.revisionDir,"modules/main." + suffix);
                        long hits = GameSession.nativeStampHits.get();
                        if (read(path.toString()) != 0) throw new AssertionError("valid source rejected");
                        checks++;
                        // 12-04：私有版本目录、身份等于准入时核过的 → 按身份放行、不整份算 SHA-256
                        if (GameSession.nativeStampHits.get() != hits + 1) throw new AssertionError("admitted identity not used for " + suffix);
                        checks++;
                        if (!symlink) {
                            // 同一个 inode、大小不变改一个字节（修改时间跟着变）→ 身份对不上，整份核、拒（负对照：不是一律按身份放行）
                            Path target = path.toRealPath(); target.toFile().setWritable(true);
                            byte[] same = Files.readAllBytes(target); same[0] ^= 1;
                            Files.write(target, same);
                            long before = GameSession.nativeStampHits.get();
                            if (read(path.toString()) == 0) throw new AssertionError("same-size rewrite accepted " + suffix);
                            if (GameSession.nativeStampHits.get() != before) throw new AssertionError("same-size rewrite matched by identity " + suffix);
                            checks++;
                        }
                        if (symlink) {
                            Path outside = root.resolve("outside-" + suffix); Files.write(outside,new byte[]{9,8,7,6});
                            Files.delete(path); Files.createSymbolicLink(path,outside);
                        } else {
                            // Same inode write defeats an fd-only snapshot as well as path checks.
                            Path target = path.toRealPath(); target.toFile().setWritable(true); Files.write(target,new byte[]{9,8,7,6});
                        }
                        if (read(path.toString()) == 0) throw new AssertionError("native callback accepted post-admission " + suffix + "/symlink=" + symlink);
                        checks++;
                        if (GameSession.verifyNativeBytes(path.toString(),java.nio.ByteBuffer.wrap(new byte[]{9,8,7,6})))
                            throw new AssertionError("digest accepted replaced bytes");
                    }
                }
            }
            checks += cheatSources(root);
            System.out.println("Verified native source: " + checks + " checks PASS (real JNI callback, host synthetic bytes)");
        } finally { GameInstall.deleteTree(root.toFile()); }
    }
}
