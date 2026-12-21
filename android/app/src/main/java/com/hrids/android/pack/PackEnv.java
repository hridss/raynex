package com.hrids.android.pack;

import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/**
 * 设备端出包的 glibc 运行环境：给定 files 里解好的 rootfs 根目录，算出 glibc 装载器、execve 垫片、库路径、PATH 与
 * 跳板约定要的 S2A_* 变量，并核对这些文件都在（缺什么报出具体路径）。
 *
 * <p>为什么要跳板（vivo 12-05 / 12-06 真机证）：targetSdk ≥ 29 时 App 不能 execve 自己数据目录里的文件，但装载器可以把它们
 * 映射成可执行；App 不解出原生库（useLegacyPackaging=false），所以顶层进程是
 * {@code /system/bin/linker64 <sourceDir>!/lib/arm64-v8a/libs2a_gldboot.so <ld.so> …}，跳板替 ld.so 重建辅助向量后跳进去
 * （android/builder/execld/s2a_gldboot.c）；guest 再起子进程由 LD_PRELOAD 垫片 libs2a_execld.so 改写成同样的命令。
 * linker64 链跳板时会用环境里的 LD_PRELOAD / LD_LIBRARY_PATH，所以这两个值一律以 S2A_GLD_PRELOAD / S2A_GLD_LIBPATH 传，
 * 跳板交给 ld.so 前改回真名。
 */
public final class PackEnv {
    /** 系统装载器：直接装 APK 里的 bionic 跳板（bionic 认 {@code apk!/} 内路径）。 */
    public static final String LINKER64 = "/system/bin/linker64";
    /** 跳板在 APK 里的条目（android/builder/execld/package.sh 产出，按 lib*.so 进 jniLibs，STORED）。 */
    public static final String BOOT_ENTRY = "lib/arm64-v8a/libs2a_gldboot.so";
    /** rootfs 里的 glibc 装载器（静态 PIE）。 */
    static final String LDSO = "usr/lib/aarch64-linux-gnu/ld-linux-aarch64.so.1";
    /** rootfs 里的 execve 垫片（glibc 侧 LD_PRELOAD，android/builder/execld/libs2a_execld.c）。 */
    static final String SHIM = "usr/lib/s2a/libs2a_execld.so";
    static final String[] LIB_DIRS = {"usr/lib/aarch64-linux-gnu", "lib/aarch64-linux-gnu"};
    static final String[] BIN_DIRS = {"usr/bin", "bin"};

    /** 环境核对没过：每条一个具体路径与原因。 */
    public static final class Missing extends IOException {
        private static final long serialVersionUID = 1L;
        private final transient List<String> problems;

        Missing(List<String> problems) {
            super("出包环境不完整：\n  " + String.join("\n  ", problems));
            this.problems = Collections.unmodifiableList(new ArrayList<>(problems));
        }

        public List<String> problems() { return problems; }
    }

    private final String linker, apk;
    private final File rootfs, home, tmp;
    private final List<File> extraPath, extraLib;

    private PackEnv(String linker, String apk, File rootfs, File home, File tmp, List<File> extraPath, List<File> extraLib) {
        this.linker = linker;
        this.apk = apk;
        this.rootfs = rootfs;
        this.home = home;
        this.tmp = tmp;
        this.extraPath = extraPath;
        this.extraLib = extraLib;
    }

    /** 生产入口：apk = applicationInfo.sourceDir。 */
    public static PackEnv resolve(File apk, File rootfs, File home, File tmp) throws Missing {
        return resolve(LINKER64, apk, rootfs, home, tmp, List.of(), List.of());
    }

