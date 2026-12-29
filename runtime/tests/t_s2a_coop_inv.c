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

    // B5 赠送料理 35/36：布局、往返、接收条件、结果匹配
    {
        CHECK(sizeof(s2a_coop_dish_offer) == S2A_COOP_DISH_OFFER_SIZE, "DISH 请求 96 字节");
        CHECK(sizeof(s2a_coop_dish_result) == S2A_COOP_DISH_RESULT_SIZE, "DISH_RESULT 32 字节");

        s2a_coop_dish_offer o;
        memset(&o, 0, sizeof o);
        o.from = 0xAAAA; o.to = 0xBBBB; o.id = 5; o.area = 0x1234;
        o.from_pid = 0; o.to_pid = 1;
        snprintf(o.dish.name, sizeof o.dish.name, "Item_Cook_A_01");
        o.dish.hearts = 4; o.dish.level = 1.0f;
        CHECK(s2a_coop_dish_offer_ok(&o) == 1, "DISH 请求通过");
        uint8_t ob[S2A_COOP_DISH_OFFER_SIZE];
        s2a_coop_dish_offer_encode(&o, ob);
        s2a_coop_dish_offer back;
        CHECK(s2a_coop_dish_offer_decode(ob, sizeof ob, &back) == 1 && back.id == 5 && back.area == 0x1234 &&
                  back.from_pid == 0 && back.to_pid == 1 && !strcmp(back.dish.name, "Item_Cook_A_01") &&
                  back.dish.hearts == 4 && back.dish.level == 1.0f,
              "DISH 请求往返");
        CHECK(s2a_coop_dish_offer_decode(ob, sizeof ob - 1, &back) == 0, "DISH 请求截短拒绝");
        s2a_coop_dish_offer bad = o;
        bad.dish.name[0] = 'X';
        CHECK(s2a_coop_dish_offer_ok(&bad) == 0, "非 Item_Cook_ 名字拒绝");
        bad = o;
        bad.to = o.from;
        CHECK(s2a_coop_dish_offer_ok(&bad) == 0, "自己送自己拒绝");
        bad = o;
        bad.from_pid = bad.to_pid;
        CHECK(s2a_coop_dish_offer_ok(&bad) == 0, "编号相同拒绝");
        bad = o;
        bad.pad[0] = 1;
        CHECK(s2a_coop_dish_offer_ok(&bad) == 0, "pad 非 0 拒绝");

        // 接收条件：to/to_pid/from_pid/来源会话/编号新鲜度/距离/背包
        CHECK(s2a_coop_dish_wants(&o, 1, 0xBBBB, 0xAAAA, 0, 0, 1, 1) == 1, "收方接受");
        CHECK(s2a_coop_dish_wants(&o, 1, 0xBBBB, 0xAAAA, 0, 5, 1, 1) == 0, "同编号重复拒绝");
        CHECK(s2a_coop_dish_wants(&o, 1, 0xBBBB, 0xAAAA, 0, 6, 1, 1) == 0, "更老的编号拒绝");
        CHECK(s2a_coop_dish_wants(&o, 1, 0xBBBB, 0xAAAA, 0, 4, 1, 1) == 1, "更新的编号接受");
        CHECK(s2a_coop_dish_wants(&o, 2, 0xBBBB, 0xAAAA, 0, 0, 1, 1) == 0, "to_pid 不是本机拒绝");
        CHECK(s2a_coop_dish_wants(&o, 1, 0xCCCC, 0xAAAA, 0, 0, 1, 1) == 0, "to 不是本机会话拒绝");
        CHECK(s2a_coop_dish_wants(&o, 1, 0xBBBB, 0xAAAA, 3, 0, 1, 1) == 0, "来源编号不符拒绝");
        CHECK(s2a_coop_dish_wants(&o, 1, 0xBBBB, 0xDDDD, 0, 0, 1, 1) == 0, "来源会话不符拒绝");
        CHECK(s2a_coop_dish_wants(&o, 1, 0xBBBB, 0xAAAA, 0, 0, 0, 1) == 0, "太远拒绝");
        CHECK(s2a_coop_dish_wants(&o, 1, 0xBBBB, 0xAAAA, 0, 0, 1, 0) == 0, "背包满拒绝");

        s2a_coop_dish_result r;
        memset(&r, 0, sizeof r);
        r.from = 0xBBBB; r.to = 0xAAAA; r.id = 5; r.accepted = 1; r.from_pid = 1; r.to_pid = 0;
        uint8_t rb[S2A_COOP_DISH_RESULT_SIZE];
        s2a_coop_dish_result_encode(&r, rb);
        s2a_coop_dish_result decoded;
        CHECK(s2a_coop_dish_result_decode(rb, sizeof rb, &decoded) == 1 && decoded.accepted == 1 && decoded.id == 5,
              "DISH_RESULT 往返");
        CHECK(s2a_coop_dish_result_matches(&r, &o, 0xAAAA, 0) == 1, "结果匹配本机请求");
        s2a_coop_dish_result r2 = r;
        r2.id = 4;
        CHECK(s2a_coop_dish_result_matches(&r2, &o, 0xAAAA, 0) == 0, "结果 id 不符拒绝");
        r2 = r;
        r2.to = 0xCCCC;
        CHECK(s2a_coop_dish_result_matches(&r2, &o, 0xAAAA, 0) == 0, "结果 to 不符拒绝");
        r2 = r;
        r2.accepted = 2;
        CHECK(s2a_coop_dish_result_ok(&r2) == 0, "accepted 只允许 0/1");
    }

    if (fails) { printf("✗ t_s2a_coop_inv：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_inv\n");
    return 0;
}
