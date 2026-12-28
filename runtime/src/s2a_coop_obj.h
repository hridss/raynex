// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W3 共享物理对象包（参考 SavageWind-Coop runtime/coop_net.c CoopObjPacket，magic "SWCB"）：
// 正文 800 字节 = 32 字节头 + 16 × 48 字节对象条目。
//   头：magic @0、version @4、count @5、reserved @6、seq @8、pad @12、session @16、echo @24。
//   条目：hash @0、gen @4、flags @6、pid @7、pos[3] @8、rot[4] @20（四元数 x y z w）、vel[3] @36。
//   flags：OWNED 1（发送方当前拥有）、CARRIED 2（发送方玩家举着，对端隐藏副本）、STASIS 4、RAIL 8（轨道升降）。
#ifndef S2A_COOP_OBJ_H
#define S2A_COOP_OBJ_H

#include <stddef.h>
#include <stdint.h>

#define S2A_COOP_OBJ_MAX 16
#define S2A_COOP_OBJ_MAGIC 0x42435753u   // "SWCB"
#define S2A_COOP_OBJ_BODY_SIZE 800u
#define S2A_COOP_OBJ_WIRE (S2A_COOP_OBJ_BODY_SIZE + 8u)

#define S2A_COOP_OBJ_OWNED 1u
#define S2A_COOP_OBJ_CARRIED 2u
#define S2A_COOP_OBJ_STASIS 4u
#define S2A_COOP_OBJ_RAIL 8u
#define S2A_COOP_MAX_PLAYERS 8u

typedef struct {
    uint32_t hash;
    uint16_t gen;
    uint8_t flags, pid;
    float pos[3];
    float rot[4];
    float vel[3];
} s2a_coop_obj;

typedef struct {
    uint32_t magic;
    uint8_t version, count;
    uint16_t reserved;
    uint32_t seq, pad;
    uint64_t session, echo;
    s2a_coop_obj o[S2A_COOP_OBJ_MAX];
} s2a_coop_obj_packet;

// 条目合法性（参考 coop_object_ok）：pos/vel 有限且范围有界；RAIL 时 rot 为 {start,dest,dir,wait}；
// 普通对象 rot 为归一化附近的四元数；hash 非 0、pid < 8。
int s2a_coop_obj_ok(const s2a_coop_obj *o);

// 校验并解包正文（不含 8 字节 tag）：长度 800、magic "SWCB"、version 匹配、count ≤ 16。
int s2a_coop_obj_parse(const uint8_t *body, size_t n, uint8_t version, s2a_coop_obj_packet *out);
// 打包正文；返回 800，容量不足或 count > 16 返回 0。
size_t s2a_coop_obj_pack(const s2a_coop_obj_packet *p, uint8_t *out, size_t cap);

#endif
