package com.hrids.android.pack;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.file.Files;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.zip.CRC32;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/**
 * PackEnv（宿主 JDK 真跑，期望按约定手写，不经被测实现算）：
 *   ① 齐全的 rootfs：ld.so / 垫片 / 库路径 / PATH / 跳板路径 / S2A_* 变量逐字等于约定；HOME / TMPDIR 不存在就建
 *   ② 额外 PATH 排在 rootfs bin 前、额外库目录排在 rootfs 库目录后
 *   ③ 缺文件：一次报全，每条带具体路径（装载器、垫片、库目录、程序目录、linker、APK、APK 里的跳板、跳板被压缩）
 */
public final class PackEnvTest {
    private static int failures, checks;

    private static void check(boolean ok, String what) {
        checks++;
        System.out.println((ok ? "✓ " : "✗ ") + what);
        if (!ok) failures++;
    }

    private static void eq(Object got, Object want, String what) {
        check(want.equals(got), what + "：" + got + (want.equals(got) ? "" : "（期望 " + want + "）"));
    }

    static void touch(File f) throws IOException {
        f.getParentFile().mkdirs();
        Files.write(f.toPath(), new byte[] {1});
    }

    /** 假 APK：只有一个条目 name，stored 决定存放方式。 */
    static File apk(File dir, String fileName, String name, boolean stored) throws IOException {
        File f = new File(dir, fileName);
        try (ZipOutputStream z = new ZipOutputStream(new FileOutputStream(f))) {
            byte[] data = {0x7f, 'E', 'L', 'F'};
            ZipEntry e = new ZipEntry(name);
            if (stored) {
                CRC32 crc = new CRC32();
                crc.update(data);
                e.setMethod(ZipEntry.STORED);
                e.setSize(data.length);
                e.setCompressedSize(data.length);
                e.setCrc(crc.getValue());
            }
            z.putNextEntry(e);
            z.write(data);
            z.closeEntry();
        }
        return f;
    }

    /** 齐全的 rootfs：ld.so、垫片、glibc 库目录、usr/bin。 */
    static File rootfs(File dir) throws IOException {
        File r = new File(dir, "rootfs");
        touch(new File(r, "usr/lib/aarch64-linux-gnu/ld-linux-aarch64.so.1"));
        touch(new File(r, "usr/lib/s2a/libs2a_execld.so"));
        new File(r, "usr/bin").mkdirs();
        return r;
    }

