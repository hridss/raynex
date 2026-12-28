// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W7 共享背包/料理事件（参考 coop_net.h / coop_net.c）：COOP_EV_SHAREDINV(40) 60 字节、COOP_EV_DISH(35) / RESULT(36)
// 与 COOP_EV_SHAREDINV_DISH(42) 68 字节。纯编解码 + 校验（不触碰游戏物品写入，写入端后续接游戏适配器）。
#ifndef S2A_COOP_INV_H
#define S2A_COOP_INV_H

#include <stddef.h>
#include <stdint.h>

#define S2A_COOP_EV_DISH 35
#define S2A_COOP_EV_DISH_RESULT 36
#define S2A_COOP_EV_SHAREDINV 40
#define S2A_COOP_EV_SHAREDINV_DISH 42

#define S2A_COOP_SINV_ITEM 1
#define S2A_COOP_SINV_PROG 2
#define S2A_COOP_SINV_SYNC_REQ 3
#define S2A_COOP_SINV_ITEM_FLOOR 4
#define S2A_COOP_SINV_KOROK_COUNT 5
#define S2A_COOP_SINV_RUPEE_DELTA 6
#define S2A_COOP_SINV_RUPEE_FLOOR 7
#define S2A_COOP_SINV_POUCH 8

#define S2A_COOP_SHAREDINV_SIZE 60u
typedef struct {
    uint8_t kind;
    int8_t orb_delta;
    uint8_t pad[2];
    int32_t delta;
    int32_t val2;
    char name[48];
} s2a_coop_sharedinv;

int s2a_coop_sharedinv_ok(const s2a_coop_sharedinv *e);
void s2a_coop_sharedinv_encode(const s2a_coop_sharedinv *e, uint8_t out[S2A_COOP_SHAREDINV_SIZE]);
int s2a_coop_sharedinv_decode(const uint8_t *in, size_t len, s2a_coop_sharedinv *out);

#define S2A_COOP_SHAREDINV_DISH_SIZE 68u
#define S2A_COOP_DISH_INGREDIENTS 5
#define S2A_COOP_SDISH_ADD 1
#define S2A_COOP_SDISH_REMOVE 2
#define S2A_COOP_SDISH_FLOOR 3
typedef struct {
    char name[24];
    int32_t hearts, seconds, price, effect;
    float level;
    uint32_t ingredient[S2A_COOP_DISH_INGREDIENTS];
} s2a_coop_dish;
typedef struct {
    uint8_t kind, count, pad[2];
    s2a_coop_dish dish;
} s2a_coop_shared_dish;

// 料理名附加校验（Mod 注册游戏名前缀规则）；通用层只检查非空、标识符字符、以 NUL 结尾。
typedef int (*s2a_coop_dish_name_validator)(const char *name, size_t cap);
void s2a_coop_inv_set_dish_name_validator(s2a_coop_dish_name_validator fn);
int s2a_coop_shared_dish_ok(const s2a_coop_shared_dish *e);
void s2a_coop_shared_dish_encode(const s2a_coop_shared_dish *e, uint8_t out[S2A_COOP_SHAREDINV_DISH_SIZE]);
int s2a_coop_shared_dish_decode(const uint8_t *in, size_t len, s2a_coop_shared_dish *out);

// W7 简化背包账本（按 actor 名称累计，ITEM 增减 / ITEM_FLOOR 抬高；不触碰游戏物品，只做核账模型）。
typedef struct {
    char name[48];
    int32_t count;
} s2a_coop_inv_slot;

// 应用一条 ITEM / ITEM_FLOOR：返回 1 生效（库存已改），0 忽略（非物品类 / 表满 / 参数错）。
// ITEM：count += delta，结果小于 0 钳到 0；ITEM_FLOOR：count = max(count, delta)。新物品按需创建。
int s2a_coop_inv_apply(s2a_coop_inv_slot *slots, int *n, int max, const s2a_coop_sharedinv *e);

#endif
