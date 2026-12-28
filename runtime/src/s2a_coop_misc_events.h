// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W5/W7/W8 其余可靠事件（参考 SavageWind-Coop runtime/coop_net.h 与 coop_net.c 校验）：
//   CRITTER 19、WILD_POLL 24、WILD_ROSTER 25、FAUNA_GONE 26、LIGHTNING 30、BEAM 33、REVIVE 39、
//   REST 41、BULLET 44、HOSTSAVE 48、DROPBOLT 49。另带参考的物种表（wild / fauna）供校验复用。
// 本模块只做与参考一致的定长线格式校验 / 编解码；不触碰游戏内存。
#ifndef S2A_COOP_MISC_EVENTS_H
#define S2A_COOP_MISC_EVENTS_H

#include <stddef.h>
#include <stdint.h>

#ifndef S2A_COOP_MAX_PLAYERS
#define S2A_COOP_MAX_PLAYERS 8u
#endif

#define S2A_COOP_EV_WORLD 1
#define S2A_COOP_EV_ITEM 2
#define S2A_COOP_EV_CRITTER 19
#define S2A_COOP_EV_WILD_POLL 24
#define S2A_COOP_EV_WILD_ROSTER 25
#define S2A_COOP_EV_FAUNA_GONE 26
#define S2A_COOP_EV_LIGHTNING 30
#define S2A_COOP_EV_BEAM 33
#define S2A_COOP_EV_REVIVE 39
#define S2A_COOP_EV_REST 41
#define S2A_COOP_EV_BULLET 44
#define S2A_COOP_EV_HOSTSAVE 48
#define S2A_COOP_EV_DROPBOLT 49

#define S2A_COOP_WILD_MAX 4
#define S2A_COOP_FAUNA_PLACED 0x01
#define S2A_COOP_FAUNA_CAUGHT 1
#define S2A_COOP_FAUNA_KILLED 2
#define S2A_COOP_BEAM_SHOT 1
#define S2A_COOP_BEAM_AIM 2
#define S2A_COOP_BEAM_AIM_END 3
#define S2A_COOP_BEAM_KINDS 3
#define S2A_COOP_REVIVE_EV_DOWNED 1
#define S2A_COOP_REVIVE_EV_UP 2
#define S2A_COOP_REVIVE_EV_REVIVE 3
#define S2A_COOP_REVIVE_EV_DIE 4
#define S2A_COOP_REST_EV_PROPOSE 1
#define S2A_COOP_REST_EV_ACCEPT 2
#define S2A_COOP_REST_EV_COMMIT 3
#define S2A_COOP_REST_EV_CANCEL 4
#define S2A_COOP_HOSTSAVE_MANUAL 1
#define S2A_COOP_HOSTSAVE_AUTO 2
#define S2A_COOP_HOSTSAVE_LOAD 3
#define S2A_COOP_DROPBOLT_WARN 1
#define S2A_COOP_DROPBOLT_STRIKE 2
#define S2A_COOP_DROPBOLT_ID 0x80000000u

// 物种名表由 Mod 注册（通用层不含 Actor 名）；未注册时查询返回 NULL / 0。
void s2a_coop_species_set_tables(const char *const *wild, uint32_t wild_n, const char *const *fauna, uint32_t fauna_n);
const char *s2a_coop_wild_name(uint32_t species);          // NULL = 无此物种
uint32_t s2a_coop_wild_species(const char *name);          // 0 = 不共享
const char *s2a_coop_fauna_name(uint32_t species);
uint32_t s2a_coop_fauna_species(const char *name);

// 共享进度 flag（EvWorld 116 B）与随后的物品（EvItem 68 B，参考 gate.inc / world.inc）。
typedef struct {
    float pos[3];
    uint32_t hashid;
    char flag[96];
    uint32_t area;
} s2a_coop_world;
typedef struct {
    int32_t count;
    char name[64];   // name 以 NUL 结尾；其后可为 weaponbonus 二进制附加数据
} s2a_coop_item;
int s2a_coop_world_ok(const s2a_coop_world *e);
int s2a_coop_world_encode(const s2a_coop_world *e, uint8_t out[116]);
int s2a_coop_world_decode(const uint8_t *in, size_t len, s2a_coop_world *out);
int s2a_coop_item_ok(const s2a_coop_item *e);
int s2a_coop_item_encode(const s2a_coop_item *e, uint8_t out[68]);
int s2a_coop_item_decode(const uint8_t *in, size_t len, s2a_coop_item *out);

// 捕捉 / 杀死的动物（CoopCritter 20 B）。
typedef struct {
    uint32_t hash, area;
    float pos[3];
} s2a_coop_critter;
int s2a_coop_critter_ok(const s2a_coop_critter *e);
int s2a_coop_critter_encode(const s2a_coop_critter *e, uint8_t out[20]);
int s2a_coop_critter_decode(const uint8_t *in, size_t len, s2a_coop_critter *out);

