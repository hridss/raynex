// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
// mutex_timedlock.h 单测：拿到锁 / 超时两种结局 + 不空转。期望值只由用例自己的时序推出，不读被测实现。
//   ① 锁空闲、截止时刻已过 → 0（POSIX：能立即拿到就不看截止时刻）
//   ② 别的线程一直持锁（等本线程判完才放）、截止 +100 ms → ETIMEDOUT；返回后墙钟不早于截止；
//      等待线程 CPU 时间 < 20 ms（忙等会接近 100 ms）。
//      截止时刻按 POSIX 是墙钟（CLOCK_REALTIME），墙钟会被校时往前 / 往后拨：12-08 门禁机上被测函数已按墙钟判到期，
//      用例紧接着再读墙钟却早于截止（整个用例 0.6 s 就红了，不是负载拖慢）。所以每次尝试同时记墙钟与单调钟的
//      走时，墙钟比单调钟少走 > 2 ms 视为这次尝试里墙钟被往回拨过，「早于截止」不可判，换一次重试（最多 8 次，
//      次次被拨才红）；往前拨和读数间停顿只会让墙钟多走，不跳过。
//      不设「不晚于截止 +X ms」的墙钟上限：负载停顿会让它假红；持锁线程一直不放，不会超时的实现会卡住，
//      由 mutex_timedlock_test.py 给整个程序的 30 s 上限杀掉而红
//   ③ 别的线程持锁 50 ms 后释放、截止 +60 s → 0；拿到用时（单调钟）≥ 50 ms。「远早于截止」不卡墙钟：截止定在 60 s，
//      长过 30 s 上限——释放后拿不到、要睡到截止才回的实现会被那个上限杀掉而红
//   ④ 递归锁本线程已持有 → 0（适配层 g_mu 的用法）
#include "mutex_timedlock.h"
#include <assert.h>
#include <stdio.h>
#include <unistd.h>

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static volatile int g_locked, g_release;
static long long g_hold_ms;   // < 0：一直持锁，等 g_release

static long long ns_of(const struct timespec *t) { return (long long)t->tv_sec * 1000000000LL + t->tv_nsec; }
static long long now_ns(clockid_t c) { struct timespec t; clock_gettime(c, &t); return ns_of(&t); }
static struct timespec after_ms(long long ms) {
    long long v = now_ns(CLOCK_REALTIME) + ms * 1000000LL;
    struct timespec t = {(time_t)(v / 1000000000LL), (long)(v % 1000000000LL)};
    return t;
}

static void *holder(void *arg) {
    (void)arg;
    assert(pthread_mutex_lock(&g_mu) == 0);
    g_locked = 1;
    if (g_hold_ms < 0) {
        while (!g_release) usleep(1000);
    } else {
        struct timespec ts = {(time_t)(g_hold_ms / 1000), (long)(g_hold_ms % 1000) * 1000000L};
        nanosleep(&ts, NULL);
    }
    assert(pthread_mutex_unlock(&g_mu) == 0);
    return NULL;
}

static pthread_t start_holder(long long hold_ms) {
    pthread_t t;
    g_locked = 0;
    g_release = 0;
    g_hold_ms = hold_ms;
    assert(pthread_create(&t, NULL, holder, NULL) == 0);
    while (!g_locked) usleep(100);
    return t;
}

int main(void) {
    // ①
    struct timespec past = after_ms(-1000);
    assert(s2a_mutex_timedlock(&g_mu, &past) == 0);
    assert(pthread_mutex_unlock(&g_mu) == 0);
    printf("① 空闲锁 + 过期截止：rc=0\n");

    // ②
    int judged = 0;
    for (int attempt = 1; attempt <= 8 && !judged; attempt++) {
        pthread_t t = start_holder(-1);
        long long rt0 = now_ns(CLOCK_REALTIME), mono0 = now_ns(CLOCK_MONOTONIC);
        struct timespec dl = after_ms(100);
        long long cpu0 = now_ns(CLOCK_THREAD_CPUTIME_ID);
        int rc = s2a_mutex_timedlock(&g_mu, &dl);
        long long cpu = now_ns(CLOCK_THREAD_CPUTIME_ID) - cpu0;
        long long mono1 = now_ns(CLOCK_MONOTONIC), rt1 = now_ns(CLOCK_REALTIME);   // 单调钟读在墙钟里侧：读之间的停顿只让差为正
        g_release = 1;
        pthread_join(t, NULL);
        long long skew = (rt1 - rt0) - (mono1 - mono0), late = rt1 - ns_of(&dl);
        printf("② 第 %d 次 他人持锁、截止 +100 ms：rc=%d（ETIMEDOUT=%d） 超过截止 %.2f ms 等待线程 CPU %.2f ms "
               "墙钟比单调钟多走 %.2f ms\n", attempt, rc, ETIMEDOUT, late / 1e6, cpu / 1e6, skew / 1e6);
        fflush(stdout);
        assert(rc == ETIMEDOUT);
        assert(cpu < 20000000LL);
        if (skew < -2000000LL) continue;   // 墙钟被往回拨过：这次「早于截止」不可判；往前拨 / 停顿只会让 late 更大，不会假红
        assert(late >= 0);
        judged = 1;
    }
    assert(judged);

    // ③
    long long t0 = now_ns(CLOCK_MONOTONIC);
    pthread_t t = start_holder(50);
    struct timespec dl = after_ms(60000);
    int rc = s2a_mutex_timedlock(&g_mu, &dl);
    long long waited = now_ns(CLOCK_MONOTONIC) - t0;
    printf("③ 他人持锁 50 ms 后释放、截止 +60 s：rc=%d 拿到用时 %.2f ms\n", rc, waited / 1e6);
    assert(rc == 0);
    assert(waited >= 50000000LL);
    assert(pthread_mutex_unlock(&g_mu) == 0);
    pthread_join(t, NULL);

    // ④
    pthread_mutexattr_t a;
    pthread_mutex_t rmu;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&rmu, &a);
    assert(pthread_mutex_lock(&rmu) == 0);
    dl = after_ms(10);
    rc = s2a_mutex_timedlock(&rmu, &dl);
    printf("④ 递归锁本线程已持有：rc=%d\n", rc);
    assert(rc == 0);
    pthread_mutex_unlock(&rmu);
    pthread_mutex_unlock(&rmu);
    puts("mutex_timedlock 单测通过");
    return 0;
}
