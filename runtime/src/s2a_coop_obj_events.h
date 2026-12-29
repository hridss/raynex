// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W3 物体 / 掉落 / 树 / 火 / 冰可靠事件（参考 SavageWind-Coop runtime/coop_net.h 与 coop_net.c 校验）：
//   DROP 10（112 B）、DROP_GONE 11（8 B）、ICE 17（60 B）、TREE 18（24 B）、TRUNK 20（52 B）、
//   TREE_HIT 21（20 B）、FIRE 27（24 B）、GRASSFIRE 28（16 B）、TREE_LIVE 52（112 B）、FRUIT 54（64 B）。
// 本模块只做与参考一致的定长线格式校验 / 编解码（结构体布局即线上布局）；不触碰游戏内存。
#ifndef S2A_COOP_OBJ_EVENTS_H
#define S2A_COOP_OBJ_EVENTS_H

#include <stddef.h>
#include <stdint.h>

#define S2A_COOP_EV_DROP 10
#define S2A_COOP_EV_DROP_GONE 11
#define S2A_COOP_EV_ICE 17
#define S2A_COOP_EV_TREE 18
#define S2A_COOP_EV_TRUNK 20
#define S2A_COOP_EV_TREE_HIT 21
#define S2A_COOP_EV_FIRE 27
#define S2A_COOP_EV_GRASSFIRE 28
#define S2A_COOP_EV_TREE_LIVE 52
#define S2A_COOP_EV_FRUIT 54

#define S2A_COOP_DROP_ID 0x80000000u
#define S2A_COOP_DROP_F_MOVING 1u
#define S2A_COOP_DROP_F_UPDATE 2u
#define S2A_COOP_DROP_F_TREE 4u
#define S2A_COOP_DROP_F_LIVE 8u
#define S2A_COOP_DROP_PICKED 1
#define S2A_COOP_DROP_VANISHED 2
#define S2A_COOP_ICE_CREATE 1
#define S2A_COOP_ICE_GONE 2
#define S2A_COOP_ICE_ID 0x80000000u
#define S2A_COOP_TRUNK_REST 1
#define S2A_COOP_TRUNK_GONE 2
#define S2A_COOP_TREE_LIFE_MAX 100000
#define S2A_COOP_TREE_LIVE_N 13
#define S2A_COOP_FIRE_BLUE 0x01
#define S2A_COOP_FRUIT_REST 1
#define S2A_COOP_FRUIT_TAKEN 2
#define S2A_COOP_FRUIT_MOVE 3
#define S2A_COOP_FRUIT_LIVE 4

// 掉落的物品（CoopDrop 112 B）。
typedef struct {
    uint32_t id, area;
    float pos[3];
    float rot[4];
    int32_t life;
    uint8_t flags, pad[3];
    char name[48];
    float vel[3];
    int16_t angvel[3];
    uint16_t pad2;
} s2a_coop_drop;
// 掉落名合法性校验器（Mod 注册游戏 Actor 名前缀规则）；未注册时只要求非空、字母数字下划线、以 NUL 结尾。
typedef int (*s2a_coop_drop_name_fn)(const char *name, size_t cap);
void s2a_coop_obj_events_set_drop_name_validator(s2a_coop_drop_name_fn fn);
int s2a_coop_drop_ok(const s2a_coop_drop *e);
int s2a_coop_drop_encode(const s2a_coop_drop *e, uint8_t out[112]);
int s2a_coop_drop_decode(const uint8_t *in, size_t len, s2a_coop_drop *out);

// 地面上的一份掉落被拾取 / 消失（CoopDropGone 8 B）。
typedef struct {
    uint32_t id;
    uint8_t reason, pad[3];
} s2a_coop_drop_gone;
int s2a_coop_drop_gone_ok(const s2a_coop_drop_gone *e);
int s2a_coop_drop_gone_encode(const s2a_coop_drop_gone *e, uint8_t out[8]);
int s2a_coop_drop_gone_decode(const uint8_t *in, size_t len, s2a_coop_drop_gone *out);

// 冰柱（CoopIce 60 B）。
typedef struct {
    uint32_t id, area;
    uint8_t kind, pad[3];
    float m[12];
} s2a_coop_ice;
int s2a_coop_ice_ok(const s2a_coop_ice *e);
int s2a_coop_ice_encode(const s2a_coop_ice *e, uint8_t out[60]);
int s2a_coop_ice_decode(const uint8_t *in, size_t len, s2a_coop_ice *out);

