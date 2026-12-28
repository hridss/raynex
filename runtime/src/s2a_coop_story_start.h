// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W6 过场请求（离线可测，不触碰游戏内存）：按参考 story.inc event_start_args 的字段排布造 EventMeta 请求：
//   req  { +0x30 = 0x101, +0x38 = meta, +0x40 = 0, +0x48 = actor }，前三行矩阵由调用方填入 actor 的世界矩阵；
//   参数可选一个字符串 (名字, 值) 与一个布尔 (名字, 值)，排布同参考：ValueStr +0x480 / NameStr +0x400 / 布尔 +0x580 / 布尔名 +0x500。
// 适配层把 req 交给游戏原生 event_call；本文件只负责排布与越界检查，便于单测逐字节核对。
#ifndef S2A_COOP_STORY_START_H
#define S2A_COOP_STORY_START_H

#include <stddef.h>
#include <stdint.h>

#define S2A_COOP_STORY_MEM 0x600
#define S2A_COOP_STORY_META_OFF 0x000
#define S2A_COOP_STORY_REQ_OFF 0x200
#define S2A_COOP_STORY_FLOW_OFF 0x280
#define S2A_COOP_STORY_ENTRY_OFF 0x300
#define S2A_COOP_STORY_VSTR_OFF 0x480
#define S2A_COOP_STORY_VSTR_TEXT 0x490
#define S2A_COOP_STORY_NSTR_OFF 0x400
#define S2A_COOP_STORY_NSTR_TEXT 0x410
#define S2A_COOP_STORY_BVAL_OFF 0x580
#define S2A_COOP_STORY_BNAME_OFF 0x500
#define S2A_COOP_STORY_BNAME_TEXT 0x510

typedef struct {
    uint64_t actor_mtx[12];   // 行优先 3×4，写进 req 的前 0x30 字节
    uint64_t safestring_vt;   // SafeString vtable 对象地址（排布时 +0x10）
    const char *flow, *entry;
    const char *sname, *sval; // 可选字符串参数
    const char *bname;        // 可选布尔参数名
    uint8_t bval;
} s2a_coop_story_start_req;

// 把请求排进 mem[0, 0x600)。返回 1 成功，0 越界 / 名字过长 / flow、entry 为空。
int s2a_coop_story_build(const s2a_coop_story_start_req *r, uint8_t *mem, size_t cap);

// 已经排好的请求的字段地址（适配层用）：返回 meta / req / flow / entry 在 mem 内的偏移。
typedef struct {
    uint32_t meta, req, flow, entry;
} s2a_coop_story_layout;

#endif
