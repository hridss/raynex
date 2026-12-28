// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// P0 spike（旷野之息 co-op 可行性验证）：把一份外部 AArch64 代码模块加载到可执行内存并调用，
// 读到游戏的主程序基址与玩家位置后打日志。这不是正式功能，验证完由方案文档决定去留。
//
// 只验证四件事：
//   ① 外部模块能 mmap 成可执行页并直接调用（游戏代码本来就原生执行，地址 = 宿主地址）；
//   ② s2a_main_base() 给出的主程序基址能与 BOTW 1.9.0 的固定地址换算；
//   ③ 模块能读 guest 内存（PlayerInfo -> 位置）；
//   ④ 调用点放在 s2a_frame_presented（渲染线程，只读），不涉及游戏线程 hook。
// 游戏线程每帧 hook 是下一步，不在本文件里。
#include "native.h"
#include "../include/s2a_docs.h"
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <sys/mman.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <libkern/OSCacheControl.h>
#endif

#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif

extern uint64_t s2a_main_base(void);
void s2a_coop_net_frame(const float pos[3]);   // P1 spike（s2a_coop_net.c）：state 包收发

typedef struct {
    uint64_t main_base;   // in：主程序基址（宿主地址）
    uint64_t out[4];      // out：位置 x/y/z 的位模式，out[3] = PlayerInfo 指针
    float remote[3];      // in：对端位置（s2a_coop_net.c 收到后写入）
    uint64_t scratch;     // in：mod 构造游戏参数用的可写缓冲区（宿主分配）
    uint64_t actor;       // out：mod 创建的替身 actor
    uint64_t dbg[4];      // out：creator / heap / params_vtable / create 返回值
    uint64_t vtable;      // out：actor 的 vtable（mod 校验存活）
    uint64_t shown;       // out：mod 已调用过 A_MATERIAL_GROUPS
} s2a_mod_ctx;

typedef void (*s2a_mod_fn)(s2a_mod_ctx *);

static void *g_p0_mod;
static s2a_mod_fn g_fn;
static s2a_mod_ctx g_ctx;
static int g_tried, g_frames, g_hooked;

void s2a_mod_set_remote(const float pos[3]);   // P2：网络线程收到对端位置后调用
void s2a_mod_set_remote(const float pos[3]) {
    g_ctx.remote[0] = pos[0];
    g_ctx.remote[1] = pos[1];
    g_ctx.remote[2] = pos[2];
}

