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

// 房间持有一张接收表，由同一线程更新和查询。切区或换代后重建并重新绑定席位。
// 每个席位能在同一轮各报告 16 个不同的敌人。表满时替换最久未更新的记录。
#define S2A_COOP_ENEMY_PLAYERS 8
#define S2A_COOP_ENEMY_RECORDS (S2A_COOP_ENEMY_PLAYERS * S2A_COOP_ENEMY_MAX)
#define S2A_COOP_ENEMY_FRESH_NS 1000000000ull

typedef struct {
    s2a_coop_enemy_entry entry;
    uint32_t seq;
    uint8_t seen;   // 同会话离席时保留 seq 和 damage，清除 entry.hash 使位置失效。
    uint64_t at;
} s2a_coop_enemy_sample;

typedef struct {
    uint32_t hash, settled;
    uint64_t last_update;
    s2a_coop_enemy_sample source[S2A_COOP_ENEMY_PLAYERS];
    s2a_coop_spawn_name name;
    uint32_t name_seq;
    int8_t name_source;   // -1 表示尚无名字来源。
    uint64_t name_at;
} s2a_coop_enemy_record;

typedef struct {
    uint32_t area;
    uint16_t generation;
    int count;
    uint64_t updates;   // 同一帧内多条报告的时间可能相同，淘汰按实际更新顺序。
    uint64_t session[S2A_COOP_ENEMY_PLAYERS];
    uint64_t seq_session[S2A_COOP_ENEMY_PLAYERS];   // 收到过包头的会话，短暂离席时保留。
    uint32_t last_seq[S2A_COOP_ENEMY_PLAYERS];
    s2a_coop_enemy_record records[S2A_COOP_ENEMY_RECORDS];
} s2a_coop_enemy_world;

void s2a_coop_enemy_reset(s2a_coop_enemy_world *world, uint32_t area, uint16_t generation);
// 只在确认连接或离席时绑定。session = 0 离席，立即撤掉位置和名字。
// 同席同会话恢复时继续使用原序号和累计值，切换会话时将旧贡献结转至 settled。
void s2a_coop_enemy_bind(s2a_coop_enemy_world *world, int src, uint64_t session);
// 接收已解包的 SWCE，时间为本机单调时钟（纳秒）。区域 0 沿用网络层的未知区域约定。
// 返回更新位的组合。迟到包可以带来新条目或名字，包头时钟只接受新序号。
#define S2A_COOP_ENEMY_NEW_HEADER 1
#define S2A_COOP_ENEMY_NEW_SAMPLE 2
int s2a_coop_enemy_update(s2a_coop_enemy_world *world, int src, uint32_t area,
                          const s2a_coop_enemy_packet *packet, uint64_t now_ns);
// 返回表内的借用指针，下一次更新可能复用该槽位。未找到返回 NULL。
const s2a_coop_enemy_record *s2a_coop_enemy_find(const s2a_coop_enemy_world *world, uint32_t hash);
// 只计算接收者以外的贡献。成功返回 1，位置仅在 POS 置位时有效。
// at_ns 可省略，返回所选报告的时间。只剩离席伤害时为 0。
int s2a_coop_enemy_view(const s2a_coop_enemy_record *record, int receiver, uint64_t now_ns,
                        s2a_coop_enemy_entry *out, uint64_t *at_ns);

#endif
