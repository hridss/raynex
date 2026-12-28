// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W2 敌人共享包（参考 SavageWind-Coop runtime/coop_net.c CoopEnemyPacket，magic "SWCE"）：
// 正文 1280 字节 = 32 字节头 + 16 × 72 字节敌人条目 + 2 × 48 字节运行时生成名。
//   头：magic @0、version @4、count @5、generation @6、seq @8、hour @12、session @16、echo @24。
//   条目：hash @0、damage @4、flags @8、pos[3] @12、rot[4] @24、as[32] @40（NUL 结尾）。
//   flags：POS 1（pos/rot 有效，发送方跑 AI）、LOADED 2、GUEST_RUNS 4、SPAWNED 8、LOOK 16、
//          LOOK_PARTNER 32、LOOK_BATTLE 64、MTXPOS 128、LOOK_PID 0x1000、燃烧/冻结/感电 1<<16..18 等。
#ifndef S2A_COOP_ENEMY_H
#define S2A_COOP_ENEMY_H

#include <stddef.h>
#include <stdint.h>

#define S2A_COOP_ENEMY_MAX 16
#define S2A_COOP_ENEMY_MAGIC 0x45435753u   // "SWCE"
#define S2A_COOP_ENEMY_ENTRY_SIZE 72u
#define S2A_COOP_ENEMY_SPAWN_NAMES 2
#define S2A_COOP_ENEMY_SPAWN_NAME_LEN 44
#define S2A_COOP_ENEMY_BODY_SIZE 1280u
#define S2A_COOP_ENEMY_WIRE (S2A_COOP_ENEMY_BODY_SIZE + 8u)

#define S2A_COOP_ENEMY_POS 1u
#define S2A_COOP_ENEMY_LOADED 2u
#define S2A_COOP_ENEMY_GUEST_RUNS 4u
#define S2A_COOP_ENEMY_SPAWNED 8u

typedef struct {
    uint32_t hash, damage, flags;
    float pos[3];
    float rot[4];
    char as[32];
} s2a_coop_enemy_entry;

// 运行时生成敌人的名字条目（参考 CoopSpawnName：uint32 id + char name[44] = 48 字节）
typedef struct {
    uint32_t id;
    char name[S2A_COOP_ENEMY_SPAWN_NAME_LEN];
} s2a_coop_spawn_name;

typedef struct {
    uint32_t magic;
    uint8_t version, count;
    uint16_t generation;
    uint32_t seq;
    float hour;
    uint64_t session, echo;
    s2a_coop_enemy_entry e[S2A_COOP_ENEMY_MAX];
    s2a_coop_spawn_name names[S2A_COOP_ENEMY_SPAWN_NAMES];
} s2a_coop_enemy_packet;

// 校验并解包正文（不含 8 字节 tag）：长度 1280、magic "SWCE"、version 匹配、count ≤ 16。
// 成功时把 as / spawn_name 末字节强制置 0。返回 1 合法。
int s2a_coop_enemy_parse(const uint8_t *body, size_t n, uint8_t version, s2a_coop_enemy_packet *out);

// 打包正文（写 magic / count 上限保护），返回 1280；out 容量不足或 count > 16 返回 0。
size_t s2a_coop_enemy_pack(const s2a_coop_enemy_packet *p, uint8_t *out, size_t cap);

// W2 共享生命目标值（参考 enemies_frame.inc）：
//   target = base − (own − own_base) − (remote − remote_base)（remote < remote_base 时按 remote 计），钳到 ≥ 0。
// base ≤ 1（尚未初始化的休眠敌人）不可写，返回 0；可写返回 1 并写 *target_out。
int s2a_coop_enemy_share_target(int base, uint32_t own, uint32_t own_base, uint32_t remote, uint32_t remote_base,
                                int *target_out);

// 运行时生成对象的联机 ID：bit31 置位，bit30 = 房主，否则 bits 26..28 = 访客玩家号；低 26 位 = 计数器。
uint32_t s2a_coop_enemy_spawn_id(uint32_t tag, uint32_t counter);

#endif