static void load(void) {
    g_tried = 1;
    char path[1024];
    s2a_docs_path(path, sizeof path, "mods/coop.bin");
    int fd = open(path, O_RDONLY);
    if (fd < 0) { LOG("mod P0：没有 %s（errno=%d）", path, errno); return; }
    off_t n = lseek(fd, 0, SEEK_END);
    lseek(fd, 0, SEEK_SET);
    if (n <= 0 || n > (1 << 20)) { close(fd); LOG("mod P0：%s 大小不对（%lld）", path, (long long)n); return; }
    void *m = mmap(NULL, (size_t)n, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (m == MAP_FAILED) { close(fd); LOG("mod P0：mmap 可执行页失败（errno=%d）", errno); return; }
    size_t got = 0;
    while (got < (size_t)n) {
        ssize_t r = read(fd, (char *)m + got, (size_t)n - got);
        if (r <= 0) break;
        got += (size_t)r;
    }
    close(fd);
    if (got != (size_t)n) { munmap(m, (size_t)n); LOG("mod P0：读 %s 只到 %zu / %lld", path, got, (long long)n); return; }
    g_p0_mod = m;
    g_fn = (s2a_mod_fn)m;
    void *scratch = mmap(NULL, 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (scratch == MAP_FAILED) { LOG("mod P2：scratch 分配失败（errno=%d）", errno); g_ctx.scratch = 0; }
    else g_ctx.scratch = (uint64_t)(uintptr_t)scratch;
    LOG("mod P0：已加载 %s（%lld 字节 @ %p）", path, (long long)n, m);
}

// 在 BOTW 1.9.0 的 VFR::updateInterval 入口（实测 0x151d494）写 4 字节 B，跳到 main 附近的
// 一段 trampoline：执行原指令 → 调 mod → 回原函数 +4。只在原指令仍是实测的 ldr w8,[x19,#0x78] 时动手。
static void install_hook(uint64_t main) {
    uint64_t vfr = main + 0x151d494ULL;
    if (*(volatile uint32_t *)vfr != 0xB9407A68u) {
        LOG("mod P0：VFR 入口不是预期指令（%08x），不装 hook", *(volatile uint32_t *)vfr);
        return;
    }
    uint8_t *tramp = NULL;
    int64_t lim = 0x7800000;   // ±120 MB（B 指令范围 ±128 MB）
    for (int dir = 1; dir >= -1 && !tramp; dir -= 2) {
        for (int64_t off = 0x400000; off < lim; off += 0x10000) {
            uintptr_t want = (vfr + (int64_t)dir * off) & ~0xFFFULL;
            void *m = mmap((void *)want, 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC,
                           MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
            if (m != MAP_FAILED) { tramp = (uint8_t *)m; break; }
        }
    }
    if (!tramp) { LOG("mod P0：hook 找不到跳板地址（errno=%d）", errno); return; }
    uint32_t *c = (uint32_t *)tramp;
    uint64_t ctx = (uint64_t)(uintptr_t)&g_ctx, fn = (uint64_t)(uintptr_t)g_fn, back = vfr + 4;
    c[0] = 0xB9407A68u;   // ldr w8, [x19, #0x78]（原指令）
    c[1] = 0x58000120u;   // ldr x0, [pc, #0x24] -> T+40（ctx）
    c[2] = 0x58000150u;   // ldr x16, [pc, #0x28] -> T+48（mod）
    c[3] = 0xD10043FFu;   // sub sp, sp, #16
    c[4] = 0xF90003FEu;   // str x30, [sp]
    c[5] = 0xD63F0200u;   // blr x16
    c[6] = 0xF94003FEu;   // ldr x30, [sp]
    c[7] = 0x910043FFu;   // add sp, sp, #16
    c[8] = 0x14000000u | (uint32_t)(((back - ((uint64_t)(uintptr_t)tramp + 32)) >> 2) & 0x3FFFFFFu);   // b back
    c[10] = (uint32_t)ctx; c[11] = (uint32_t)(ctx >> 32);
    c[12] = (uint32_t)fn;  c[13] = (uint32_t)(fn >> 32);
#if defined(__APPLE__)
    sys_icache_invalidate(tramp, 0x1000);
#else
    __builtin___clear_cache((char *)tramp, (char *)tramp + 0x1000);
#endif
    uintptr_t page = vfr & ~0xFFFULL;
    if (mprotect((void *)page, 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC)) {
        LOG("mod P0：VFR 代码页改可写失败（errno=%d）", errno);
        munmap(tramp, 0x1000);
        return;
    }
    *(volatile uint32_t *)vfr = 0x14000000u | ((uint32_t)(((uint64_t)(uintptr_t)tramp - vfr) >> 2) & 0x3FFFFFFu);
#if defined(__APPLE__)
    sys_icache_invalidate((void *)vfr, 4);
#else
    __builtin___clear_cache((char *)vfr, (char *)vfr + 4);
#endif
    mprotect((void *)page, 0x1000, PROT_READ | PROT_EXEC);
    g_hooked = 1;
    LOG("mod P0：VFR hook 已装 vfr=%#llx tramp=%p", (unsigned long long)vfr, tramp);
}

// s2a_frame_presented 每帧调（渲染线程）。安装 hook 后 mod 由游戏线程每帧执行，这里只读结果打日志。
void s2a_mod_frame(void) {
    if (!g_tried) load();
    if (!g_fn) return;
    if (!g_hooked) {
        uint64_t main = s2a_main_base();
        if (!main) return;
        g_ctx.main_base = main;
        install_hook(main);
    }
    union { uint32_t u; float f; } x = { (uint32_t)g_ctx.out[0] }, y = { (uint32_t)g_ctx.out[1] }, z = { (uint32_t)g_ctx.out[2] };
    float pos[3] = { x.f, y.f, z.f };
    s2a_coop_net_frame(pos);
    if (++g_frames % 60) return;
    LOG("mod P0(gt)：main=%#llx pinfo=%#llx pos=(%.2f, %.2f, %.2f) actor=%#llx vt=%#llx remote=(%.2f, %.2f, %.2f) dbg=%#llx/%#llx/%#llx/%#llx",
        (unsigned long long)g_ctx.main_base, (unsigned long long)g_ctx.out[3], x.f, y.f, z.f,
        (unsigned long long)g_ctx.actor, (unsigned long long)g_ctx.vtable, g_ctx.remote[0], g_ctx.remote[1], g_ctx.remote[2],
        (unsigned long long)g_ctx.dbg[0], (unsigned long long)g_ctx.dbg[1],
        (unsigned long long)g_ctx.dbg[2], (unsigned long long)g_ctx.dbg[3]);
}
