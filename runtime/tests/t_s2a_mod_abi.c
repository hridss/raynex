// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// B2 宿主 ABI 跳板单测：合成 AArch64 函数（无游戏依赖）带站点原指令 ldr w8, [x19, #0x78]，
// 返回后立刻读取 w8、NZCV、v0、FPCR/FPSR、x0/x2/x3/x4/x5 与可见内存；回调主动破坏 w8/NZCV/v0–v7/x0–x15。
// 对照无插桩结果；去掉 w8 / NZCV / 向量保护的变体必须能被检出（去掉保护默认实现时本测试必红）。
#include "../src/s2a_mod_abi.h"

#include <stdio.h>
#include <string.h>
#if defined(__aarch64__)
#include <sys/mman.h>
#include <unistd.h>
#endif

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

#if defined(__aarch64__)
static int g_cb_calls;
static uint64_t g_ctx_seen;

static void abi_clobber(void *ctx) {
    g_cb_calls++;
    g_ctx_seen = (uint64_t)(uintptr_t)ctx;
    __asm__ volatile(
        "movz w8, #0x9999\n"
        "movi v0.4s, #0x3f\n"
        "movi v1.4s, #0x3f\n"
        "movi v2.4s, #0x3f\n"
        "movi v3.4s, #0x3f\n"
        "mov x0, #0x1111\n"
        "mov x1, #0x2222\n"
        "mov x2, #0x3333\n"
        "mov x3, #0x4444\n"
        "mov x4, #0x5555\n"
        "mov x5, #0x6666\n"
        "mov x6, #0x7777\n"
        "mov x7, #0x8888\n"
        "mov x8, #0x9999\n"
        "mov x9, #0xaaaa\n"
        "mov x10, #0xbbbb\n"
        "mov x11, #0xcccc\n"
        "mov x12, #0xdddd\n"
        "mov x13, #0xeeee\n"
        "mov x14, #0xf000\n"
        "mov x15, #0xf111\n"
        "mov x17, #0xf222\n"
        "cmp x0, x1\n"
        :
        :
        : "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15",
          "x17", "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7", "cc");
}
#endif

extern void probe_call(void (*fn)(void), void *out, void *base, uint64_t fl, const void *pat);

#if defined(__aarch64__)
__asm__(
    ".text\n"
    ".globl _probe_call\n"
    ".p2align 2\n"
    "_probe_call:\n"
    "  stp x19, x30, [sp, #-16]!\n"
    "  stp x20, x21, [sp, #-16]!\n"
    "  mov x20, x0\n"
    "  mov x19, x2\n"
    "  mov x0, x1\n"
    "  mov x9, x3\n"
    "  ldr q0, [x4]\n"
    "  mov x2, #0x2222\n"
    "  mov x3, #0x3333\n"
    "  mov x4, #0x4444\n"
    "  mov x5, #0x5a5a\n"
    "  msr nzcv, x9\n"
    "  blr x20\n"
    "  ldp x20, x21, [sp], #16\n"
    "  ldp x19, x30, [sp], #16\n"
    "  ret\n");
#endif

typedef struct __attribute__((aligned(16))) {
    uint32_t w8, pad;
    uint64_t nzcv;
    uint8_t q0[16];
    uint64_t fpcr, fpsr, x2, x3, x4, x5;
} out_t;