    public static void main(String[] args) throws IOException {
        File tmp = Files.createTempDirectory("s2a-packenv").toFile().getCanonicalFile();
        String t = tmp.getPath();
        File linker = new File(tmp, "linker64");
        touch(linker);
        File good = apk(tmp, "base.apk", "lib/arm64-v8a/libs2a_gldboot.so", true);
        File root = rootfs(tmp);

        // ①
        File home = new File(tmp, "h/a"), tdir = new File(tmp, "tmp/b");
        PackEnv env = PackEnv.resolve(linker.getPath(), good, root, home, tdir, List.of(), List.of());
        eq(env.linker(), t + "/linker64", "linker");
        eq(env.boot(), t + "/base.apk!/lib/arm64-v8a/libs2a_gldboot.so", "跳板路径 = sourceDir!/lib/arm64-v8a/libs2a_gldboot.so");
        eq(env.ldso(), t + "/rootfs/usr/lib/aarch64-linux-gnu/ld-linux-aarch64.so.1", "ld.so");
        eq(env.shim(), t + "/rootfs/usr/lib/s2a/libs2a_execld.so", "垫片");
        eq(env.libraryPath(), t + "/rootfs/usr/lib/aarch64-linux-gnu:" + t + "/rootfs/lib/aarch64-linux-gnu", "库路径");
        eq(env.path(), t + "/rootfs/usr/bin:" + t + "/rootfs/bin", "PATH");
        check(home.isDirectory() && tdir.isDirectory(), "HOME / TMPDIR 不存在就建");
        Map<String, String> want = new LinkedHashMap<>();
        want.put("PATH", t + "/rootfs/usr/bin:" + t + "/rootfs/bin");
        want.put("HOME", t + "/h/a");
        want.put("TMPDIR", t + "/tmp/b");
        want.put("S2A_LDSO", t + "/rootfs/usr/lib/aarch64-linux-gnu/ld-linux-aarch64.so.1");
        want.put("S2A_LDSO_BOOT", t + "/linker64\t" + t + "/base.apk!/lib/arm64-v8a/libs2a_gldboot.so");
        want.put("S2A_GLD_PRELOAD", t + "/rootfs/usr/lib/s2a/libs2a_execld.so");
        want.put("S2A_GLD_LIBPATH", t + "/rootfs/usr/lib/aarch64-linux-gnu:" + t + "/rootfs/lib/aarch64-linux-gnu");
        eq(env.variables(), want, "S2A_* 与 PATH / HOME / TMPDIR");
        check(!env.variables().containsKey("LD_PRELOAD") && !env.variables().containsKey("LD_LIBRARY_PATH"),
            "不给真名 LD_PRELOAD / LD_LIBRARY_PATH（linker64 链跳板时会照用）");

        // ②
        File tools = new File(tmp, "tool/bin"), dn = new File(tmp, "tool/dn");
        tools.mkdirs();
        dn.mkdirs();
        PackEnv env2 = PackEnv.resolve(linker.getPath(), good, root, home, tdir, List.of(tools), List.of(dn));
        eq(env2.path(), t + "/tool/bin:" + t + "/rootfs/usr/bin:" + t + "/rootfs/bin", "额外 PATH 在前");
        eq(env2.libraryPath(), t + "/rootfs/usr/lib/aarch64-linux-gnu:" + t + "/rootfs/lib/aarch64-linux-gnu:" + t + "/tool/dn", "额外库目录在后");

        // ③ 空 rootfs + 不存在的 linker + 没有跳板的 APK：一次报全
        File empty = new File(tmp, "empty");
        empty.mkdirs();
        File noBoot = apk(tmp, "noboot.apk", "lib/arm64-v8a/libother.so", true);
        List<String> got = problems(t + "/nolinker", noBoot, empty, home, tdir, List.of(new File(tmp, "nodir")));
        eq(got, List.of(
            "缺系统装载器：" + t + "/nolinker",
            "APK 里缺跳板 lib/arm64-v8a/libs2a_gldboot.so：" + t + "/noboot.apk",
            "缺 glibc 装载器：" + t + "/empty/usr/lib/aarch64-linux-gnu/ld-linux-aarch64.so.1",
            "缺 execve 垫片：" + t + "/empty/usr/lib/s2a/libs2a_execld.so",
            "缺 glibc 库目录：" + t + "/empty/usr/lib/aarch64-linux-gnu",
            "缺 程序目录：" + t + "/empty/usr/bin",
            "缺 PATH 目录：" + t + "/nodir"), "缺文件一次报全、带路径");
        // 跳板被压缩存放
        File deflated = apk(tmp, "deflated.apk", "lib/arm64-v8a/libs2a_gldboot.so", false);
        eq(problems(linker.getPath(), deflated, root, home, tdir, List.of()),
            List.of("APK 里的跳板被压缩存放，linker64 装不了：" + t + "/deflated.apk!/lib/arm64-v8a/libs2a_gldboot.so"), "跳板被压缩");
        // APK 与 rootfs 都不在
        eq(problems(linker.getPath(), new File(tmp, "none.apk"), new File(tmp, "norootfs"), home, tdir, List.of()),
            List.of("缺 APK：" + t + "/none.apk", "缺 rootfs 目录：" + t + "/norootfs"), "APK / rootfs 不在");
        // 只缺垫片
        File noShim = new File(tmp, "noshim");
        touch(new File(noShim, "usr/lib/aarch64-linux-gnu/ld-linux-aarch64.so.1"));
        new File(noShim, "usr/bin").mkdirs();
        eq(problems(linker.getPath(), good, noShim, home, tdir, List.of()),
            List.of("缺 execve 垫片：" + t + "/noshim/usr/lib/s2a/libs2a_execld.so"), "只缺垫片");
        // HOME 建不出（父路径是文件）
        File blocker = new File(tmp, "blocker");
        touch(blocker);
        eq(problems(linker.getPath(), good, root, new File(blocker, "home"), tdir, List.of()),
            List.of("建不出目录：" + t + "/blocker/home"), "HOME 建不出");

        System.out.println((failures == 0 ? "PASS" : "FAIL") + " PackEnvTest: " + checks + " checks, " + failures + " failed");
        if (failures != 0) System.exit(1);
    }

    private static List<String> problems(String linker, File apk, File rootfs, File home, File tmp, List<File> extraPath) {
        try {
            PackEnv.resolve(linker, apk, rootfs, home, tmp, extraPath, List.of());
            return List.of("（没报缺）");
        } catch (PackEnv.Missing m) {
            check(m.getMessage().startsWith("出包环境不完整："), "异常消息带全部问题");
            return m.problems();
        }
    }
}