// 野生生物轮询（CoopWildPoll 28 B）与名册（CoopWildRoster 116 B）。
typedef struct {
    uint32_t area, token, previous, caught[S2A_COOP_WILD_MAX];
} s2a_coop_wild_poll;
typedef struct {
    uint32_t id, species;
    float pos[3], yaw;
} s2a_coop_wild_animal;
typedef struct {
    uint32_t area, token;
    float center[3];
    s2a_coop_wild_animal animals[S2A_COOP_WILD_MAX];
} s2a_coop_wild_roster;
int s2a_coop_wild_poll_ok(const s2a_coop_wild_poll *e);
int s2a_coop_wild_poll_encode(const s2a_coop_wild_poll *e, uint8_t out[28]);
int s2a_coop_wild_poll_decode(const uint8_t *in, size_t len, s2a_coop_wild_poll *out);
int s2a_coop_wild_roster_ok(const s2a_coop_wild_roster *e);
int s2a_coop_wild_roster_encode(const s2a_coop_wild_roster *e, uint8_t out[116]);
int s2a_coop_wild_roster_decode(const uint8_t *in, size_t len, s2a_coop_wild_roster *out);

// 动物被抓 / 杀（CoopFaunaGone 24 B）。
typedef struct {
    uint32_t area, id;
    uint8_t species, flags, why, pad;
    float pos[3];
} s2a_coop_fauna_gone;
int s2a_coop_fauna_gone_ok(const s2a_coop_fauna_gone *e);
int s2a_coop_fauna_gone_encode(const s2a_coop_fauna_gone *e, uint8_t out[24]);
int s2a_coop_fauna_gone_decode(const uint8_t *in, size_t len, s2a_coop_fauna_gone *out);

// 闪电（CoopLightning 24 B）。
typedef struct {
    uint64_t at_ns;
    uint32_t area;
    float pos[3];
} s2a_coop_lightning;
int s2a_coop_lightning_ok(const s2a_coop_lightning *e);
int s2a_coop_lightning_encode(const s2a_coop_lightning *e, uint8_t out[24]);
int s2a_coop_lightning_decode(const uint8_t *in, size_t len, s2a_coop_lightning *out);

// 守护者激光 / 光束（CoopBeam 40 B）。
typedef struct {
    uint32_t hash, area;
    uint8_t what, kind;
    int8_t target;
    uint8_t pad;
    float pos[3];
    float aim[3];
    float speed;
} s2a_coop_beam;
int s2a_coop_beam_ok(const s2a_coop_beam *e);
int s2a_coop_beam_encode(const s2a_coop_beam *e, uint8_t out[40]);
int s2a_coop_beam_decode(const uint8_t *in, size_t len, s2a_coop_beam *out);

// 倒地 / 复活（CoopRevive 16 B）。
typedef struct {
    uint8_t what, target, seconds, pad;
    float pos[3];
} s2a_coop_revive;
int s2a_coop_revive_ok(const s2a_coop_revive *e);
int s2a_coop_revive_encode(const s2a_coop_revive *e, uint8_t out[16]);
int s2a_coop_revive_decode(const uint8_t *in, size_t len, s2a_coop_revive *out);

// 篝火 / 旅店休息投票（CoopRest 4 B）。
typedef struct {
    uint8_t what, proposer, target_hour, vote_id;
} s2a_coop_rest;
int s2a_coop_rest_ok(const s2a_coop_rest *e);
int s2a_coop_rest_encode(const s2a_coop_rest *e, uint8_t out[4]);
int s2a_coop_rest_decode(const uint8_t *in, size_t len, s2a_coop_rest *out);

// 慢动作（CoopBullet 24 B）。
typedef struct {
    uint32_t area;
    float pos[3];
    float speed;
    uint8_t seq, pad[3];
} s2a_coop_bullet;
int s2a_coop_bullet_ok(const s2a_coop_bullet *e);
int s2a_coop_bullet_encode(const s2a_coop_bullet *e, uint8_t out[24]);
int s2a_coop_bullet_decode(const uint8_t *in, size_t len, s2a_coop_bullet *out);

// 房主保存 / 读档（CoopHostSave 8 B）。
typedef struct {
    uint8_t kind, pad[3];
    uint32_t id;
} s2a_coop_hostsave;
int s2a_coop_hostsave_ok(const s2a_coop_hostsave *e);
int s2a_coop_hostsave_encode(const s2a_coop_hostsave *e, uint8_t out[8]);
int s2a_coop_hostsave_decode(const uint8_t *in, size_t len, s2a_coop_hostsave *out);

// 雷击警告 / 击中对共享掉落（CoopDropBolt 16 B）。
typedef struct {
    uint32_t id, area;
    uint8_t what, pad[3];
    float warn;
} s2a_coop_dropbolt;
int s2a_coop_dropbolt_ok(const s2a_coop_dropbolt *e);
int s2a_coop_dropbolt_encode(const s2a_coop_dropbolt *e, uint8_t out[16]);
int s2a_coop_dropbolt_decode(const uint8_t *in, size_t len, s2a_coop_dropbolt *out);

// 按事件号分发校验；未知类型返回 0。
int s2a_coop_misc_events_check(uint16_t type, const uint8_t *in, size_t len);

#endif