// 砍倒的树（CoopTree 24 B）。
typedef struct {
    uint32_t hash, area;
    float dir[3];
    uint8_t instant, pad[3];
} s2a_coop_tree;
int s2a_coop_tree_ok(const s2a_coop_tree *e);
int s2a_coop_tree_encode(const s2a_coop_tree *e, uint8_t out[24]);
int s2a_coop_tree_decode(const uint8_t *in, size_t len, s2a_coop_tree *out);

// 树干（CoopTrunk 52 B）。
typedef struct {
    uint32_t hash, area;
    uint16_t gen;
    uint8_t flags, pad;
    float pos[3];
    float rot[4];
    float vel[3];
} s2a_coop_trunk;
int s2a_coop_trunk_ok(const s2a_coop_trunk *e);
int s2a_coop_trunk_encode(const s2a_coop_trunk *e, uint8_t out[52]);
int s2a_coop_trunk_decode(const uint8_t *in, size_t len, s2a_coop_trunk *out);

// 树受击剩余生命（CoopTreeHit 20 B）。
typedef struct {
    uint32_t hash, area;
    int32_t life;
    float from[2];
} s2a_coop_tree_hit;
int s2a_coop_tree_hit_ok(const s2a_coop_tree_hit *e);
int s2a_coop_tree_hit_encode(const s2a_coop_tree_hit *e, uint8_t out[20]);
int s2a_coop_tree_hit_decode(const uint8_t *in, size_t len, s2a_coop_tree_hit *out);

// 点燃 / 熄灭火（CoopFire 24 B）。
typedef struct {
    uint32_t hash, area;
    float pos[3];
    uint8_t on, flags, pad[2];
} s2a_coop_fire;
int s2a_coop_fire_ok(const s2a_coop_fire *e);
int s2a_coop_fire_encode(const s2a_coop_fire *e, uint8_t out[24]);
int s2a_coop_fire_decode(const uint8_t *in, size_t len, s2a_coop_fire *out);

// 草着火（CoopGrassFire 16 B）。
typedef struct {
    uint32_t area;
    float pos[3];
} s2a_coop_grassfire;
int s2a_coop_grassfire_ok(const s2a_coop_grassfire *e);
int s2a_coop_grassfire_encode(const s2a_coop_grassfire *e, uint8_t out[16]);
int s2a_coop_grassfire_decode(const uint8_t *in, size_t len, s2a_coop_grassfire *out);

// 附近仍然倒着 / 受损的树（CoopTreeLive 112 B）。
typedef struct {
    uint32_t area;
    uint8_t n, pad[3];
    struct {
        uint32_t hash;
        int32_t life;
    } e[S2A_COOP_TREE_LIVE_N];
} s2a_coop_tree_live;
int s2a_coop_tree_live_ok(const s2a_coop_tree_live *e);
int s2a_coop_tree_live_encode(const s2a_coop_tree_live *e, uint8_t out[112]);
int s2a_coop_tree_live_decode(const uint8_t *in, size_t len, s2a_coop_tree_live *out);

// 树上掉落的果实（CoopFruit 64 B）。
typedef struct {
    uint32_t hash, area;
    uint8_t kind, pad[3];
    float pos[3];
    float rot[4];
    float vel[3], ang[3];
} s2a_coop_fruit;
int s2a_coop_fruit_ok(const s2a_coop_fruit *e);
int s2a_coop_fruit_encode(const s2a_coop_fruit *e, uint8_t out[64]);
int s2a_coop_fruit_decode(const uint8_t *in, size_t len, s2a_coop_fruit *out);

// 投放物（EV_OBJ 8，48 B）：拿着东西的人松手（RELEASE）或副本在 8 秒内碎掉（GONE）。
// 参考 objects.inc：release 带位姿与速度，让对端的副本就地飞出去由自己的物理接管。
#define S2A_COOP_EV_OBJ 8
#define S2A_COOP_OBJ_RELEASE 1
#define S2A_COOP_OBJ_GONE 2
// pad 字节：0 = 普通投放物；1 = 大世界物件的破坏（参考 objects.inc farbrk：对端在物件加载时按此恢复破坏状态）。
#define S2A_COOP_OBJ_FAR_BREAK 1u
typedef struct {
    uint32_t hash;
    uint16_t gen;
    uint8_t kind, pad;
    float pos[3], rot[4], vel[3];
} s2a_coop_obj_ev;
int s2a_coop_obj_ev_ok(const s2a_coop_obj_ev *e);
int s2a_coop_obj_ev_encode(const s2a_coop_obj_ev *e, uint8_t out[48]);
int s2a_coop_obj_ev_decode(const uint8_t *in, size_t len, s2a_coop_obj_ev *out);

// 按事件号分发校验（负载长度与字段规则）；未知类型返回 0。
int s2a_coop_obj_events_check(uint16_t type, const uint8_t *in, size_t len);
#endif
