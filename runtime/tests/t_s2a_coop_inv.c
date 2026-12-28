// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W7 共享背包（COOP_EV_SHAREDINV 40）与共享料理（COOP_EV_SHAREDINV_DISH 42）编解码/校验单测。
#include "../src/s2a_coop_inv.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

static int test_dish_name(const char *n, size_t cap) { (void)cap; return !strncmp(n, "Item_Cook_", 10) && strlen(n) > 10; }

int main(void) {
    s2a_coop_inv_set_dish_name_validator(test_dish_name);
    s2a_coop_sharedinv e;
    memset(&e, 0, sizeof e);
    e.kind = S2A_COOP_SINV_ITEM; e.delta = 3;
    memcpy(e.name, "Item_Material_06", 16);
    CHECK(s2a_coop_sharedinv_ok(&e) == 1, "ITEM 合法");
    uint8_t buf[S2A_COOP_SHAREDINV_SIZE];
    s2a_coop_sharedinv_encode(&e, buf);
    CHECK(buf[0] == S2A_COOP_SINV_ITEM && buf[4] == 3 && buf[12] == 'I', "ITEM 布局");
    s2a_coop_sharedinv q;
    CHECK(s2a_coop_sharedinv_decode(buf, sizeof buf, &q) == 1 && q.delta == 3 && !strcmp(q.name, "Item_Material_06"),
          "ITEM 回读");
    e.delta = 0; CHECK(s2a_coop_sharedinv_ok(&e) == 0, "ITEM delta 0 拒绝"); e.delta = 3;
    e.name[2] = '-'; CHECK(s2a_coop_sharedinv_ok(&e) == 0, "ITEM 名称非法字符拒绝"); e.name[2] = 'e';
    e.name[0] = 0; CHECK(s2a_coop_sharedinv_ok(&e) == 0, "ITEM 空名拒绝"); memcpy(e.name, "Item_Material_06", 16);
    e.kind = S2A_COOP_SINV_ITEM_FLOOR; e.delta = 0;
    CHECK(s2a_coop_sharedinv_ok(&e) == 0, "ITEM_FLOOR delta 0 拒绝");
    e.delta = 2; CHECK(s2a_coop_sharedinv_ok(&e) == 1, "ITEM_FLOOR 合法");

    memset(&e, 0, sizeof e);
    e.kind = S2A_COOP_SINV_PROG; e.orb_delta = -2; e.delta = 16; e.val2 = 1200;
    CHECK(s2a_coop_sharedinv_ok(&e) == 1, "PROG 合法");
    e.delta = 14; CHECK(s2a_coop_sharedinv_ok(&e) == 0, "PROG 生命非 4 的倍数拒绝"); e.delta = 16;
    e.val2 = 1100; CHECK(s2a_coop_sharedinv_ok(&e) == 0, "PROG 体力非 200 步进拒绝"); e.val2 = 1200;
    e.orb_delta = -5; CHECK(s2a_coop_sharedinv_ok(&e) == 0, "PROG orb_delta 越界拒绝"); e.orb_delta = 0;

    memset(&e, 0, sizeof e);
    e.kind = S2A_COOP_SINV_SYNC_REQ; e.delta = 5;
    CHECK(s2a_coop_sharedinv_ok(&e) == 1, "SYNC_REQ 合法");
    e.delta = 8; CHECK(s2a_coop_sharedinv_ok(&e) == 0, "SYNC_REQ 掩码越界拒绝"); e.delta = 5;
    e.kind = S2A_COOP_SINV_KOROK_COUNT; e.delta = 900; CHECK(s2a_coop_sharedinv_ok(&e) == 1, "KOROK_COUNT 合法");
    e.delta = 901; CHECK(s2a_coop_sharedinv_ok(&e) == 0, "KOROK_COUNT 越界拒绝");
    e.kind = S2A_COOP_SINV_RUPEE_DELTA; e.delta = -999; CHECK(s2a_coop_sharedinv_ok(&e) == 1, "RUPEE_DELTA 合法");
    e.delta = 0; CHECK(s2a_coop_sharedinv_ok(&e) == 0, "RUPEE_DELTA 0 拒绝");
    e.kind = S2A_COOP_SINV_RUPEE_FLOOR; e.delta = 999999; CHECK(s2a_coop_sharedinv_ok(&e) == 1, "RUPEE_FLOOR 合法");
    e.delta = 1000000; CHECK(s2a_coop_sharedinv_ok(&e) == 0, "RUPEE_FLOOR 越界拒绝");
    memset(&e, 0, sizeof e);
    e.kind = S2A_COOP_SINV_POUCH; e.orb_delta = -3; e.delta = 8; e.val2 = (9 << 8) | 6;
    CHECK(s2a_coop_sharedinv_ok(&e) == 1, "POUCH 合法");
    e.val2 |= 1 << 16; CHECK(s2a_coop_sharedinv_ok(&e) == 0, "POUCH 高位非 0 拒绝");
    e.pad[0] = 1; CHECK(s2a_coop_sharedinv_ok(&e) == 0, "pad 非 0 拒绝");
    CHECK(s2a_coop_sharedinv_decode(buf, sizeof buf - 1, &q) == 0, "长度不符拒绝");

    // 共享料理
    s2a_coop_shared_dish d;
    memset(&d, 0, sizeof d);
    d.kind = S2A_COOP_SDISH_ADD; d.count = 2;
    memcpy(d.dish.name, "Item_Cook_A_01", 15);
    d.dish.hearts = 12; d.dish.seconds = 120; d.dish.price = 30; d.dish.effect = 4; d.dish.level = 2.0f;
    d.dish.ingredient[0] = 0x12345678u; d.dish.ingredient[4] = 42;
    CHECK(s2a_coop_shared_dish_ok(&d) == 1, "SHARED_DISH 合法");
    uint8_t dbuf[S2A_COOP_SHAREDINV_DISH_SIZE];
    s2a_coop_shared_dish_encode(&d, dbuf);
    CHECK(dbuf[0] == 1 && dbuf[1] == 2 && !memcmp(dbuf + 4, "Item_Cook_A_01", 14), "料理布局");
    uint32_t ing;
    memcpy(&ing, dbuf + 48, 4);
    CHECK(ing == 0x12345678u, "料理 ingredient 偏移 48");
    s2a_coop_shared_dish dq;
    CHECK(s2a_coop_shared_dish_decode(dbuf, sizeof dbuf, &dq) == 1 && dq.count == 2 && dq.dish.hearts == 12 &&
          dq.dish.level == 2.0f && dq.dish.ingredient[0] == 0x12345678u, "料理回读");
    d.count = 0; CHECK(s2a_coop_shared_dish_ok(&d) == 0, "ADD count 0 拒绝"); d.count = 2;
    d.kind = S2A_COOP_SDISH_FLOOR; d.count = 0;
    CHECK(s2a_coop_shared_dish_ok(&d) == 1, "FLOOR count 0 合法"); d.kind = S2A_COOP_SDISH_ADD;
    memcpy(d.dish.name, "Weapon_Sword_001", 17);
    CHECK(s2a_coop_shared_dish_ok(&d) == 0, "非 Item_Cook_ 名称拒绝");
    memcpy(d.dish.name, "Item_Cook_A_01", 15);
    d.dish.level = 1.5f; CHECK(s2a_coop_shared_dish_ok(&d) == 0, "非整数 level 拒绝"); d.dish.level = 2.0f;
    d.dish.hearts = 121; CHECK(s2a_coop_shared_dish_ok(&d) == 0, "hearts 越界拒绝"); d.dish.hearts = 12;
    d.dish.level = NAN; CHECK(s2a_coop_shared_dish_ok(&d) == 0, "非有限 level 拒绝");
    CHECK(s2a_coop_shared_dish_decode(dbuf, sizeof dbuf - 1, &dq) == 0, "料理长度不符拒绝");

    // 背包账本：前值 + 获得 − 消耗 = 后值；FLOOR 只抬高；扣减不存在的忽略
    {
        s2a_coop_inv_slot slots[4];
        int n = 0;
        memset(slots, 0, sizeof slots);
        s2a_coop_sharedinv e;
        memset(&e, 0, sizeof e);
        e.kind = S2A_COOP_SINV_ITEM; e.delta = 5; memcpy(e.name, "Item_Fruit_A", 13);
        CHECK(s2a_coop_inv_apply(slots, &n, 4, &e) == 1 && n == 1 && slots[0].count == 5, "新物品 +5");
        e.delta = 3;
        CHECK(s2a_coop_inv_apply(slots, &n, 4, &e) == 1 && slots[0].count == 8, "再 +3 → 8");
        e.delta = -2;
        CHECK(s2a_coop_inv_apply(slots, &n, 4, &e) == 1 && slots[0].count == 6, "消耗 -2 → 6（5+3-2=6）");
        e.delta = -20;
        CHECK(s2a_coop_inv_apply(slots, &n, 4, &e) == 1 && slots[0].count == 0, "扣成负数钳 0");
        e.delta = -1; memcpy(e.name, "Item_None", 10);
        CHECK(s2a_coop_inv_apply(slots, &n, 4, &e) == 0 && n == 1, "扣减不存在物品忽略");
        memset(&e, 0, sizeof e);
        e.kind = S2A_COOP_SINV_ITEM_FLOOR; e.delta = 7; memcpy(e.name, "Item_Fruit_A", 13);
        CHECK(s2a_coop_inv_apply(slots, &n, 4, &e) == 1 && slots[0].count == 7, "FLOOR 抬高到 7");
        e.delta = 3;
        CHECK(s2a_coop_inv_apply(slots, &n, 4, &e) == 1 && slots[0].count == 7, "FLOOR 不降低");
        memset(&e, 0, sizeof e);
        e.kind = S2A_COOP_SINV_RUPEE_DELTA; e.delta = 100;
        CHECK(s2a_coop_inv_apply(slots, &n, 4, &e) == 0, "非物品类不进账本");
    }

    if (fails) { printf("✗ t_s2a_coop_inv：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_inv\n");
    return 0;
}
