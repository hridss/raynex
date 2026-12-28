// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W2 终态可靠事件单测：GONE 46 / ENEMY_WEAPON 47 / ENEMY_WEAPON_REST 55 编解码、校验、
// GONE 墓碑幂等与代次隔离、敌人武器槽与掉落姿态状态。
#include "../src/s2a_coop_worldev.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

static int test_gone_flag(const char *n, size_t cap) { (void)cap; return !strncmp(n, "MainField_", 10) && strlen(n) > 10; }
static int test_weapon_name(const char *n, size_t cap) { (void)cap; return !strncmp(n, "Weapon_", 7) && strlen(n) > 7; }

static s2a_coop_gone_set g_set;
static s2a_coop_weapon_state g_ws;

int main(void) {
    s2a_coop_worldev_set_name_validators(test_gone_flag, test_weapon_name);
    CHECK(S2A_COOP_EV_GONE == 46 && S2A_COOP_EV_ENEMY_WEAPON == 47 && S2A_COOP_EV_ENEMY_WEAPON_REST == 55,
          "事件号与注册表一致");
    CHECK(S2A_COOP_GONE_SIZE == 96 && S2A_COOP_ENEMY_WEAPON_SIZE == 44 && S2A_COOP_ENEMY_WEAPON_REST_SIZE == 68,
          "负载长度与参考一致");
    CHECK(sizeof(s2a_coop_gone) == 96 && sizeof(s2a_coop_enemy_weapon) == 44 &&
          sizeof(s2a_coop_enemy_weapon_rest) == 68, "结构尺寸无隐藏填充");

    // ---- GONE 46 ----
    s2a_coop_gone g;
    memset(&g, 0, sizeof g);
    snprintf(g.flag, sizeof g.flag, "MainField_Enemy_Bokobon_12345678");
    CHECK(s2a_coop_gone_ok(&g) == 1, "GONE 合法名");
    uint8_t gbuf[S2A_COOP_GONE_SIZE];
    CHECK(s2a_coop_gone_encode(&g, gbuf) == 1 && !memcmp(gbuf, g.flag, sizeof g.flag), "GONE 线上原样 96 B");
    s2a_coop_gone gq;
    CHECK(s2a_coop_gone_decode(gbuf, sizeof gbuf, &gq) == 1 && !strcmp(gq.flag, g.flag), "GONE 回读");
    CHECK(s2a_coop_gone_decode(gbuf, sizeof gbuf - 1, &gq) == 0, "GONE 长度不符拒绝");
    memset(&g, 0, sizeof g);
    snprintf(g.flag, sizeof g.flag, "MainField_Enemy_Bokobon_1");
    CHECK(s2a_coop_gone_ok(&g) == 1, "GONE 单字符后缀合法");
    memset(&g, 0, sizeof g);
    snprintf(g.flag, sizeof g.flag, "MainField_");
    CHECK(s2a_coop_gone_ok(&g) == 0, "GONE 空后缀拒绝");
    memset(&g, 0, sizeof g);
    snprintf(g.flag, sizeof g.flag, "Other_Enemy_Bokobon_1");
    CHECK(s2a_coop_gone_ok(&g) == 0, "GONE 前缀不符拒绝");
    memset(&g, 0, sizeof g);
    snprintf(g.flag, sizeof g.flag, "MainField_Enemy-Bokobon_1");
    CHECK(s2a_coop_gone_ok(&g) == 0, "GONE 非法字符拒绝");
    memset(&g, 0, sizeof g);
    memset(g.flag, 'A', sizeof g.flag);
    CHECK(s2a_coop_gone_ok(&g) == 0, "GONE 未 NUL 结尾拒绝");
    memset(&g, 0, sizeof g);
    snprintf(g.flag, sizeof g.flag, "MainField_Enemy_1");
    g.flag[sizeof g.flag - 1] = 'X';
    CHECK(s2a_coop_gone_ok(&g) == 0, "GONE NUL 后非 0 拒绝");
    memcpy(g.flag, "MainField_Enemy_1", 18);
    uint8_t bad[S2A_COOP_GONE_SIZE];
    s2a_coop_gone_encode(&g, bad);
    CHECK(s2a_coop_gone_decode(bad, sizeof bad, &gq) == 0, "GONE 解码拒绝 NUL 后脏字节");

    // 墓碑：幂等、不可撤销、表满、旧代次丢弃
    s2a_coop_gone_set_init(&g_set, 7);
    memset(&g, 0, sizeof g);
    snprintf(g.flag, sizeof g.flag, "MainField_Enemy_1");
    CHECK(s2a_coop_gone_set_apply(&g_set, 7, &g) == 1 && g_set.n == 1, "GONE 首次记入");
    CHECK(s2a_coop_gone_set_apply(&g_set, 7, &g) == 0 && g_set.n == 1, "GONE 重复事件幂等");
    CHECK(s2a_coop_gone_set_has(&g_set, "MainField_Enemy_1") == 1, "GONE 墓碑可查");
    CHECK(s2a_coop_gone_set_apply(&g_set, 8, &g) == 0 && g_set.n == 1, "GONE 新代次事件未切换前拒绝");
    s2a_coop_gone_set_generation(&g_set, 8);
    CHECK(g_set.n == 0 && !s2a_coop_gone_set_has(&g_set, "MainField_Enemy_1"), "GONE 换代次清空");
    CHECK(s2a_coop_gone_set_apply(&g_set, 7, &g) == 0, "GONE 旧代次迟到事件拒绝");
    snprintf(g.flag, sizeof g.flag, "MainField_Enemy_2");
    CHECK(s2a_coop_gone_set_apply(&g_set, 8, &g) == 1, "GONE 新代次可记");
    {
        static s2a_coop_gone_set full;
        s2a_coop_gone_set_init(&full, 1);
        for (int i = 0; i < S2A_COOP_GONE_MAX; i++) {
            memset(&g, 0, sizeof g);
            snprintf(g.flag, sizeof g.flag, "MainField_Obj_%d", i);
            if (s2a_coop_gone_set_apply(&full, 1, &g) != 1) { CHECK(0, "GONE 填充未到上限失败"); break; }
        }
        CHECK(full.n == S2A_COOP_GONE_MAX, "GONE 表可填满");
        memset(&g, 0, sizeof g);
        snprintf(g.flag, sizeof g.flag, "MainField_Obj_extra");
        CHECK(s2a_coop_gone_set_apply(&full, 1, &g) == 0 && full.n == S2A_COOP_GONE_MAX, "GONE 表满拒绝");
        CHECK(s2a_coop_gone_set_has(&full, "MainField_Obj_0") == 1, "GONE 已有项不回滚");
    }

    // ---- ENEMY_WEAPON 47 ----
    s2a_coop_enemy_weapon w;
    memset(&w, 0, sizeof w);
    w.hash = 0x12345678u;
    w.slot = 0;
    snprintf(w.name, sizeof w.name, "Weapon_Sword_001");
    w.taken = 0;
    CHECK(s2a_coop_enemy_weapon_ok(&w) == 1, "WEAPON 合法");
    uint8_t wbuf[S2A_COOP_ENEMY_WEAPON_SIZE];
    CHECK(s2a_coop_enemy_weapon_encode(&w, wbuf) == 1, "WEAPON 编码");
    CHECK(wbuf[0] == 0x78 && wbuf[4] == 0 && wbuf[8] == 'W' && wbuf[40] == 0, "WEAPON 字段偏移");
    s2a_coop_enemy_weapon wq;
    CHECK(s2a_coop_enemy_weapon_decode(wbuf, sizeof wbuf, &wq) == 1 && wq.hash == w.hash && wq.slot == 0 &&
          !strcmp(wq.name, w.name) && wq.taken == 0, "WEAPON 回读");
    w.taken = 0xabcdef01u;
    s2a_coop_enemy_weapon_encode(&w, wbuf);
    CHECK(s2a_coop_enemy_weapon_decode(wbuf, sizeof wbuf, &wq) == 1 && wq.taken == 0xabcdef01u, "WEAPON taken 回读");
    w.hash = 0; CHECK(s2a_coop_enemy_weapon_ok(&w) == 0, "WEAPON hash 0 拒绝"); w.hash = 0x12345678u;
    w.slot = 2; CHECK(s2a_coop_enemy_weapon_ok(&w) == 0, "WEAPON slot 2 拒绝"); w.slot = 1;
    CHECK(s2a_coop_enemy_weapon_ok(&w) == 1, "WEAPON 槽 1 合法");
    w.slot = 0;
    w.pad[1] = 1; CHECK(s2a_coop_enemy_weapon_ok(&w) == 0, "WEAPON pad 非 0 拒绝"); w.pad[1] = 0;
    memset(w.name, 0, sizeof w.name);
    w.taken = 5; CHECK(s2a_coop_enemy_weapon_ok(&w) == 0, "WEAPON 空名带 taken 拒绝");
    w.taken = 0; CHECK(s2a_coop_enemy_weapon_ok(&w) == 1, "WEAPON 空名合法（槽已空）");
    snprintf(w.name, sizeof w.name, "Item_Sword_001");
    CHECK(s2a_coop_enemy_weapon_ok(&w) == 0, "WEAPON 非 Weapon_ 前缀拒绝");
    memset(w.name, 0, sizeof w.name);
    snprintf(w.name, sizeof w.name, "Weapon_");
    CHECK(s2a_coop_enemy_weapon_ok(&w) == 0, "WEAPON 空前缀后名字拒绝");
    memset(w.name, 0, sizeof w.name);
    snprintf(w.name, sizeof w.name, "Weapon_Sword_001");
    w.name[sizeof w.name - 1] = 'X';
    CHECK(s2a_coop_enemy_weapon_ok(&w) == 0, "WEAPON 未 NUL 结尾拒绝");
    w = (s2a_coop_enemy_weapon){0};
    w.hash = 0x12345678u;
    memcpy(w.name, "Weapon_Sword_001", 17);
    w.taken = 0xabcdef01u;
    s2a_coop_enemy_weapon_encode(&w, wbuf);
    CHECK(s2a_coop_enemy_weapon_decode(wbuf, sizeof wbuf - 1, &wq) == 0, "WEAPON 长度不符拒绝");

    // ---- ENEMY_WEAPON_REST 55 ----
    s2a_coop_enemy_weapon_rest r;
    memset(&r, 0, sizeof r);
    r.hash = 0x12345678u;
    r.slot = 0;
    r.held = 0;
    snprintf(r.name, sizeof r.name, "Weapon_Sword_001");
    r.pos[0] = 1.5f; r.pos[1] = -2.25f; r.pos[2] = 3.0f;
    r.rot[3] = 1.0f;
    CHECK(s2a_coop_enemy_weapon_rest_ok(&r) == 1, "REST 掉落合法");
    uint8_t rbuf[S2A_COOP_ENEMY_WEAPON_REST_SIZE];
    CHECK(s2a_coop_enemy_weapon_rest_encode(&r, rbuf) == 1, "REST 编码");
    CHECK(rbuf[4] == 0 && rbuf[5] == 0 && rbuf[8] == 'W' && rbuf[43] == 0x3f && rbuf[67] == 0x3f, "REST 字段偏移");
    s2a_coop_enemy_weapon_rest rq;
    CHECK(s2a_coop_enemy_weapon_rest_decode(rbuf, sizeof rbuf, &rq) == 1 && rq.pos[1] == -2.25f &&
          rq.rot[3] == 1.0f && !strcmp(rq.name, r.name), "REST 回读");
    r.rot[3] = 0.5f; CHECK(s2a_coop_enemy_weapon_rest_ok(&r) == 0, "REST 非单位四元数拒绝"); r.rot[3] = 1.0f;
    r.pos[1] = INFINITY; CHECK(s2a_coop_enemy_weapon_rest_ok(&r) == 0, "REST pos 非有限拒绝"); r.pos[1] = 0.0f;
    r.pos[0] = 100000.0f; CHECK(s2a_coop_enemy_weapon_rest_ok(&r) == 0, "REST pos 越界拒绝"); r.pos[0] = 1.5f;
    r.slot = 1; CHECK(s2a_coop_enemy_weapon_rest_ok(&r) == 0, "REST 只允许槽 0"); r.slot = 0;
    r.held = 2; CHECK(s2a_coop_enemy_weapon_rest_ok(&r) == 0, "REST held 非法拒绝"); r.held = 0;
    r.pad[0] = 1; CHECK(s2a_coop_enemy_weapon_rest_ok(&r) == 0, "REST pad 非 0 拒绝"); r.pad[0] = 0;
    memcpy(r.name, "Weapon_", 7); r.name[7] = 0;
    CHECK(s2a_coop_enemy_weapon_rest_ok(&r) == 0, "REST 名不能只是前缀");
    snprintf(r.name, sizeof r.name, "Weapon_Sword_001");
    r.held = 1;
    CHECK(s2a_coop_enemy_weapon_rest_ok(&r) == 0, "REST held=1 但 pos/rot 非 0 拒绝");
    memset(r.pos, 0, sizeof r.pos); memset(r.rot, 0, sizeof r.rot);
    CHECK(s2a_coop_enemy_weapon_rest_ok(&r) == 1, "REST held=1 零点合法");
    CHECK(s2a_coop_enemy_weapon_rest_decode(rbuf, sizeof rbuf - 1, &rq) == 0, "REST 长度不符拒绝");

    // ---- 敌人武器槽状态 ----
    s2a_coop_weapon_state_init(&g_ws, 3);
    CHECK(s2a_coop_weapon_state_find(&g_ws, 0x12345678u) == NULL, "槽状态初始为空");
    s2a_coop_enemy_weapon w0 = {0};
    w0.hash = 0x12345678u; w0.slot = 0; snprintf(w0.name, sizeof w0.name, "Weapon_Sword_001");
    CHECK(s2a_coop_weapon_state_apply_weapon(&g_ws, 3, &w0) == 1, "槽状态记入武器");
    const s2a_coop_enemy_weapon_slot *sl = s2a_coop_weapon_state_find(&g_ws, w0.hash);
    CHECK(sl && !strcmp(sl->name[0], "Weapon_Sword_001") && sl->name[1][0] == 0 && sl->loose == 0, "槽 0 内容");
    CHECK(s2a_coop_weapon_state_apply_weapon(&g_ws, 3, &w0) == 1 && g_ws.n == 1, "槽状态重复事件幂等");
    s2a_coop_enemy_weapon w1 = {0};
    w1.hash = w0.hash; w1.slot = 1; snprintf(w1.name, sizeof w1.name, "Weapon_Shield_001"); w1.taken = 0x55u;
    CHECK(s2a_coop_weapon_state_apply_weapon(&g_ws, 3, &w1) == 1, "槽 1 记入盾");
    sl = s2a_coop_weapon_state_find(&g_ws, w0.hash);
    CHECK(sl && !strcmp(sl->name[1], "Weapon_Shield_001") && sl->taken[1] == 0x55u, "槽 1 内容");
    CHECK(s2a_coop_weapon_state_apply_rest(&g_ws, 3, &r) == 1 && sl->loose == 0, "手持事件在槽匹配时接受");

    s2a_coop_enemy_weapon_rest rd = {0};
    rd.hash = w0.hash; rd.slot = 0; rd.held = 0; snprintf(rd.name, sizeof rd.name, "Weapon_Sword_001");
    rd.pos[0] = 4.0f; rd.rot[3] = 1.0f;
    CHECK(s2a_coop_weapon_state_apply_rest(&g_ws, 3, &rd) == 1, "掉落姿态应用");
    sl = s2a_coop_weapon_state_find(&g_ws, w0.hash);
    CHECK(sl && sl->loose == 1 && sl->loose_pos[0] == 4.0f && sl->loose_rot[3] == 1.0f, "掉落姿态记入");
    s2a_coop_enemy_weapon_rest rh = rd;
    memset(rh.pos, 0, sizeof rh.pos); memset(rh.rot, 0, sizeof rh.rot); rh.held = 1;
    CHECK(s2a_coop_weapon_state_apply_rest(&g_ws, 3, &rh) == 1 && sl->loose == 0, "手持事件清掉落标记");
    CHECK(s2a_coop_weapon_state_apply_rest(&g_ws, 3, &rd) == 1 && sl->loose == 1, "再次掉落");
    s2a_coop_enemy_weapon_rest wrong = rd;
    snprintf(wrong.name, sizeof wrong.name, "Weapon_Sword_002");
    CHECK(s2a_coop_weapon_state_apply_rest(&g_ws, 3, &wrong) == 0 && sl->loose == 1, "名字不符的掉落姿态拒绝");
    s2a_coop_enemy_weapon empty = w0;
    memset(empty.name, 0, sizeof empty.name);
    CHECK(s2a_coop_weapon_state_apply_weapon(&g_ws, 3, &empty) == 1, "武器槽清空");
    sl = s2a_coop_weapon_state_find(&g_ws, w0.hash);
    CHECK(sl && sl->name[0][0] == 0 && sl->loose == 0, "槽清空同时清掉落标记");
    CHECK(s2a_coop_weapon_state_apply_weapon(&g_ws, 4, &w0) == 0, "旧代次武器事件拒绝");
    CHECK(s2a_coop_weapon_state_apply_rest(&g_ws, 4, &rd) == 0, "旧代次掉落事件拒绝");
    s2a_coop_weapon_state_generation(&g_ws, 4);
    CHECK(g_ws.n == 0 && s2a_coop_weapon_state_find(&g_ws, w0.hash) == NULL, "换代次清空武器槽");

    if (fails) { printf("✗ t_s2a_coop_worldev：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_worldev\n");
    return 0;
}
