// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// B2 通用宿主 ABI 跳板（与游戏无关）：把站点原指令换成 B 到本跳板；跳板先执行原指令一次，
// 保存原现场（x0–x15、x17、x18、x30、w8/x8、NZCV、FPCR/FPSR、v0–v31）后调用宿主回调 fn(ctx)，
// 恢复现场（原指令结果不被恢复前值覆盖），再跳回原路径 back。x16（IP0）为 veneer 规定的临时寄存器，
// 最后一条 br x16 会占用它；其余活跃状态全部保真。
//
// 只生成机器码字，不 mmap；映射/权限与站点改写由调用方（宿主装载器或合成模块测试）负责。
#ifndef S2A_MOD_ABI_H
#define S2A_MOD_ABI_H

#include <stddef.h>
#include <stdint.h>

#define S2A_MOD_ABI_KEEP_W8 1u     // 保真原指令写入的 w8/x8（去掉必须红）
#define S2A_MOD_ABI_KEEP_NZCV 2u   // 保真条件标志
#define S2A_MOD_ABI_KEEP_FP 4u     // 保真 v0–v31 与 FPCR/FPSR
#define S2A_MOD_ABI_DEFAULT (S2A_MOD_ABI_KEEP_W8 | S2A_MOD_ABI_KEEP_NZCV | S2A_MOD_ABI_KEEP_FP)

#define S2A_MOD_ABI_WORDS 120u     // 生成的跳板最多 120 个 32 位字（含字面量），120 × 4 = 480 字节

typedef struct {
    uint32_t w[S2A_MOD_ABI_WORDS];
    size_t n;
} s2a_mod_abi_blob;

// 生成跳板到 blob（不 mmap）。flags = S2A_MOD_ABI_*（默认 DEFAULT）。返回 1 成功，0 参数/容量错误。
int s2a_mod_abi_build(uint32_t orig, uint64_t ctx, uint64_t fn, uint64_t back, uint32_t flags, s2a_mod_abi_blob *out);

// 生成站点改写 B 指令（from → to，±128 MB 内且 4 字节对齐）；返回 1 成功，0 越界/未对齐。
int s2a_mod_abi_branch(uint64_t from, uint64_t to, uint32_t *out);

// 把跳板拷进已映射的可执行页并刷新指令缓存；返回 1 成功。
int s2a_mod_abi_write(const s2a_mod_abi_blob *b, void *dst, size_t cap);

// 改写可执行页里的指令后刷新指令缓存（Apple Silicon 需要；否则可能执行旧指令）。
void s2a_mod_abi_flush(void *addr, size_t len);

#endif
