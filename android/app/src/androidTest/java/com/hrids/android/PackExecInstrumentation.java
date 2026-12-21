// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Context;
import android.os.Bundle;
import android.util.Log;
import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import com.hrids.android.pack.AndroidSignals;
import com.hrids.android.pack.GlibcProcess;
import com.hrids.android.pack.PackEnv;

/**
 * 设备端出包执行层真机验收（在 App 进程里跑：untrusted_app、targetSdk 36，files/ 里的文件不能 execve）。
 * 输入由设备局先推到 App 自己的媒体目录 &lt;media&gt;/odpack/：rootfs-arm64.tar、dotnet-sdk.tar（纯 tar）、libs2a_execld.so、
 * hello/（hello.dll 等）。解到 files/odpack/{rf,dn}，垫片放 rf/usr/lib/s2a/（出包环境的位置）。
 * 用例：T10–T13（同 vivo 12-06 那组，改走 PackEnv / GlibcProcess）、guest 起 /system/bin/toybox（及剥预载的负对照）、
 * 取消后进程组清空（含被 init 收养的孙进程）。每个用例核 GlibcProcess 认出了顶层进程号。
 * 运行：am instrument -w com.hrids.android.test/com.hrids.android.PackExecInstrumentation；结果在 report / passed。
 */
public final class PackExecInstrumentation extends Instrumentation {
    private static final String TAG = "S2APACK";
    private final StringBuilder report = new StringBuilder();
    private boolean ok = true;

    @Override public void onCreate(Bundle arguments) { super.onCreate(arguments); start(); }

    private void log(String s) { Log.i(TAG, s); report.append(s).append('\n'); }

    private void verdict(boolean pass, String what) {
        log((pass ? "【过】" : "【红】") + what);
        if (!pass) ok = false;
    }

    @Override public void onStart() {
        try {
            run();
        } catch (Throwable t) {
            log("【红】异常 " + t);
            ok = false;
        }
        Bundle out = new Bundle();
        out.putString("report", report.toString());
        out.putBoolean("passed", ok);
        finish(ok ? Activity.RESULT_OK : Activity.RESULT_CANCELED, out);
    }

    private static final class Result {
        int rc, pid;
        final List<String> lines = Collections.synchronizedList(new ArrayList<>());
        String joined() { return String.join("|", lines); }
    }

    private Result exec(GlibcProcess.Command c) throws Exception {
        Result r = new Result();
        GlibcProcess p = c.env("DOTNET_SYSTEM_GLOBALIZATION_INVARIANT", "1").start((err, l) -> r.lines.add(l), new AndroidSignals());
        r.pid = p.pid();
        r.rc = p.waitFor();
        return r;
    }

    private void untar(File tar, File dir) throws Exception {
        dir.mkdirs();
        Process p = new ProcessBuilder("/system/bin/tar", "xf", tar.getPath(), "-C", dir.getPath(), "--exclude", "./dev")
            .redirectErrorStream(true).start();
        String o = new String(p.getInputStream().readAllBytes(), StandardCharsets.UTF_8).trim();
        log("解包 " + tar.getName() + " → " + dir + " rc=" + p.waitFor() + (o.isEmpty() ? "" : " out=" + o.substring(0, Math.min(300, o.length()))));
    }

    private static List<String> group(int pgid) throws IOException {
        List<String> out = new ArrayList<>();
        String[] names = new File("/proc").list();
        if (names == null) return out;
        for (String n : names) {
            if (n.isEmpty() || !n.chars().allMatch(Character::isDigit)) continue;
            String st;
            try {
                st = new String(Files.readAllBytes(new File("/proc/" + n + "/stat").toPath()), StandardCharsets.UTF_8);
            } catch (IOException e) {
                continue;
            }
            int close = st.lastIndexOf(')');
            String[] f = st.substring(close + 2).split(" ");
            if (Integer.parseInt(f[2]) == pgid)
                out.add("pid=" + n + " ppid=" + f[1] + " pgid=" + f[2] + " comm=" + st.substring(st.indexOf('(') + 1, close));
        }
        return out;
    }

