package com.hrids.android.pack;

import java.io.BufferedReader;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

/**
 * 在 App 进程里起一个 rootfs 里的 glibc 程序（设备端出包的执行层）。
 *
 * <p>argv（vivo 12-06 T9–T14 证过的约定，与垫片改写子进程的形态相同）：
 * <pre>/system/bin/linker64 &lt;sourceDir&gt;!/lib/arm64-v8a/libs2a_gldboot.so &lt;rootfs ld.so&gt; --argv0 &lt;argv0&gt; &lt;程序&gt; &lt;参数…&gt;</pre>
 * 环境：继承来的 LD_*（属于 App 自己的 bionic 进程，linker64 也会照用）与旧的 S2A_LDSO* / S2A_GLD_* / S2A_SELF_EXE 全清，
 * 再放 PackEnv.variables() 与 S2A_SELF_EXE=&lt;程序&gt;（/proc/self/exe 指的是装载器，垫片据此答程序本身）。
 *
 * <p>取消：顶层环境带 S2A_GLD_SETSID=1，跳板跳入口前 setsid()，整棵 guest 树（含父进程先退出、被 init 收养的孙进程）同在
 * 以顶层进程号为号的进程组里。java.lang.Process 在安卓上没有进程号（android-36 的 Process 没有 pid()），起进程后按 /proc
 * 认出顶层（父进程是本进程、cmdline 等于 argv）；取消时对该组先 SIGSTOP 再 SIGKILL，最后 destroyForcibly。
 * 自己再调 setsid / setpgid 离开这个组的进程杀不到。
 */
public final class GlibcProcess {
    /** 逐行输出；stderr=true 表示来自标准错误（合并输出时总是 false）。 */
    public interface LineSink {
        void line(boolean stderr, String text);
    }

    /** 发信号（生产用 AndroidSignals，单测用记录桩）。 */
    public interface Signals {
        void stopGroup(int pgid);

        void killGroup(int pgid);
    }

    /**
     * 出包进程组同时存活的进程数上限（兜底）。依据：安卓 12 起系统对 App 起的子进程（phantom process）全机合计上限 32 个
     * （ActivityManager max_phantom_processes 缺省 32），超了系统按先后静默杀掉，出包就以莫名其妙的方式断掉。兜底按 1/4 留余量
     * 设 24：本层每 {@link #CAP_POLL_MS} 毫秒数一次，两次之间冒出来的短命进程看不到；手机上别的 App 也可能占着几个。
     * 超了就记一行（多少个、上限多少、前几个是谁）、整组取消，{@link #failure()} 给出原因。源头路数见 PackPayload.MAX_LANES。
     */
    public static final int PROCESS_CAP = 24;
    static final long CAP_POLL_MS = 200;
    /** 顶层退出后等输出读完的上限：还有进程占着管道（脱离了树的后台进程）就不再等。 */
    static final long DRAIN_MS = 5000;
    private static final Object START_LOCK = new Object();
    private static final Set<Integer> CLAIMED = new HashSet<>();
    private static final Set<String> RESERVED = Set.of("S2A_LDSO", "S2A_LDSO_BOOT", "S2A_GLD_PRELOAD", "S2A_GLD_LIBPATH", "S2A_SELF_EXE",
        "S2A_GLD_SETSID");

    public static Command command(PackEnv env, String program, String... args) {
        return new Command(env, program, List.of(args));
    }

    public static final class Command {
        private final PackEnv env;
        private final String program;
        private final List<String> args;
        private String argv0;
        private File cwd;
        private boolean merge = true;
        private int cap;
        private final Map<String, String> extra = new LinkedHashMap<>();
        Map<String, String> inherited = System.getenv();
        File proc = new File("/proc");

        private Command(PackEnv env, String program, List<String> args) {
            if (!new File(program).isAbsolute()) throw new IllegalArgumentException("程序要给绝对路径：" + program);
            this.env = env;
            this.program = program;
            this.args = args;
            this.argv0 = program;
        }

        /** 程序看到的 argv[0]（缺省 = 程序路径）。 */
        public Command argv0(String v) { argv0 = v; return this; }

        /** 工作目录（缺省 = HOME）。 */
        public Command cwd(File dir) { cwd = dir; return this; }

        /** 额外变量；LD_* 与跳板约定的 S2A_* 由 PackEnv 给，这里不收。 */
        public Command env(String key, String value) {
            if (key.startsWith("LD_") || RESERVED.contains(key))
                throw new IllegalArgumentException(key + " 由 PackEnv 给（跳板模式下 LD_PRELOAD / LD_LIBRARY_PATH 走 S2A_GLD_PRELOAD / S2A_GLD_LIBPATH）");
            extra.put(key, value);
            return this;
        }

        /** 进程组同时存活的进程数上限（0 = 不数；出包用 {@link #PROCESS_CAP}）。认不出顶层进程号时数不了，照旧跑并记一行。 */
        public Command processCap(int n) { cap = n; return this; }

        /** 标准错误分开读（缺省合并进标准输出）。 */
        public Command separateStderr() { merge = false; return this; }

        public List<String> argv() {
            List<String> a = new ArrayList<>(List.of(env.linker(), env.boot(), env.ldso(), "--argv0", argv0, program));
            a.addAll(args);
            return Collections.unmodifiableList(a);
        }

