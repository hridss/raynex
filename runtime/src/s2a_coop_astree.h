// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// 旷野之息 co-op 动作树（协议 29 / 129 的 SWCA 数据报，SavageWind-Coop CoopAsTree / CoopAsTreePacket 兼容）：
//   发送端把本机玩家 AS 控制器的输入表（20 个 float、11 个字符串、向量、Bool、Charge/Combo、速度）和
//   5 槽 × 3 层的 AS 索引 / 重启计数发出去；接收端把输入写进替身的同一张表，并按 coop_astree.dat 的名字播 AS。
#ifndef S2A_COOP_ASTREE_H
#define S2A_COOP_ASTREE_H

#include <stddef.h>
#include <stdint.h>
#include "s2a_coop_proto.h"

#define S2A_COOP_ASTREE_MAGIC 0x41435753u   // "SWCA"（小端）
#define S2A_COOP_ASTREE_SIZE 288u
#define S2A_COOP_ASTREE_WIRE 296u           // 288 + 8 字节 tag
#define S2A_COOP_AS_NAME_COUNT 400u         // 1 + 玩家 AS 名（coop_astree.dat 第一表）
#define S2A_COOP_AS_STRING_COUNT 126u       // 1 + 字符串选择器用到的 case 串（第二表）
#define S2A_COOP_ASIN_FLOATS 20u
#define S2A_COOP_ASIN_STRS 11u
#define S2A_COOP_AS_SLOTS 5u
#define S2A_COOP_AS_LAYERS 3u
#define S2A_COOP_ASTREE_N (S2A_COOP_AS_SLOTS * S2A_COOP_AS_LAYERS)
#define S2A_COOP_ASTREE_VALID 1u
#define S2A_COOP_ASTREE_FX 2u
#define S2A_COOP_FX_PROPS 18u
#define S2A_COOP_EAT_MAX 7u

typedef struct {
    float f[S2A_COOP_ASIN_FLOATS];
    float normal[3];
    float vel[3];
    uint64_t bools;
    int16_t charge, combo;
    uint8_t str[S2A_COOP_ASIN_STRS];
    uint8_t flags;
    uint16_t as[S2A_COOP_ASTREE_N];
    uint8_t seq[S2A_COOP_ASTREE_N];
    uint8_t horse_aim[2];
    uint8_t charge_lv;
    uint32_t fx[S2A_COOP_FX_PROPS];
    uint32_t fx_mask;
    uint8_t eat, eat_seq;
    uint16_t champ;
} s2a_coop_as_tree;

typedef struct {
    uint32_t magic;
    uint8_t version, origin;
    uint16_t reserved;
    uint32_t seq;
    uint32_t pad;
    uint64_t session, echo;
    s2a_coop_as_tree t;
} s2a_coop_as_tree_packet;

// 参考 astree.inc 的 astree_float_kinds / astree_str_kinds（kind 是 AS 输入表的种类号）。
extern const uint8_t s2a_coop_astree_float_kinds[S2A_COOP_ASIN_FLOATS];
extern const uint8_t s2a_coop_astree_str_kinds[S2A_COOP_ASIN_STRS];

// 参考 coop_net.c coop_astree_ok 的接收校验
int s2a_coop_astree_ok(const s2a_coop_as_tree *t);

// 编解码 SWCA（正文 288 B + 8 B SipHash tag = 296 B）。parse 成功返回 1 并填 out。
size_t s2a_coop_astree_build(const s2a_coop_key *key, const s2a_coop_as_tree_packet *p, uint8_t *out);
int s2a_coop_astree_parse(const s2a_coop_key *key, const uint8_t *packet, size_t len, s2a_coop_as_tree_packet *out);

// coop_astree.dat 索引表（SWASTREE1：400 个 AS 名 + 126 个字符串，首项各为空串）。
// load_text 不拷贝输入，调用方保证 buffer 在表使用期间有效（会就地写入 NUL）；verify_crc=1 时核对 1.9.0 校验和。
int s2a_coop_astree_load_text(char *buf, size_t n, int verify_crc);
int s2a_coop_astree_load_file(const char *path);   // 读文件、核对校验和
int s2a_coop_astree_load_default(void);            // S2A_COOP_ASTREE / S2A_GAME_DATA/ui_overlay/romfs / S2A_ROMFS_OVERLAY
int s2a_coop_astree_ready(void);
const char *s2a_coop_astree_name(int idx);
const char *s2a_coop_astree_string(int idx);
int s2a_coop_astree_index_name(const char *s);
int s2a_coop_astree_index_string(const char *s);

#endif
