// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_mod_abi.h"

#include <string.h>
#if defined(__APPLE__)
#include <libkern/OSCacheControl.h>
#endif

// 帧布局（相对 sub 后的 sp，16 字节对齐）：
//   0x000..0x1ff  q0–q31（32 × 16 B，stp/ldp q，imm7 以 16 缩放）
//   0x200..0x278  x0–x15（逐个 str/ldr，imm12 以 8 缩放）
//   0x280 x17, 0x288 x18, 0x290 x30, 0x298 NZCV, 0x2a0 FPCR, 0x2a8 FPSR
//   0x2c0 帧大小（704 B，16 的倍数）
#define FRAME 0x2C0u
#define OFF_X(i) (0x200u + 8u * (unsigned)(i))

#define ENC_LOCAL_CTX 0u   // 之后由字面量槽位的字数确定

static uint32_t enc_ldr_lit(int rt, size_t from_word, size_t to_word) {
    long diff = (long)to_word - (long)from_word;
    return 0x58000000u | (((uint32_t)(diff & 0x7ffff)) << 5) | (uint32_t)rt;
}

static uint32_t enc_stp_q(size_t off, int rt, int rt2) {
    unsigned imm7 = (unsigned)(off / 16u);
    return 0xAD000000u | (imm7 << 15) | ((uint32_t)rt2 << 10) | (31u << 5) | (uint32_t)rt;
}

static uint32_t enc_ldp_q(size_t off, int rt, int rt2) {
    unsigned imm7 = (unsigned)(off / 16u);
    return 0xAD400000u | (imm7 << 15) | ((uint32_t)rt2 << 10) | (31u << 5) | (uint32_t)rt;
}

static uint32_t enc_str_x(size_t off, int rt) {
    return 0xF9000000u | ((uint32_t)(off / 8u) << 10) | (31u << 5) | (uint32_t)rt;
}

static uint32_t enc_ldr_x(size_t off, int rt) {
    return 0xF9400000u | ((uint32_t)(off / 8u) << 10) | (31u << 5) | (uint32_t)rt;
}

static uint32_t enc_sub_sp(unsigned imm) { return 0xD10003FFu | ((imm & 0xfffu) << 10); }
static uint32_t enc_add_sp(unsigned imm) { return 0x910003FFu | ((imm & 0xfffu) << 10); }

#define INS_BLR_X16 0xD63F0200u
#define INS_BR_X16 0xD61F0200u
#define INS_MRS(rt, sys) (0xD53B4000u | ((uint32_t)(sys) << 0) | (uint32_t)(rt))
#define INS_MSR(rt, sys) (0xD51B4000u | ((uint32_t)(sys) << 0) | (uint32_t)(rt))
// nzcv=0x4200, fpcr=0x4400, fpsr=0x4420（已并入 0x4000 基址里：syst 编码低 15 位）
#define SYS_NZCV 0x4200u
#define SYS_FPCR 0x4400u
#define SYS_FPSR 0x4420u

typedef struct {
    s2a_mod_abi_blob *b;
    int full;
} emit;

static void put(emit *e, uint32_t w) {
    if (e->b->n < S2A_MOD_ABI_WORDS) e->b->w[e->b->n++] = w;
}

