package com.hrids.android.pack;

import java.io.EOFException;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.nio.file.StandardCopyOption;
import java.util.Set;

/**
 * 出包环境包的 tar 解包（参考 zFitness/S2Arm-Builder 的环境约定：环境包是 tar.gz，解进 App 的 files 目录）。
 *
 * <p>认 POSIX ustar（含 prefix）、pax 扩展头（path / linkpath / size）、GNU 长名（L / K）与 base-256 大小；条目类型：普通文件、
 * 目录、符号链接、硬链接。设备文件 / FIFO 跳过（App 建不了，rootfs 也用不到）。硬链接建不出时退为拷贝。
 * 普通文件有任一执行位就设成可执行（files 里的 glibc 程序经装载器 mmap，不靠 execve，但 bash / python 查 PATH 时看执行位）。
 *
 * <p>防越界：条目名不许绝对路径、不许含 ..；顶层只许 {@code roots} 里的名字；写文件前核父目录的真实路径仍在目标目录下
 * （先放一个指向外面的符号链接、再往它下面写，这条路走不通）。
 */
public final class Tar {
    /** 已写入的普通文件字节数（进度）。 */
    public interface Progress {
        void written(long bytes);
    }

    private static final int BLOCK = 512;

    private Tar() {}

    /**
     * 把 {@code in}（未压缩的 tar 流）解进 {@code dest}。
     * @return 普通文件字节合计
     */
    public static long unpack(InputStream in, File dest, Set<String> roots, Progress progress) throws IOException {
        Path root = dest.toPath().toAbsolutePath();
        Files.createDirectories(root);
        Path realRoot = root.toRealPath();
        byte[] h = new byte[BLOCK];
        long total = 0;
        String longName = null, longLink = null, paxPath = null, paxLink = null;
        long paxSize = -1;
        while (true) {
            if (!readFully(in, h)) break;   // 流尾没有结束块也算结束
            if (allZero(h)) break;
            char type = (char) h[156];
            long size = paxSize >= 0 ? paxSize : number(h, 124, 12);
            String name = paxPath != null ? paxPath : longName != null ? longName : ustarName(h);
            String link = paxLink != null ? paxLink : longLink != null ? longLink : string(h, 157, 100);
            if (type == 'L' || type == 'K' || type == 'x' || type == 'g') {
                byte[] data = readData(in, size);
                if (type == 'L') longName = cString(data);
                else if (type == 'K') longLink = cString(data);
                else if (type == 'x') {
                    String[] kv = pax(data);
                    if (kv[0] != null) paxPath = kv[0];
                    if (kv[1] != null) paxLink = kv[1];
                    if (kv[2] != null) paxSize = Long.parseLong(kv[2]);
                }
                continue;   // 'g'（全局 pax）不影响我们要的三个字段
            }
            longName = longLink = paxPath = paxLink = null;
            paxSize = -1;
            String rel = normalize(name, roots);
            if (rel == null) { skip(in, size); continue; }   // "./" 本身
            Path target = root.resolve(rel);
            switch (type) {
                case '5':
                    Files.createDirectories(target);
                    skip(in, size);
                    break;
                case '2':
                    prepare(target, realRoot);
                    Files.createSymbolicLink(target, Paths.get(link));
                    skip(in, size);
                    break;
                case '1': {
                    String from = normalize(link, roots);
                    if (from == null) throw new IOException("硬链接指向非法目标：" + name + " → " + link);
                    prepare(target, realRoot);
                    Path src = root.resolve(from);
                    try {
                        Files.createLink(target, src);
                    } catch (IOException | UnsupportedOperationException | SecurityException e) {
                        Files.copy(src, target, StandardCopyOption.REPLACE_EXISTING, LinkOption.NOFOLLOW_LINKS);
                    }
                    skip(in, size);
                    break;
                }
                case '0':
                case '\0':
                case '7': {
                    prepare(target, realRoot);
                    try (OutputStream out = Files.newOutputStream(target)) {
                        copy(in, out, size);
                    }
                    skipRaw(in, pad(size));
                    if ((number(h, 100, 8) & 0111) != 0 && !target.toFile().setExecutable(true, false))
                        throw new IOException("设不了执行位：" + target);
                    total += size;
                    if (progress != null) progress.written(total);
                    break;
                }
                default:   // '3' '4' '6'：设备文件 / FIFO
                    skip(in, size);
            }
        }
        return total;
    }

    /** 去掉开头的 "./" 与结尾的 "/"；越界、顶层不在 roots 里就报错；"." 本身返回 null。 */
    static String normalize(String name, Set<String> roots) throws IOException {
        String n = name;
        while (n.startsWith("./")) n = n.substring(2);
        while (n.endsWith("/")) n = n.substring(0, n.length() - 1);
        if (n.isEmpty() || n.equals(".")) return null;
        if (n.startsWith("/")) throw new IOException("tar 条目是绝对路径：" + name);
        for (String part : n.split("/", -1))
            if (part.equals("..") || part.isEmpty()) throw new IOException("tar 条目路径非法：" + name);
        String top = n.contains("/") ? n.substring(0, n.indexOf('/')) : n;
        if (roots != null && !roots.contains(top)) throw new IOException("tar 条目不在环境包的顶层目录里：" + name);
        return n;
    }