int main(void) {
    uint32_t br = 0;
    CHECK(s2a_mod_abi_branch(0x10000, 0x10000 + 0x100, &br) == 1 && br == (0x14000000u | 0x40u), "B 指令编码");
    CHECK(s2a_mod_abi_branch(0x10000, 0x10002, &br) == 0, "未对齐分支拒绝");
    CHECK(s2a_mod_abi_branch(0, 0x20000000, &br) == 0, "超出 ±128 MB 分支拒绝");

    s2a_mod_abi_blob b;
    CHECK(s2a_mod_abi_build(0xB9407A68u, 0x1111, 0x2222, 0x3333, S2A_MOD_ABI_DEFAULT, &b) == 1, "默认跳板生成");
    CHECK(b.n > 10 && b.n <= S2A_MOD_ABI_WORDS && b.w[0] == 0xB9407A68u, "首字为原指令");
    CHECK(s2a_mod_abi_build(0xB9407A68u, 0, 0, 0, S2A_MOD_ABI_DEFAULT, NULL) == 0, "空输出拒绝");

#if defined(__aarch64__)
    //   site: ldr w8, [x19, #0x78]
    //   back: str w8, [x0]; mrs x1, nzcv; str x1, [x0, #8]; str q0, [x0, #16];
    //         mrs x1, fpcr; str x1, [x0, #32]; mrs x1, fpsr; str x1, [x0, #40];
    //         str x2, [x0, #48]; str x3, [x0, #56]; str x4, [x0, #64]; str x5, [x0, #72]; ret
    static const uint32_t func[] = {
        0xB9407A68u,   // ldr w8, [x19, #0x78]
        0xB9000008u,   // str w8, [x0]
        0xD53B4201u,   // mrs x1, nzcv
        0xF9000401u,   // str x1, [x0, #8]
        0x3D800400u,   // str q0, [x0, #16]
        0xD53B4401u,   // mrs x1, fpcr
        0xF9001001u,   // str x1, [x0, #32]
        0xD53B4421u,   // mrs x1, fpsr
        0xF9001401u,   // str x1, [x0, #40]
        0xF9001802u,   // str x2, [x0, #48]
        0xF9001C03u,   // str x3, [x0, #56]
        0xF9002004u,   // str x4, [x0, #64]
        0xF9002405u,   // str x5, [x0, #72]
        0xD65F03C0u,   // ret
    };
    long pg = sysconf(_SC_PAGESIZE);
    uint8_t *m = mmap(NULL, (size_t)pg * 2, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    CHECK(m != MAP_FAILED, "mmap 两页");
    if (m != MAP_FAILED) {
        uint8_t *plain = m;
        uint8_t *inst = m + 0x100;
        uint8_t *tramp = m + 0x400;
        memcpy(plain, func, sizeof func);
        memcpy(inst, func, sizeof func);
        munmap(m + pg, (size_t)pg);
        CHECK(mprotect(m, (size_t)pg, PROT_READ | PROT_EXEC) == 0, "初始 RX");

        uint64_t ctx_marker = 0x5152535455565758ull;
        uint64_t x19base[20];
        memset(x19base, 0, sizeof x19base);
        ((uint32_t *)(void *)x19base)[0x78 / 4] = 0x12345678u;
        __attribute__((aligned(16))) uint64_t pat[2] = {0x0011223344556677ull, 0x8899aabbccddeeffull};
        uint64_t flags = 0x60000000ull;   // Z=1 C=1
        typedef void (*fn_t)(void);
        out_t o_plain, o_inst, o_bad_w8, o_bad_nzcv, o_bad_fp;
        (void)0;
        memset(&o_plain, 0, sizeof o_plain);
        memset(&o_inst, 0, sizeof o_inst);
        memset(&o_bad_w8, 0, sizeof o_bad_w8);
        memset(&o_bad_nzcv, 0, sizeof o_bad_nzcv);
        memset(&o_bad_fp, 0, sizeof o_bad_fp);

        probe_call((fn_t)(void *)plain, &o_plain, x19base, flags, pat);
        CHECK(o_plain.w8 == 0x12345678u && o_plain.nzcv == flags, "无插桩对照：w8 与 NZCV");
        CHECK(memcmp(o_plain.q0, pat, 16) == 0 && o_plain.x2 == 0x2222 && o_plain.x3 == 0x3333 &&
                  o_plain.x4 == 0x4444 && o_plain.x5 == 0x5a5a,
              "无插桩对照：q0 与 x2–x5");

        int patched = 0;
        for (int mode = 0; mode < 4; mode++) {
            CHECK(mprotect(m, (size_t)pg, PROT_READ | PROT_WRITE) == 0, "改可写页");
            const uint32_t fl = mode == 0   ? S2A_MOD_ABI_DEFAULT
                                : mode == 1 ? (S2A_MOD_ABI_KEEP_NZCV | S2A_MOD_ABI_KEEP_FP)
                                : mode == 2 ? (S2A_MOD_ABI_KEEP_W8 | S2A_MOD_ABI_KEEP_FP)
                                            : (S2A_MOD_ABI_KEEP_W8 | S2A_MOD_ABI_KEEP_NZCV);
            out_t *o = mode == 0 ? &o_inst : mode == 1 ? &o_bad_w8 : mode == 2 ? &o_bad_nzcv : &o_bad_fp;
            s2a_mod_abi_blob tb;
            s2a_mod_abi_build(func[0], (uint64_t)(uintptr_t)&ctx_marker, (uint64_t)(uintptr_t)&abi_clobber,
                              (uint64_t)(uintptr_t)(inst + 4), fl, &tb);
            CHECK(s2a_mod_abi_write(&tb, tramp, S2A_MOD_ABI_WORDS * 4u) == 1, "写跳板");
            if (!patched) {
                uint32_t w = 0;
                CHECK(s2a_mod_abi_branch((uint64_t)(uintptr_t)inst, (uint64_t)(uintptr_t)tramp, &w) == 1, "生成站点分支");
                *(uint32_t *)inst = w;
                s2a_mod_abi_flush(inst, 4);
                patched = 1;
            }
            CHECK(mprotect(m, (size_t)pg, PROT_READ | PROT_EXEC) == 0, "改可执行页");
            g_cb_calls = 0;
            g_ctx_seen = 0;
            probe_call((fn_t)(void *)inst, o, x19base, flags, pat);
            CHECK(g_cb_calls == 1 && g_ctx_seen == (uint64_t)(uintptr_t)&ctx_marker, "回调命中一次并拿到 ctx");
            if (mode == 0) {
                CHECK(o->w8 == o_plain.w8 && o->nzcv == o_plain.nzcv, "插桩后 w8/NZCV 与无插桩一致");
                CHECK(memcmp(o->q0, o_plain.q0, 16) == 0 && o->fpcr == o_plain.fpcr && o->fpsr == o_plain.fpsr,
                      "插桩后向量/FP 状态与无插桩一致");
                CHECK(o->x2 == 0x2222 && o->x3 == 0x3333 && o->x4 == 0x4444 && o->x5 == 0x5a5a,
                      "插桩后 x2–x5 保真");
            }
        }
        CHECK(o_bad_w8.w8 != o_plain.w8, "负对照：去掉 w8 保护会被检出");
        CHECK(o_bad_nzcv.nzcv != o_plain.nzcv, "负对照：去掉 NZCV 保护会被检出");
        CHECK(memcmp(o_bad_fp.q0, o_plain.q0, 16) != 0, "负对照：去掉向量保护会被检出");
        munmap(m, (size_t)pg);
    }
#else
    (void)probe_call;
#endif

    if (fails) { printf("✗ t_s2a_mod_abi：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_mod_abi\n");
    return 0;
}
