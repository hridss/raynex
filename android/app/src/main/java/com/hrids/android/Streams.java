package com.hrids.android;

import android.os.Build;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * InputStream 的 readAllBytes / readNBytes / transferTo 在安卓上是 API 33 才有（安卓 11–12 调用即 NoSuchMethodError）。
 * 33 起照调原方法；更早的系统自己按同一语义读：readNBytes 读到 n 字节或流尾为止，transferTo 读到流尾、返回拷了多少字节。
 */
public final class Streams {
    private Streams() {}

    public static byte[] readAllBytes(InputStream in) throws IOException {
        if (Build.VERSION.SDK_INT >= 33) return in.readAllBytes();
        return readNBytes(in, Integer.MAX_VALUE);
    }

    public static byte[] readNBytes(InputStream in, int len) throws IOException {
        if (Build.VERSION.SDK_INT >= 33) return in.readNBytes(len);
        if (len < 0) throw new IllegalArgumentException("len < 0");
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] buffer = new byte[8192];
        int left = len;
        while (left > 0) {
            int n = in.read(buffer, 0, Math.min(buffer.length, left));
            if (n < 0) break;
            out.write(buffer, 0, n);
            left -= n;
        }
        return out.toByteArray();
    }

    public static long transferTo(InputStream in, OutputStream out) throws IOException {
        if (Build.VERSION.SDK_INT >= 33) return in.transferTo(out);
        byte[] buffer = new byte[8192];
        long total = 0;
        for (int n; (n = in.read(buffer)) >= 0; total += n) out.write(buffer, 0, n);
        return total;
    }
}
