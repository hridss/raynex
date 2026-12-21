package com.hrids.android.pack;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

/**
 * 读 /proc 认进程树（App 只看得见自己 uid 的进程，够用）。java.lang.Process 在安卓上拿不到进程号（没有 pid()），
 * 所以 GlibcProcess 在起进程后按「父进程是本进程 + cmdline 等于刚给的 argv」认出顶层（它的进程号也是整棵树的进程组号）。
 * 根目录可换，单测用假的 /proc 目录。
 */
final class ProcTree {
    private final File root;

    ProcTree(File root) { this.root = root; }

    /** 本进程号；/proc/self 不在（非 Linux 宿主）返回 -1。 */
    int self() {
        try {
            return Integer.parseInt(new File(root, "self").getCanonicalFile().getName());
        } catch (IOException | NumberFormatException e) {
            return -1;
        }
    }

    /** /proc/&lt;pid&gt;/stat 的父进程号：comm 里可以有空格和括号，按最后一个 ')' 切。 */
    static int ppidOf(String stat) {
        int close = stat.lastIndexOf(')');
        if (close < 0) return -1;
        String[] f = stat.substring(close + 1).trim().split("\\s+");
        try {
            return f.length >= 2 ? Integer.parseInt(f[1]) : -1;
        } catch (NumberFormatException e) {
            return -1;
        }
    }

    /** /proc/&lt;pid&gt;/stat 的进程组号（ppid 后一个字段）；读不懂返回 -1。 */
    static int pgrpOf(String stat) {
        int close = stat.lastIndexOf(')');
        if (close < 0) return -1;
        String[] f = stat.substring(close + 1).trim().split("\\s+");
        try {
            return f.length >= 3 ? Integer.parseInt(f[2]) : -1;
        } catch (NumberFormatException e) {
            return -1;
        }
    }

    /** 进程组 pgid 的成员（含已被 init 收养的孙进程；自己 setsid / setpgid 离组的不在内），按进程号排序。 */
    List<Integer> group(int pgid) {
        List<Integer> out = new ArrayList<>();
        String[] names = root.list();
        if (names == null) return out;
        for (String n : names) {
            if (n.isEmpty() || !n.chars().allMatch(Character::isDigit)) continue;
            try {
                String stat = new String(Files.readAllBytes(new File(root, n + "/stat").toPath()), StandardCharsets.UTF_8);
                if (pgrpOf(stat) == pgid) out.add(Integer.parseInt(n));
            } catch (IOException | NumberFormatException ignored) {
                // 进程在读的时候退出了
            }
        }
        java.util.Collections.sort(out);
        return out;
    }

    /** 日志里给人看的进程名：guest 的 comm 全是 linker64，取 argv 里 --argv0 后那一项；没有就取 argv[0]。 */
    String label(int pid) {
        List<String> a = cmdline(pid);
        if (a == null || a.isEmpty()) return "?";
        int i = a.indexOf("--argv0");
        String s = i >= 0 && i + 1 < a.size() ? a.get(i + 1) : a.get(0);
        return s.substring(s.lastIndexOf('/') + 1);
    }

    /** pid → ppid（读不到的进程跳过：可能刚退出）。 */
    Map<Integer, Integer> parents() {
        Map<Integer, Integer> out = new HashMap<>();
        String[] names = root.list();
        if (names == null) return out;
        for (String n : names) {
            if (n.isEmpty() || !n.chars().allMatch(Character::isDigit)) continue;
            try {
                String stat = new String(Files.readAllBytes(new File(root, n + "/stat").toPath()), StandardCharsets.UTF_8);
                int pp = ppidOf(stat);
                if (pp >= 0) out.put(Integer.parseInt(n), pp);
            } catch (IOException | NumberFormatException ignored) {
                // 进程在读的时候退出了
            }
        }
        return out;
    }

    /** /proc/&lt;pid&gt;/cmdline 按 NUL 拆开；读不到返回 null。 */
    List<String> cmdline(int pid) {
        try {
            byte[] b = Files.readAllBytes(new File(root, pid + "/cmdline").toPath());
            List<String> out = new ArrayList<>();
            int start = 0;
            for (int i = 0; i < b.length; i++) {
                if (b[i] == 0) { out.add(new String(b, start, i - start, StandardCharsets.UTF_8)); start = i + 1; }
            }
            if (start < b.length) out.add(new String(b, start, b.length - start, StandardCharsets.UTF_8));
            return out;
        } catch (IOException e) {
            return null;
        }
    }

    /** parent 的子进程里 cmdline 恰为 argv、且不在 exclude 里的那个；没有或不止一个返回 -1。 */
    int findChild(int parent, List<String> argv, Set<Integer> exclude) {
        int found = -1;
        for (Map.Entry<Integer, Integer> e : parents().entrySet()) {
            if (e.getValue() != parent || exclude.contains(e.getKey())) continue;
            if (!argv.equals(cmdline(e.getKey()))) continue;
            if (found >= 0) return -1;
            found = e.getKey();
        }
        return found;
    }
}
