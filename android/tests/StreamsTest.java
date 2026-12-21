package com.hrids.android;

import android.os.Build;
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Arrays;

/**
 * Streams 的版本判断两边（宿主 JDK，android.os.Build 是替身）：
 *   API 33+ 必须调 InputStream 自己的 readAllBytes / readNBytes / transferTo（14+ 上走的就是改动前的那句调用）；
 *   API 30–32 一次都不许碰这三个方法（安卓 11–12 上没有，调了就 NoSuchMethodError），结果要与 JDK 原方法逐字节相同。
 * 期望值由 JDK 自己的 InputStream 方法算（不经被测代码）。
 */
public final class StreamsTest {
    private static void check(boolean value, String what) { if (!value) throw new AssertionError(what); }

    /** 记下三个 API 33 方法有没有被调；forbid = 模拟安卓 11–12：一调就抛。每次 read 最多给 7 字节，逼出短读。 */
    static final class Probe extends InputStream {
        final InputStream in; final boolean forbid; int newApiCalls;
        Probe(byte[] data, boolean forbid) { in = new ByteArrayInputStream(data); this.forbid = forbid; }
        @Override public int read() throws IOException { return in.read(); }
        @Override public int read(byte[] b, int off, int len) throws IOException { return in.read(b, off, Math.min(len, 7)); }
        private void newApi(String name) { newApiCalls++; if (forbid) throw new NoSuchMethodError("InputStream." + name + " before API 33"); }
        @Override public byte[] readAllBytes() throws IOException { newApi("readAllBytes"); return in.readAllBytes(); }
        @Override public byte[] readNBytes(int len) throws IOException { newApi("readNBytes"); return in.readNBytes(len); }
        @Override public long transferTo(OutputStream out) throws IOException { newApi("transferTo"); return in.transferTo(out); }
    }

    public static void main(String[] args) throws Exception {
        byte[] data = new byte[20_011];
        for (int i = 0; i < data.length; i++) data[i] = (byte) (i * 31 + 7);
        int[] limits = {0, 1, 7, 8192, 8193, data.length - 1, data.length, data.length + 1, Integer.MAX_VALUE};
        int cases = 0;
        for (int api : new int[] {30, 32, 33, 36}) {
            Build.VERSION.SDK_INT = api;
            boolean modern = api >= 33;
            Probe p = new Probe(data, !modern);
            check(Arrays.equals(Streams.readAllBytes(p), new ByteArrayInputStream(data).readAllBytes()), "readAllBytes bytes, API " + api);
            check(p.newApiCalls == (modern ? 1 : 0), "readAllBytes branch, API " + api + ": " + p.newApiCalls);
            cases++;
            for (int n : limits) {
                p = new Probe(data, !modern);
                byte[] got = Streams.readNBytes(p, n);
                check(Arrays.equals(got, new ByteArrayInputStream(data).readNBytes(n)), "readNBytes(" + n + ") bytes, API " + api);
                check(p.newApiCalls == (modern ? 1 : 0), "readNBytes branch, API " + api);
                cases++;
            }
            p = new Probe(data, !modern);
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            long copied = Streams.transferTo(p, out);
            check(copied == data.length && Arrays.equals(out.toByteArray(), data), "transferTo bytes / count, API " + api);
            check(p.newApiCalls == (modern ? 1 : 0), "transferTo branch, API " + api);
            cases++;
            boolean thrown = false;
            try { Streams.readNBytes(new Probe(data, !modern), -1); } catch (IllegalArgumentException expected) { thrown = true; }
            check(thrown, "readNBytes(-1) throws IllegalArgumentException, API " + api);
            cases++;
        }
        System.out.println("PASS: Streams API 30 / 32 own loop, API 33 / 36 InputStream method; " + cases + " cases");
    }
}