        public Map<String, String> environment() {
            Map<String, String> e = new LinkedHashMap<>();
            for (Map.Entry<String, String> kv : inherited.entrySet()) {
                String k = kv.getKey();
                if (k.startsWith("LD_") || RESERVED.contains(k)) continue;
                e.put(k, kv.getValue());
            }
            e.putAll(env.variables());
            e.put("S2A_SELF_EXE", program);
            e.put("S2A_GLD_SETSID", "1");   // 只给顶层：跳板据此 setsid 并吃掉这个变量，子进程留在组里
            e.putAll(extra);
            return e;
        }

        public GlibcProcess start(LineSink sink, Signals signals) throws IOException {
            List<String> argv = argv();
            ProcessBuilder pb = new ProcessBuilder(argv).directory(cwd != null ? cwd : env.home()).redirectErrorStream(merge);
            pb.environment().clear();
            pb.environment().putAll(environment());
            ProcTree tree = new ProcTree(proc);
            Process p;
            int pid = -1;
            synchronized (START_LOCK) {
                p = pb.start();
                int self = tree.self();
                if (self > 0) pid = tree.findChild(self, argv, CLAIMED);
                if (pid > 0) CLAIMED.add(pid);
            }
            p.getOutputStream().close();   // 没有标准输入：guest 读 stdin 立刻 EOF，不会挂住
            GlibcProcess g = new GlibcProcess(p, pid, signals, sink);
            if (pid <= 0) g.emit("[GlibcProcess] 没认出顶层进程号（/proc 不可读或进程已退出），取消只能结束顶层进程");
            g.read(p.getInputStream(), false);
            if (!merge) g.read(p.getErrorStream(), true);
            if (cap > 0) {
                if (pid > 0) g.watch(tree, cap);
                else g.emit("[GlibcProcess] 认不出顶层进程号，进程数上限 " + cap + " 数不了");
            }
            return g;
        }
    }

    private final Process process;
    private final int pid;
    private final Signals signals;
    private final LineSink sink;
    private final List<Thread> readers = new ArrayList<>();
    private volatile boolean cancelled, released;
    private volatile String failure;

    private GlibcProcess(Process process, int pid, Signals signals, LineSink sink) {
        this.process = process;
        this.pid = pid;
        this.signals = signals;
        this.sink = sink;
    }

    /** 顶层进程号；没认出来是 -1。 */
    public int pid() { return pid; }

    public boolean cancelled() { return cancelled; }

    /** 本层判的失败原因（现只有进程数超上限）；没有为 null。 */
    public String failure() { return failure; }

    private void watch(ProcTree tree, int cap) {
        Thread t = new Thread(() -> {
            try {
                while (!released && !cancelled) {
                    List<Integer> g = tree.group(pid);
                    if (g.size() > cap) {
                        StringBuilder who = new StringBuilder();
                        for (int i = 0; i < Math.min(12, g.size()); i++) who.append(i > 0 ? " " : "").append(g.get(i)).append(':').append(tree.label(g.get(i)));
                        failure = "出包进程组同时存活 " + g.size() + " 个进程，超过上限 " + cap
                            + "（安卓 12+ 全机子进程上限 32，超了系统会静默杀进程），已整组取消；前 " + Math.min(12, g.size()) + " 个：" + who;
                        emit("[GlibcProcess] " + failure);
                        cancel();
                        return;
                    }
                    Thread.sleep(CAP_POLL_MS);
                }
            } catch (InterruptedException ignored) {
                // 退出
            }
        }, "glibc-cap");
        t.setDaemon(true);
        t.start();
    }

    private void emit(String text) {
        try {
            sink.line(true, text);
        } catch (RuntimeException ignored) {
            // 回调出错不影响进程
        }
    }

    private void read(InputStream in, boolean stderr) {
        Thread t = new Thread(() -> {
            try (BufferedReader r = new BufferedReader(new InputStreamReader(in, StandardCharsets.UTF_8))) {
                for (String l; (l = r.readLine()) != null; ) {
                    try {
                        sink.line(stderr, l);
                    } catch (RuntimeException ignored) {
                        // 回调出错也要把管道读空，否则 guest 写满管道会挂住
                    }
                }
            } catch (IOException ignored) {
                // 管道被关
            }
        }, "glibc-" + (stderr ? "err" : "out"));
        t.setDaemon(true);
        readers.add(t);
        t.start();
    }

    /** 等顶层退出并读完输出，返回退出码（被信号杀为 128+信号）。 */
    public int waitFor() throws InterruptedException {
        int rc = process.waitFor();
        for (Thread t : readers) t.join(DRAIN_MS);
        for (Thread t : readers) {
            if (t.isAlive()) { emit("[GlibcProcess] 顶层已退出，仍有进程占着输出管道，不再等它的输出"); break; }
        }
        synchronized (START_LOCK) { released = true; CLAIMED.remove(pid); }
        return rc;
    }

    /**
     * 取消：对顶层的进程组先 SIGSTOP 再 SIGKILL（顶层已退出、组里还剩孙进程也照杀），再 destroyForcibly；可重复调用。
     * waitFor 返回后进程号已释放，不再按它发信号。
     */
    public void cancel() {
        synchronized (this) {
            if (cancelled) return;
            cancelled = true;
        }
        synchronized (START_LOCK) {
            if (pid > 0 && !released) {
                signals.stopGroup(pid);
                signals.killGroup(pid);
            }
        }
        process.destroyForcibly();
    }
}
