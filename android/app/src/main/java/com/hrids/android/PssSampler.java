package com.hrids.android;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.concurrent.Executors;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.TimeUnit;
import java.util.function.LongSupplier;

/** Samples anonymous RSS plus the allocated guest backing while the overlay is visible. */
final class PssSampler {
    static final long PERIOD_MS = 5000;
    interface Reader { String read(String path) throws IOException; }

    private final Reader reader;
    private final LongSupplier backingBytes;
    private final long periodMs;
    private volatile long latestKb = -1;
    private volatile long reads;
    private ScheduledExecutorService exec;

    PssSampler(Reader reader, LongSupplier backingBytes, long periodMs) {
        this.reader = reader;
        this.backingBytes = backingBytes;
        this.periodMs = periodMs;
    }

    static PssSampler forSelf(LongSupplier backingBytes) {
        return new PssSampler(path -> new String(Files.readAllBytes(Paths.get(path)), StandardCharsets.UTF_8),
                backingBytes, PERIOD_MS);
    }

    synchronized void start() {
        if (exec != null) return;
        latestKb = -1;
        ScheduledExecutorService worker = Executors.newSingleThreadScheduledExecutor(r -> {
            Thread t = new Thread(r, "s2a-pss");
            t.setDaemon(true);
            return t;
        });
        exec = worker;
        worker.scheduleWithFixedDelay(() -> publish(worker, readKb()), 0, periodMs, TimeUnit.MILLISECONDS);
    }

    synchronized void stop() {
        if (exec == null) return;
        exec.shutdownNow();
        exec = null;
    }

    long latestKb() { return latestKb; }
    long reads() { return reads; }

    private long readKb() {
        try {
            long anon = PerfBrief.anonKb(reader.read("/proc/self/status"));
            if (anon < 0) return -1;
            long bytes = backingBytes.getAsLong();
            return bytes < 0 ? -1 : Math.addExact(anon, bytes / 1024);
        } catch (IOException | RuntimeException | UnsatisfiedLinkError e) {
            return -1;
        }
    }

    private synchronized void publish(ScheduledExecutorService worker, long kb) {
        if (exec != worker) return;
        latestKb = kb;
        reads++;
    }
}
