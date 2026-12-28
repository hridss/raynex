// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W2 敌人 / 可破坏物终态可靠事件（参考 SavageWind-Coop runtime/coop_net.h / coop_net.c）：
//   COOP_EV_GONE(46) 96 B：放置敌人被击杀 / 可破坏物破碎后游戏置位的布尔 flag 名
//     "MainField_<actor>_<HashId>"；对端置同一位，该对象加载时不再放置。终态不回滚。
//   COOP_EV_ENEMY_WEAPON(47) 44 B：运行敌人的装备槽（0 手持武器，1 盾）现在拿什么，
//     name 为空 = 该槽原武器已掉落；taken 非 0 时对端删掉对应的放置武器。
//   COOP_EV_ENEMY_WEAPON_REST(55) 68 B：槽 0 武器掉在原地（held=0，pos/rot 有效）或回到手里（held=1）。
// 本模块只做线格式校验 / 编解码和离线状态模型（flag 墓碑 + 敌人槽位），不触碰游戏内存。
#ifndef S2A_COOP_WORLDEV_H
#define S2A_COOP_WORLDEV_H

#include <stddef.h>
#include <stdint.h>

#define S2A_COOP_EV_GONE 46
#define S2A_COOP_EV_ENEMY_WEAPON 47
#define S2A_COOP_EV_ENEMY_WEAPON_REST 55

#define S2A_COOP_GONE_SIZE 96u
#define S2A_COOP_ENEMY_WEAPON_SIZE 44u
#define S2A_COOP_ENEMY_WEAPON_REST_SIZE 68u
#define S2A_COOP_WEAPON_NAME_LEN 32

typedef struct {
    char flag[S2A_COOP_GONE_SIZE];
} s2a_coop_gone;

typedef struct {
    uint32_t hash;
    uint8_t slot, pad[3];
    char name[S2A_COOP_WEAPON_NAME_LEN];
    uint32_t taken;
} s2a_coop_enemy_weapon;

typedef struct {
    uint32_t hash;
    uint8_t slot, held, pad[2];
    char name[S2A_COOP_WEAPON_NAME_LEN];
    float pos[3];
    float rot[4];
} s2a_coop_enemy_weapon_rest;

// 旗标/武器名附加校验（Mod 注册游戏名前缀规则；通用层只检查标识符字符与 NUL 结尾）。
typedef int (*s2a_coop_name_validator)(const char *name, size_t cap);
void s2a_coop_worldev_set_name_validators(s2a_coop_name_validator gone_flag, s2a_coop_name_validator weapon_name);
int s2a_coop_gone_ok(const s2a_coop_gone *e);
int s2a_coop_gone_encode(const s2a_coop_gone *e, uint8_t out[S2A_COOP_GONE_SIZE]);
int s2a_coop_gone_decode(const uint8_t *in, size_t len, s2a_coop_gone *out);

int s2a_coop_enemy_weapon_ok(const s2a_coop_enemy_weapon *e);
int s2a_coop_enemy_weapon_encode(const s2a_coop_enemy_weapon *e, uint8_t out[S2A_COOP_ENEMY_WEAPON_SIZE]);
int s2a_coop_enemy_weapon_decode(const uint8_t *in, size_t len, s2a_coop_enemy_weapon *out);

int s2a_coop_enemy_weapon_rest_ok(const s2a_coop_enemy_weapon_rest *e);
int s2a_coop_enemy_weapon_rest_encode(const s2a_coop_enemy_weapon_rest *e,
                                      uint8_t out[S2A_COOP_ENEMY_WEAPON_REST_SIZE]);
int s2a_coop_enemy_weapon_rest_decode(const uint8_t *in, size_t len, s2a_coop_enemy_weapon_rest *out);

// GONE 墓碑表：同一房间 / 加载代次内记住已置位的 flag，重复不重复应用、不可撤销；
// 代次变化（读档 / 切区域）整表清空，旧代次事件直接拒收。
#define S2A_COOP_GONE_MAX 1024
typedef struct {
    uint32_t gen;
    int n;
    char flag[S2A_COOP_GONE_MAX][S2A_COOP_GONE_SIZE];
} s2a_coop_gone_set;

void s2a_coop_gone_set_init(s2a_coop_gone_set *s, uint32_t gen);
void s2a_coop_gone_set_generation(s2a_coop_gone_set *s, uint32_t gen);
// 1 = 新记入墓碑；0 = 重复 / 非法 / 旧代次 / 表满。
int s2a_coop_gone_set_apply(s2a_coop_gone_set *s, uint32_t gen, const s2a_coop_gone *e);
int s2a_coop_gone_set_has(const s2a_coop_gone_set *s, const char *flag);

// 敌人武器槽状态：按敌人 hash 记槽 0/1 的武器名、taken 与槽 0 掉落姿态。
#define S2A_COOP_ENEMY_WEAPON_MAX 64
typedef struct {
    uint32_t hash;
    char name[2][S2A_COOP_WEAPON_NAME_LEN];
    uint32_t taken[2];
    uint8_t loose;   // 槽 0 的武器掉在地上（held=0 收到后）
    float loose_pos[3];
    float loose_rot[4];
} s2a_coop_enemy_weapon_slot;

typedef struct {
    uint32_t gen;
    int n;
    s2a_coop_enemy_weapon_slot e[S2A_COOP_ENEMY_WEAPON_MAX];
} s2a_coop_weapon_state;

void s2a_coop_weapon_state_init(s2a_coop_weapon_state *s, uint32_t gen);
void s2a_coop_weapon_state_generation(s2a_coop_weapon_state *s, uint32_t gen);
const s2a_coop_enemy_weapon_slot *s2a_coop_weapon_state_find(const s2a_coop_weapon_state *s, uint32_t hash);
// 1 = 已应用（重复事件幂等）；0 = 非法 / 旧代次 / 表满。
int s2a_coop_weapon_state_apply_weapon(s2a_coop_weapon_state *s, uint32_t gen, const s2a_coop_enemy_weapon *e);
// 只在该敌人槽 0 当前武器名与事件一致时应用（1），否则 0。
int s2a_coop_weapon_state_apply_rest(s2a_coop_weapon_state *s, uint32_t gen,
                                     const s2a_coop_enemy_weapon_rest *e);

#endif
