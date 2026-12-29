// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
// 每局使用新的合成映像，保留上一局 RX 页，重放旧入口。用名册查询暂停真实 VFR 回调。
#include <assert.h>
#include <dispatch/dispatch.h>
#include <pthread.h>
#include <stdatomic.h>
#define s2a_coop_net_roster fixture_roster
#define s2a_coop_net_prepare fixture_prepare
#define s2a_coop_net_stop fixture_stop
#include "../adapter.c"

static dispatch_semaphore_t entered, resume_frame, unloading, stopped;
static atomic_int reads, pause_frame, stops;
static int prepares;
void fixture_prepare(void) { prepares++; }
void fixture_stop(void) { stops++; }
void coop_hud_publish(const coop_hud *hud) { (void)hud; }
const s2a_coop_roster *fixture_roster(void) {
    reads++;
    if (atomic_exchange(&pause_frame, 0)) {
        // 模拟回调留给下一帧的对象。卸载线程不能访问它们指向的游戏内存。
        g_hit_restore_r = g_p2_actor = g_main_cache;
        g_enemy_n = g_frames = 1;
        dispatch_semaphore_signal(entered);
        dispatch_semaphore_wait(resume_frame, DISPATCH_TIME_FOREVER);
    }
    return NULL;
}

static int contains(const s2a_mod_mem *mem, uint64_t p, size_t n) {
    return p >= mem->win_base && p + n > p && p + n <= mem->win_base + mem->win_size;
}
static int read_mem(const s2a_mod_mem *mem, uint64_t p, void *out, size_t n) {
    if (!contains(mem, p, n)) return 0;
    memcpy(out, (void *)p, n);
    return 1;
}
static int write_mem(const s2a_mod_mem *mem, uint64_t p, const void *data, size_t n) {
    if (!contains(mem, p, n)) return 0;
    memcpy((void *)p, data, n);
    return 1;
}

// 合成入口执行原来的 ldr w8, [x19, #0x78]，跳板返回后直接 ret。
static void *frame(void *entry) {
    uint32_t data[32] = {0};
    __asm__ volatile("mov x19, %0\n blr %1" :: "r"(data), "r"(entry) : "x8", "x16", "x19", "x30", "memory");
    return NULL;
}

static void *unload(void *unused) {
    (void)unused;
    dispatch_semaphore_signal(unloading);
    botw_uninstall();
    dispatch_semaphore_signal(stopped);
    return NULL;
}

int main(void) {
    alarm(15);
    entered = dispatch_semaphore_create(0);
    resume_frame = dispatch_semaphore_create(0);
    unloading = dispatch_semaphore_create(0);
    stopped = dispatch_semaphore_create(0);
    setenv("S2A_COOP_CONFIG", "/dev/null", 1);
    setenv("S2A_COOP_PEER", "127.0.0.1:47000", 1);
    setenv("S2A_COOP_CODE", "fixture", 1);
    const size_t size = 0x2400000;
    void *maps[3], *entries[3];
    char why[160];
    for (int i = 0; i < 3; ++i) {
        maps[i] = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
        assert(maps[i] != MAP_FAILED);
        uint64_t base = (uintptr_t)maps[i];
        s2a_mod_mem mem = {.main_base = base + 0x200000, .main_size = size - 0x200000,
                           .win_base = base, .win_size = size, .workspace = base,
                           .workspace_size = 0x8000, .text_size = BOTW_VFR_OFF + 8,
                           .in_window = contains, .read = read_mem, .write = write_mem};
        uint32_t *entry = entries[i] = (void *)(mem.main_base + BOTW_VFR_OFF);
        entry[0] = BOTW_VFR_ORIG;
        entry[1] = 0xd65f03c0;
        if (i == 1) {
            unsetenv("S2A_COOP_CODE");
            assert(botw_install(&mem, why, sizeof why) != 0 && entry[0] == BOTW_VFR_ORIG);
            setenv("S2A_COOP_CODE", "next", 1);
        }
        assert(!botw_install(&mem, why, sizeof why) && prepares == i + 1);
        assert(!mprotect((void *)mem.main_base, mem.main_size, PROT_READ | PROT_EXEC));
        for (int j = 0; j < i; ++j) frame(entries[j]);
        assert(reads == 3 * i && !g_tramp_live);
        assert(!g_hit_restore_r && !g_enemy_n && !g_p2_actor && !g_frames);

        pthread_t game, closing;
        // 同一个游戏入口可由不同宿主线程先后执行，每次有效帧都要处理。
        assert(!pthread_create(&game, NULL, frame, entry));
        pthread_join(game, NULL);
        frame(entry);
        assert(reads == 3 * i + 2);
        pause_frame = 1;
        assert(!pthread_create(&game, NULL, frame, entry));
        dispatch_semaphore_wait(entered, DISPATCH_TIME_FOREVER);
        assert(!pthread_create(&closing, NULL, unload, NULL));
        dispatch_semaphore_wait(unloading, DISPATCH_TIME_FOREVER);
        assert(dispatch_semaphore_wait(stopped, dispatch_time(DISPATCH_TIME_NOW, 50000000)) != 0);
        assert(stops == i);
        frame(entry);
        assert(reads == 3 * i + 3);
        dispatch_semaphore_signal(resume_frame);
        pthread_join(game, NULL);
        pthread_join(closing, NULL);
        assert(dispatch_semaphore_wait(stopped, DISPATCH_TIME_NOW) == 0 && stops == i + 1);
        frame(entry);
        assert(reads == 3 * i + 3);
    }
    for (int i = 0; i < 3; ++i) munmap(maps[i], size);
    puts("ok   三次装卸，卸载等待在途帧，停用、换局后旧跳板均无游戏回调");
}