    /** 建父目录、核父目录真实路径仍在根下、删掉旧条目（不跟随符号链接）。 */
    private static void prepare(Path target, Path realRoot) throws IOException {
        Path parent = target.getParent();
        Files.createDirectories(parent);
        if (!parent.toRealPath().startsWith(realRoot)) throw new IOException("tar 条目经符号链接写到目标目录外：" + target);
        if (Files.isDirectory(target, LinkOption.NOFOLLOW_LINKS)) throw new IOException("tar 条目要覆盖一个目录：" + target);
        Files.deleteIfExists(target);
    }

    private static String ustarName(byte[] h) {
        String name = string(h, 0, 100);
        String magic = string(h, 257, 6);
        if (magic.startsWith("ustar")) {
            String prefix = string(h, 345, 155);
            if (!prefix.isEmpty()) return prefix + "/" + name;
        }
        return name;
    }

    /** pax 记录 "<长度> <键>=<值>\n"：返回 {path, linkpath, size}。 */
    static String[] pax(byte[] data) throws IOException {
        String[] out = new String[3];
        int i = 0;
        while (i < data.length) {
            int sp = i;
            while (sp < data.length && data[sp] != ' ') sp++;
            if (sp >= data.length) break;
            int len;
            try {
                len = Integer.parseInt(new String(data, i, sp - i, StandardCharsets.US_ASCII));
            } catch (NumberFormatException e) {
                throw new IOException("pax 记录长度坏了");
            }
            if (len <= 0 || i + len > data.length) throw new IOException("pax 记录长度越界");
            String rec = new String(data, sp + 1, i + len - sp - 2, StandardCharsets.UTF_8);   // 去掉结尾 \n
            int eq = rec.indexOf('=');
            if (eq > 0) {
                String k = rec.substring(0, eq), v = rec.substring(eq + 1);
                if (k.equals("path")) out[0] = v;
                else if (k.equals("linkpath")) out[1] = v;
                else if (k.equals("size")) out[2] = v;
            }
            i += len;
        }
        return out;
    }

    /** 八进制（空格 / NUL 结尾）或 base-256（首字节最高位为 1）。 */
    static long number(byte[] h, int off, int len) throws IOException {
        if ((h[off] & 0x80) != 0) {
            long v = h[off] & 0x7f;
            for (int i = 1; i < len; i++) v = (v << 8) | (h[off + i] & 0xff);
            return v;
        }
        long v = 0;
        int i = off, end = off + len;
        while (i < end && h[i] == ' ') i++;
        for (; i < end && h[i] != 0 && h[i] != ' '; i++) {
            if (h[i] < '0' || h[i] > '7') throw new IOException("tar 头里的数字坏了");
            v = (v << 3) | (h[i] - '0');
        }
        return v;
    }

    private static String string(byte[] h, int off, int len) {
        int end = off;
        while (end < off + len && h[end] != 0) end++;
        return new String(h, off, end - off, StandardCharsets.UTF_8);
    }

    private static String cString(byte[] data) {
        int end = 0;
        while (end < data.length && data[end] != 0) end++;
        return new String(data, 0, end, StandardCharsets.UTF_8);
    }

    private static boolean allZero(byte[] b) {
        for (byte x : b) if (x != 0) return false;
        return true;
    }

    private static long pad(long size) { return (BLOCK - size % BLOCK) % BLOCK; }

    private static boolean readFully(InputStream in, byte[] b) throws IOException {
        int n = 0;
        while (n < b.length) {
            int r = in.read(b, n, b.length - n);
            if (r < 0) {
                if (n == 0) return false;
                throw new EOFException("tar 头不完整");
            }
            n += r;
        }
        return true;
    }

    private static byte[] readData(InputStream in, long size) throws IOException {
        if (size > (64 << 20)) throw new IOException("tar 扩展头过大：" + size);
        byte[] b = new byte[(int) size];
        int n = 0;
        while (n < b.length) {
            int r = in.read(b, n, b.length - n);
            if (r < 0) throw new EOFException("tar 扩展头不完整");
            n += r;
        }
        skipRaw(in, pad(size));
        return b;
    }

    private static void copy(InputStream in, OutputStream out, long size) throws IOException {
        byte[] buf = new byte[1 << 16];
        long left = size;
        while (left > 0) {
            int r = in.read(buf, 0, (int) Math.min(buf.length, left));
            if (r < 0) throw new EOFException("tar 文件内容不完整");
            out.write(buf, 0, r);
            left -= r;
        }
    }

    /** 跳过一个条目的数据区（size 字节再加补齐到整块）。 */
    private static void skip(InputStream in, long size) throws IOException {
        skipRaw(in, size + pad(size));
    }

    private static void skipRaw(InputStream in, long n) throws IOException {
        long left = n;
        byte[] buf = new byte[BLOCK * 16];
        while (left > 0) {
            int r = in.read(buf, 0, (int) Math.min(buf.length, left));
            if (r < 0) throw new EOFException("tar 流提前结束");
            left -= r;
        }
    }
}
