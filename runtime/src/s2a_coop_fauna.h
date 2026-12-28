// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W8/W3 小型动物快照（参考 SavageWind-Coop CoopFaunaPacket，magic "SWCF"，主机 -> 访客不可靠数据报）：
// 32 字节头 + 24 字节区域/中心/数量 + 32 × 20 字节动物条目；数据报另带 8 字节 tag（本模块不处理 tag）。
#ifndef S2A_COOP_FAUNA_H
#define S2A_COOP_FAUNA_H

#include <stddef.h>
#include <stdint.h>

#define S2A_COOP_FAUNA_MAX 32
#define S2A_COOP_FAUNA_R 45.0f
#define S2A_COOP_FAUNA_PLACED 0x01
#define S2A_COOP_FAUNA_FLED 0x02
#define S2A_COOP_FAUNA_MAGIC 0x46435753u   // "SWCF"
#define S2A_COOP_FAUNA_BODY_SIZE 696u      // 32 + 24 + 32*20

typedef struct {
    uint32_t id;
    uint8_t species, flags;
    int16_t yaw;
    float pos[3];
} s2a_coop_fauna_animal;

typedef struct {
    uint32_t area;
    float center[3];
    uint8_t count, pad[7];
    s2a_coop_fauna_animal a[S2A_COOP_FAUNA_MAX];
} s2a_coop_fauna;

typedef struct {
    uint32_t magic;
    uint8_t version, reserved8;
    uint16_t reserved;
    uint32_t seq, pad;
    uint64_t session, echo;
    s2a_coop_fauna f;
} s2a_coop_fauna_packet;

int s2a_coop_fauna_ok(const s2a_coop_fauna *f);
int s2a_coop_fauna_parse(const uint8_t *body, size_t n, uint8_t version, s2a_coop_fauna_packet *out);
size_t s2a_coop_fauna_pack(const s2a_coop_fauna_packet *p, uint8_t *out, size_t cap);

#endif