    /**
     * @param extraPath 排在 rootfs 的 bin 前面的 PATH 目录（如出包工具目录）
     * @param extraLib  排在 rootfs 库目录后面的库目录
     * HOME / TMPDIR 不存在就建；其余文件只核对，不建不改。
     */
    public static PackEnv resolve(String linker, File apk, File rootfs, File home, File tmp,
                                  List<File> extraPath, List<File> extraLib) throws Missing {
        List<String> problems = new ArrayList<>();
        if (!new File(linker).isFile()) problems.add("缺系统装载器：" + linker);
        checkBoot(apk, problems);
        File root = rootfs.getAbsoluteFile();
        if (!root.isDirectory()) problems.add("缺 rootfs 目录：" + root);
        else {
            requireFile(new File(root, LDSO), "glibc 装载器", problems);
            requireFile(new File(root, SHIM), "execve 垫片", problems);
            requireDir(new File(root, LIB_DIRS[0]), "glibc 库目录", problems);
            requireDir(new File(root, BIN_DIRS[0]), "程序目录", problems);
        }
        for (File d : extraPath) requireDir(d, "PATH 目录", problems);
        for (File d : extraLib) requireDir(d, "库目录", problems);
        for (File d : new File[] {home, tmp}) {
            File a = d.getAbsoluteFile();
            if (!a.isDirectory() && !a.mkdirs() && !a.isDirectory()) problems.add("建不出目录：" + a);
        }
        if (!problems.isEmpty()) throw new Missing(problems);
        return new PackEnv(linker, apk.getAbsolutePath(), root, home.getAbsoluteFile(), tmp.getAbsoluteFile(),
            absolute(extraPath), absolute(extraLib));
    }

    private static void checkBoot(File apk, List<String> problems) {
        if (!apk.isFile()) { problems.add("缺 APK：" + apk); return; }
        try (ZipFile zip = new ZipFile(apk)) {
            ZipEntry e = zip.getEntry(BOOT_ENTRY);
            if (e == null) problems.add("APK 里缺跳板 " + BOOT_ENTRY + "：" + apk);
            else if (e.getMethod() != ZipEntry.STORED) problems.add("APK 里的跳板被压缩存放，linker64 装不了：" + apk + "!/" + BOOT_ENTRY);
        } catch (IOException ex) {
            problems.add("读不了 APK（" + ex.getMessage() + "）：" + apk);
        }
    }

    private static void requireFile(File f, String what, List<String> problems) {
        if (!f.isFile()) problems.add("缺 " + what + "：" + f);
    }

    private static void requireDir(File f, String what, List<String> problems) {
        if (!f.isDirectory()) problems.add("缺 " + what + "：" + f.getAbsoluteFile());
    }

    private static List<File> absolute(List<File> dirs) {
        List<File> out = new ArrayList<>();
        for (File d : dirs) out.add(d.getAbsoluteFile());
        return Collections.unmodifiableList(out);
    }

    public String linker() { return linker; }
    /** linker64 的 argv[1]：{@code <sourceDir>!/lib/arm64-v8a/libs2a_gldboot.so}。 */
    public String boot() { return apk + "!/" + BOOT_ENTRY; }
    public String ldso() { return new File(rootfs, LDSO).getPath(); }
    public String shim() { return new File(rootfs, SHIM).getPath(); }
    public File rootfs() { return rootfs; }
    public File home() { return home; }
    public File tmp() { return tmp; }

    public String libraryPath() {
        List<String> parts = new ArrayList<>();
        for (String d : LIB_DIRS) parts.add(new File(rootfs, d).getPath());
        for (File d : extraLib) parts.add(d.getPath());
        return String.join(":", parts);
    }

    public String path() {
        List<String> parts = new ArrayList<>();
        for (File d : extraPath) parts.add(d.getPath());
        for (String d : BIN_DIRS) parts.add(new File(rootfs, d).getPath());
        return String.join(":", parts);
    }

    /**
     * 每个 glibc 进程都带的变量（S2A_SELF_EXE 按进程另给，见 GlibcProcess）。
     * S2A_LDSO / S2A_LDSO_BOOT 给垫片改写子进程用；S2A_GLD_PRELOAD / S2A_GLD_LIBPATH 由跳板改回 LD_PRELOAD / LD_LIBRARY_PATH。
     */
    public Map<String, String> variables() {
        Map<String, String> v = new LinkedHashMap<>();
        v.put("PATH", path());
        v.put("HOME", home.getPath());
        v.put("TMPDIR", tmp.getPath());
        v.put("S2A_LDSO", ldso());
        v.put("S2A_LDSO_BOOT", linker + "\t" + boot());
        v.put("S2A_GLD_PRELOAD", shim());
        v.put("S2A_GLD_LIBPATH", libraryPath());
        return v;
    }
}