    private void run() throws Exception {
        Context c = getTargetContext();
        File root = new File(c.getFilesDir(), "odpack"), rf = new File(root, "rf"), dn = new File(root, "dn");
        File in = new File(c.getExternalMediaDirs()[0], "odpack");
        log("App " + c.getPackageName() + " targetSdk=" + c.getApplicationInfo().targetSdkVersion + " apk=" + c.getApplicationInfo().sourceDir);
        if (!new File(rf, "usr/bin/bash").isFile()) untar(new File(in, "rootfs-arm64.tar"), rf);
        if (!new File(dn, "dotnet").isFile()) untar(new File(in, "dotnet-sdk.tar"), dn);
        File shim = new File(rf, "usr/lib/s2a/libs2a_execld.so");
        shim.getParentFile().mkdirs();
        Files.copy(new File(in, "libs2a_execld.so").toPath(), shim.toPath(), StandardCopyOption.REPLACE_EXISTING);
        File hello = new File(root, "hello");
        hello.mkdirs();
        for (String n : new String[] {"hello.dll", "hello.runtimeconfig.json", "hello.deps.json"})
            Files.copy(new File(in, "hello/" + n).toPath(), new File(hello, n).toPath(), StandardCopyOption.REPLACE_EXISTING);
        File ts = new File(root, "t.sh");
        Files.write(ts.toPath(), ("#!" + rf + "/usr/bin/bash\necho T6 shebang ok\n").getBytes(StandardCharsets.UTF_8));
        ts.setExecutable(true, false);
        log("垫片 " + shim + " " + shim.length() + " 字节");

        PackEnv env = PackEnv.resolve(PackEnv.LINKER64, new File(c.getApplicationInfo().sourceDir), rf,
            new File(root, "home"), new File(root, "tmp"), List.of(), List.of(dn));
        String bash = rf + "/usr/bin/bash", dotnet = dn + "/dotnet";

        Result r = exec(GlibcProcess.command(env, bash, "-c", rf + "/usr/bin/echo T10 ok; echo T10 PATH $(env echo env-ok); " + ts));
        log("T10 rc=" + r.rc + " pid=" + r.pid + " out=" + r.joined());
        verdict(r.rc == 0 && r.joined().equals("T10 ok|T10 PATH env-ok|T6 shebang ok") && r.pid > 0, "T10 直接执行 / PATH / shebang");

        r = exec(GlibcProcess.command(env, rf + "/usr/bin/python3", "-c",
            "import subprocess,os; print('T11', subprocess.run(['echo','sub-ok'],capture_output=True,text=True).stdout.strip(), "
                + "subprocess.run(['" + ts + "'],capture_output=True,text=True).stdout.strip()); "
                + "pid=os.posix_spawnp('true',['true'],os.environ); print('spawn status', os.waitpid(pid,0)[1])"));
        log("T11 rc=" + r.rc + " pid=" + r.pid + " out=" + r.joined());
        verdict(r.rc == 0 && r.joined().equals("T11 sub-ok T6 shebang ok|spawn status 0") && r.pid > 0, "T11 python subprocess / posix_spawnp");

        r = exec(GlibcProcess.command(env, dotnet, hello + "/hello.dll", rf + "/usr/bin/echo", "T12 child ok"));
        log("T12 rc=" + r.rc + " pid=" + r.pid + " out=" + r.joined());
        verdict(r.rc == 0 && r.joined().contains("CHILD rc=0 out=T12 child ok") && r.pid > 0, "T12 dotnet 起子进程");

        r = exec(GlibcProcess.command(env, bash, "-c", dotnet + " " + hello + "/hello.dll echo T13 grandchild ok"));
        log("T13 rc=" + r.rc + " pid=" + r.pid + " out=" + r.joined());
        verdict(r.rc == 0 && r.joined().contains("CHILD rc=0 out=T13 grandchild ok") && r.pid > 0, "T13 bash 起 dotnet 再起孙进程");

        r = exec(GlibcProcess.command(env, bash, "-c", "/system/bin/toybox echo toybox-ok; echo rc=$?"));
        log("TB rc=" + r.rc + " pid=" + r.pid + " out=" + r.joined());
        verdict(r.rc == 0 && r.joined().equals("toybox-ok|rc=0") && r.pid > 0, "guest 起 /system/bin/toybox（垫片剥 glibc 预载）");
        r = exec(GlibcProcess.command(env, bash, "-c", "env -u S2A_LDSO /system/bin/toybox echo neg-should-fail 2>&1; echo rc=$?"));
        log("TBN rc=" + r.rc + " pid=" + r.pid + " out=" + r.joined());
        verdict(!r.joined().contains("neg-should-fail|rc=0"), "负对照：垫片不介入（没设 S2A_LDSO）时 toybox 带着 glibc 预载起不来");

        Result k = new Result();
        GlibcProcess p = GlibcProcess.command(env, bash, "-c", "sleep 300 & (sleep 300 &); echo started; wait")
            .start((err, l) -> k.lines.add(l), new AndroidSignals());
        for (int i = 0; i < 100 && !k.lines.contains("started"); i++) Thread.sleep(100);
        Thread.sleep(500);
        int pg = p.pid();
        List<String> before = group(pg);
        log("取消前 顶层 pid=" + pg + " 组成员 " + before.size() + "：" + before);
        long t0 = System.nanoTime();
        p.cancel();
        int rc = p.waitFor();
        Thread.sleep(500);
        List<String> after = group(pg);
        log("取消后 rc=" + rc + " 用时 " + (System.nanoTime() - t0) / 1_000_000 + " ms 组成员 " + after.size() + "：" + after + " 输出=" + k.joined());
        boolean adopted = false;
        // guest 进程都经 linker64 起，comm 一律是 linker64（vivo 12-06 实测），按 ppid=1 认父进程先退出、被 init 收养的那个
        for (String m : before) if (m.contains(" ppid=1 ")) adopted = true;
        verdict(pg > 0 && before.size() >= 3 && adopted && after.isEmpty(), "取消后进程组清空（含父进程先退出的 sleep）");
    }
}