int s2a_mod_abi_build(uint32_t orig, uint64_t ctx, uint64_t fn, uint64_t back, uint32_t flags, s2a_mod_abi_blob *out) {
    if (!out) return 0;
    memset(out, 0, sizeof *out);
    emit e = {out, 0};
    put(&e, orig);   // 1) 先执行被换掉的原指令（结果留在寄存器/标志里）
    if (out->n != 1) return 0;

    // 2) 保存现场（在 orig 之后，保证 orig 的结果被保存而不是被恢复覆盖）
    put(&e, enc_sub_sp(FRAME));
    if (flags & S2A_MOD_ABI_KEEP_FP) {
        for (int q = 0; q < 32; q += 2) put(&e, enc_stp_q((size_t)q * 16u, q, q + 1));
    }
    for (int r = 0; r < 16; r++) {
        if (r == 8 && !(flags & S2A_MOD_ABI_KEEP_W8)) continue;
        put(&e, enc_str_x(OFF_X(r), r));
    }
    put(&e, enc_str_x(0x280, 17));
    put(&e, enc_str_x(0x288, 18));
    put(&e, enc_str_x(0x290, 30));
    if (flags & S2A_MOD_ABI_KEEP_NZCV) {
        put(&e, INS_MRS(16, SYS_NZCV));
        put(&e, enc_str_x(0x298, 16));
    }
    if (flags & S2A_MOD_ABI_KEEP_FP) {
        put(&e, INS_MRS(16, SYS_FPCR));
        put(&e, enc_str_x(0x2A0, 16));
        put(&e, INS_MRS(16, SYS_FPSR));
        put(&e, enc_str_x(0x2A8, 16));
    }

    // 3) 调用 fn(ctx)：两条字面量装载 + blr（字面量槽位在代码末尾回填）
    size_t l_ctx_word = out->n;
    put(&e, 0);   // ldr x0, [pc, #..] -> ctx
    size_t l_fn_word = out->n;
    put(&e, 0);   // ldr x16, [pc, #..] -> fn
    put(&e, INS_BLR_X16);

    // 4) 恢复现场（原指令结果优先；nzcv 在最后一步恢复）
    if (flags & S2A_MOD_ABI_KEEP_FP) {
        put(&e, enc_ldr_x(0x2A8, 16));
        put(&e, INS_MSR(16, SYS_FPSR));
        put(&e, enc_ldr_x(0x2A0, 16));
        put(&e, INS_MSR(16, SYS_FPCR));
        for (int q = 0; q < 32; q += 2) put(&e, enc_ldp_q((size_t)q * 16u, q, q + 1));
    }
    for (int r = 0; r < 16; r++) {
        if (r == 8 && !(flags & S2A_MOD_ABI_KEEP_W8)) continue;
        put(&e, enc_ldr_x(OFF_X(r), r));
    }
    put(&e, enc_ldr_x(0x280, 17));
    put(&e, enc_ldr_x(0x288, 18));
    put(&e, enc_ldr_x(0x290, 30));
    if (flags & S2A_MOD_ABI_KEEP_NZCV) {
        put(&e, enc_ldr_x(0x298, 16));
        put(&e, INS_MSR(16, SYS_NZCV));
    }
    put(&e, enc_add_sp(FRAME));
    size_t br_word = out->n;
    put(&e, 0);   // ldr x16, [pc, #..] -> back
    put(&e, INS_BR_X16);

    // 5) 字面量（8 字节对齐）
    while (out->n & 1u) put(&e, 0);
    size_t a_ctx = out->n;
    put(&e, (uint32_t)(ctx & 0xffffffffu));
    put(&e, (uint32_t)(ctx >> 32));
    size_t a_fn = out->n;
    put(&e, (uint32_t)(fn & 0xffffffffu));
    put(&e, (uint32_t)(fn >> 32));
    size_t a_back = out->n;
    put(&e, (uint32_t)(back & 0xffffffffu));
    put(&e, (uint32_t)(back >> 32));
    if (out->n > S2A_MOD_ABI_WORDS) return 0;

    out->w[l_ctx_word] = enc_ldr_lit(0, l_ctx_word, a_ctx);
    out->w[l_fn_word] = enc_ldr_lit(16, l_fn_word, a_fn);
    out->w[br_word] = enc_ldr_lit(16, br_word, a_back);
    return 1;
}

int s2a_mod_abi_branch(uint64_t from, uint64_t to, uint32_t *out) {
    if (!out || (from & 3u) || (to & 3u)) return 0;
    int64_t d = (int64_t)to - (int64_t)from;
    int64_t imm = d / 4;
    if (imm < -(1ll << 25) || imm >= (1ll << 25)) return 0;
    *out = 0x14000000u | ((uint32_t)imm & 0x03ffffffu);
    return 1;
}

void s2a_mod_abi_flush(void *addr, size_t len) {
    if (!addr || !len) return;
#if defined(__APPLE__)
    sys_icache_invalidate(addr, len);
#else
    __builtin___clear_cache((char *)addr, (char *)addr + len);
#endif
}

int s2a_mod_abi_write(const s2a_mod_abi_blob *b, void *dst, size_t cap) {
    if (!b || !dst || b->n == 0 || b->n > S2A_MOD_ABI_WORDS || cap < b->n * 4u) return 0;
    memcpy(dst, b->w, b->n * 4u);
    s2a_mod_abi_flush(dst, b->n * 4u);
    return 1;
}
