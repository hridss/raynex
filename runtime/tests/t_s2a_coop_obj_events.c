// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W3 物体 / 掉落 / 树 / 火 / 冰可靠事件（10/11/17/18/20/21/27/28/52/54）编解码与校验单测。
#include "../src/s2a_coop_obj_events.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

static int test_drop_name(const char *name, size_t cap) {
    (void)cap;
    return !strncmp(name, "Weapon_", 7) || !strncmp(name, "Item_", 5) || !strncmp(name, "Obj_", 4) ||
           !strncmp(name, "Animal_Insect_", 14) || !strncmp(name, "BeeHome", 7);
}

int main(void) {
    s2a_coop_obj_events_set_drop_name_validator(test_drop_name);
    CHECK(S2A_COOP_EV_DROP == 10 && S2A_COOP_EV_DROP_GONE == 11 && S2A_COOP_EV_ICE == 17 &&
          S2A_COOP_EV_TREE == 18 && S2A_COOP_EV_TRUNK == 20 && S2A_COOP_EV_TREE_HIT == 21 &&
          S2A_COOP_EV_FIRE == 27 && S2A_COOP_EV_GRASSFIRE == 28 && S2A_COOP_EV_TREE_LIVE == 52 &&
          S2A_COOP_EV_FRUIT == 54, "事件号与 07 注册表一致");
    CHECK(sizeof(s2a_coop_drop) == 112 && sizeof(s2a_coop_drop_gone) == 8 && sizeof(s2a_coop_ice) == 60 &&
          sizeof(s2a_coop_tree) == 24 && sizeof(s2a_coop_trunk) == 52 && sizeof(s2a_coop_tree_hit) == 20 &&
          sizeof(s2a_coop_fire) == 24 && sizeof(s2a_coop_grassfire) == 16 && sizeof(s2a_coop_tree_live) == 112 &&
          sizeof(s2a_coop_fruit) == 64, "结构尺寸与参考一致");
    uint8_t buf[128];

    // DROP 10
    s2a_coop_drop dr;
    memset(&dr, 0, sizeof dr);
    dr.id = S2A_COOP_DROP_ID | 1; dr.area = 7;
    dr.pos[0] = 1; dr.pos[1] = 2; dr.pos[2] = 3;
    dr.life = -1; dr.flags = S2A_COOP_DROP_F_TREE | S2A_COOP_DROP_F_LIVE;
    snprintf(dr.name, sizeof dr.name, "Weapon_Sword_001");
    CHECK(s2a_coop_drop_ok(&dr) == 1, "DROP 合法（零四元数 + TREE|LIVE）");
    CHECK(s2a_coop_drop_encode(&dr, buf) == 1 && (buf[3] & 0x80) && buf[36] == 0xff && buf[40] == 12 &&
          buf[44] == 'W', "DROP 字段偏移");
    s2a_coop_drop drq;
    CHECK(s2a_coop_drop_decode(buf, 112, &drq) == 1 && drq.life == -1 && drq.flags == 12 &&
          !strcmp(drq.name, "Weapon_Sword_001") && drq.pos[1] == 2, "DROP 回读");
    CHECK(s2a_coop_drop_decode(buf, 111, &drq) == 0, "DROP 长度不符拒绝");
    dr.rot[3] = 1;
    CHECK(s2a_coop_drop_ok(&dr) == 1, "DROP 单位四元数合法");
    dr.rot[3] = 0.5f; CHECK(s2a_coop_drop_ok(&dr) == 0, "DROP 非单位四元数拒绝"); memset(dr.rot, 0, sizeof dr.rot);
    dr.id = 1; CHECK(s2a_coop_drop_ok(&dr) == 0, "DROP id 缺 bit31 拒绝"); dr.id = S2A_COOP_DROP_ID | 1;
    dr.life = -2; CHECK(s2a_coop_drop_ok(&dr) == 0, "DROP life 下界拒绝"); dr.life = 10000001;
    CHECK(s2a_coop_drop_ok(&dr) == 0, "DROP life 上界拒绝"); dr.life = -1;
    dr.flags = S2A_COOP_DROP_F_LIVE;
    CHECK(s2a_coop_drop_ok(&dr) == 0, "DROP LIVE 必须带 TREE 拒绝");
    dr.flags = S2A_COOP_DROP_F_TREE | S2A_COOP_DROP_F_LIVE | S2A_COOP_DROP_F_MOVING;
    CHECK(s2a_coop_drop_ok(&dr) == 0, "DROP LIVE 与 MOVING 互斥拒绝"); dr.flags = S2A_COOP_DROP_F_UPDATE;
    dr.pad[1] = 1; CHECK(s2a_coop_drop_ok(&dr) == 0, "DROP pad 非 0 拒绝"); dr.pad[1] = 0;
    dr.vel[0] = 61; CHECK(s2a_coop_drop_ok(&dr) == 0, "DROP 速度越界拒绝"); dr.vel[0] = 0;
    dr.angvel[1] = 32513; CHECK(s2a_coop_drop_ok(&dr) == 0, "DROP 角速度越界拒绝"); dr.angvel[1] = 0;
    dr.pad2 = 1; CHECK(s2a_coop_drop_ok(&dr) == 0, "DROP pad2 非 0 拒绝"); dr.pad2 = 0;
    snprintf(dr.name, sizeof dr.name, "Sword_001");
    CHECK(s2a_coop_drop_ok(&dr) == 0, "DROP 名称前缀非法拒绝");
    snprintf(dr.name, sizeof dr.name, "Weapon_Sword-001");
    CHECK(s2a_coop_drop_ok(&dr) == 0, "DROP 名称非法字符拒绝");
    snprintf(dr.name, sizeof dr.name, "BeeHome");
    CHECK(s2a_coop_drop_ok(&dr) == 1, "DROP BeeHome 合法");
    snprintf(dr.name, sizeof dr.name, "Animal_Insect_A");
    CHECK(s2a_coop_drop_ok(&dr) == 1, "DROP Animal_Insect_ 合法");
    memset(dr.name, 'A', sizeof dr.name);
    CHECK(s2a_coop_drop_ok(&dr) == 0, "DROP 名称未 NUL 结尾拒绝");

    // DROP_GONE 11
    s2a_coop_drop_gone dg;
    memset(&dg, 0, sizeof dg);
    dg.id = S2A_COOP_DROP_ID | 9; dg.reason = S2A_COOP_DROP_PICKED;
    CHECK(s2a_coop_drop_gone_ok(&dg) == 1, "DROP_GONE 合法");
    CHECK(s2a_coop_drop_gone_encode(&dg, buf) == 1 && buf[4] == 1, "DROP_GONE 偏移");
    s2a_coop_drop_gone dgq;
    CHECK(s2a_coop_drop_gone_decode(buf, 8, &dgq) == 1 && dgq.id == dg.id && dgq.reason == 1, "DROP_GONE 回读");
    dg.reason = 3; CHECK(s2a_coop_drop_gone_ok(&dg) == 0, "DROP_GONE reason 非法拒绝");
    dg.reason = S2A_COOP_DROP_VANISHED; dg.pad[0] = 1;
    CHECK(s2a_coop_drop_gone_ok(&dg) == 0, "DROP_GONE pad 非 0 拒绝");
    dg.pad[0] = 0; dg.id = 1; CHECK(s2a_coop_drop_gone_ok(&dg) == 0, "DROP_GONE id 缺 bit31 拒绝");

    // ICE 17
    s2a_coop_ice ice;
    memset(&ice, 0, sizeof ice);
    ice.id = S2A_COOP_ICE_ID | 2; ice.area = 3; ice.kind = S2A_COOP_ICE_CREATE;
    ice.m[0] = 1; ice.m[5] = 1; ice.m[10] = 1; ice.m[3] = 10; ice.m[7] = 20; ice.m[11] = 30;
    CHECK(s2a_coop_ice_ok(&ice) == 1, "ICE CREATE 合法");
    CHECK(s2a_coop_ice_encode(&ice, buf) == 1 && buf[8] == 1 && buf[27] == 0x41, "ICE 偏移");
    s2a_coop_ice iq;
    CHECK(s2a_coop_ice_decode(buf, 60, &iq) == 1 && iq.kind == 1 && iq.m[3] == 10 && iq.m[11] == 30, "ICE 回读");
    ice.kind = S2A_COOP_ICE_GONE; memset(ice.m, 0, sizeof ice.m);
    CHECK(s2a_coop_ice_ok(&ice) == 1, "ICE GONE 不要求矩阵");
    ice.kind = 3; CHECK(s2a_coop_ice_ok(&ice) == 0, "ICE kind 非法拒绝");
    ice.kind = S2A_COOP_ICE_CREATE; ice.m[0] = 2;
    CHECK(s2a_coop_ice_ok(&ice) == 0, "ICE 旋转行长度不符拒绝"); ice.m[0] = 1;
    ice.m[3] = 100001; CHECK(s2a_coop_ice_ok(&ice) == 0, "ICE 平移越界拒绝"); ice.m[3] = 10;
    ice.pad[2] = 1; CHECK(s2a_coop_ice_ok(&ice) == 0, "ICE pad 非 0 拒绝"); ice.pad[2] = 0;
    ice.id = 2; CHECK(s2a_coop_ice_ok(&ice) == 0, "ICE id 缺 bit31 拒绝");

    // TREE 18
    s2a_coop_tree tr;
    memset(&tr, 0, sizeof tr);
    tr.hash = 11; tr.area = 12; tr.instant = 1;
    CHECK(s2a_coop_tree_ok(&tr) == 1, "TREE 合法（零方向 + 立即）");
    CHECK(s2a_coop_tree_encode(&tr, buf) == 1 && buf[0] == 11 && buf[20] == 1, "TREE 偏移");
    s2a_coop_tree tq;
    CHECK(s2a_coop_tree_decode(buf, 24, &tq) == 1 && tq.instant == 1 && tq.hash == 11, "TREE 回读");
    tr.instant = 2; CHECK(s2a_coop_tree_ok(&tr) == 0, "TREE instant 非 0/1 拒绝"); tr.instant = 0;
    tr.dir[0] = 1.02f; CHECK(s2a_coop_tree_ok(&tr) == 0, "TREE 方向越界拒绝"); tr.dir[0] = 1;
    tr.pad[0] = 1; CHECK(s2a_coop_tree_ok(&tr) == 0, "TREE pad 非 0 拒绝");

    // TRUNK 20
    s2a_coop_trunk tk;
    memset(&tk, 0, sizeof tk);
    tk.hash = 21; tk.area = 22; tk.gen = 1; tk.flags = S2A_COOP_TRUNK_REST; tk.rot[3] = 1;
    CHECK(s2a_coop_trunk_ok(&tk) == 1, "TRUNK REST 合法");
    CHECK(s2a_coop_trunk_encode(&tk, buf) == 1 && buf[0] == 21 && buf[8] == 1 && buf[10] == 1, "TRUNK 偏移");
    s2a_coop_trunk tkq;
    CHECK(s2a_coop_trunk_decode(buf, 52, &tkq) == 1 && tkq.gen == 1 && tkq.rot[3] == 1, "TRUNK 回读");
    tk.flags = S2A_COOP_TRUNK_GONE; memset(tk.rot, 0, sizeof tk.rot);
    CHECK(s2a_coop_trunk_ok(&tk) == 1, "TRUNK GONE 不要求姿态");
    tk.flags = 4; CHECK(s2a_coop_trunk_ok(&tk) == 0, "TRUNK flags 非法拒绝"); tk.flags = S2A_COOP_TRUNK_REST;
    tk.gen = 0; CHECK(s2a_coop_trunk_ok(&tk) == 0, "TRUNK gen 0 拒绝"); tk.gen = 1;
    tk.pad = 1; CHECK(s2a_coop_trunk_ok(&tk) == 0, "TRUNK pad 非 0 拒绝"); tk.pad = 0;
    tk.rot[3] = 0.5f; CHECK(s2a_coop_trunk_ok(&tk) == 0, "TRUNK 四元数非单位拒绝"); tk.rot[3] = 1;
    tk.vel[0] = 50.1f; CHECK(s2a_coop_trunk_ok(&tk) == 0, "TRUNK 速度越界拒绝"); tk.vel[0] = 0;

    // TREE_HIT 21
    s2a_coop_tree_hit th;
    memset(&th, 0, sizeof th);
    th.hash = 31; th.area = 32; th.life = 50; th.from[0] = 100; th.from[1] = 200;
    CHECK(s2a_coop_tree_hit_ok(&th) == 1, "TREE_HIT 合法");
    CHECK(s2a_coop_tree_hit_encode(&th, buf) == 1 && buf[8] == 50 && buf[15] == 0x42, "TREE_HIT 偏移");
    s2a_coop_tree_hit thq;
    CHECK(s2a_coop_tree_hit_decode(buf, 20, &thq) == 1 && thq.life == 50 && thq.from[1] == 200, "TREE_HIT 回读");
    th.life = 0; CHECK(s2a_coop_tree_hit_ok(&th) == 0, "TREE_HIT life 0 拒绝");
    th.life = S2A_COOP_TREE_LIFE_MAX + 1; CHECK(s2a_coop_tree_hit_ok(&th) == 0, "TREE_HIT life 越界拒绝");
    th.life = 1; th.from[0] = NAN; CHECK(s2a_coop_tree_hit_ok(&th) == 0, "TREE_HIT from 非有限拒绝");

    // FIRE 27
    s2a_coop_fire fi;
    memset(&fi, 0, sizeof fi);
    fi.area = 1; fi.pos[0] = 1; fi.on = 1; fi.flags = S2A_COOP_FIRE_BLUE;
    CHECK(s2a_coop_fire_ok(&fi) == 1, "FIRE 合法（按位置匹配 hash=0）");
    CHECK(s2a_coop_fire_encode(&fi, buf) == 1 && buf[20] == 1 && buf[21] == 1, "FIRE 偏移");
    s2a_coop_fire fq;
    CHECK(s2a_coop_fire_decode(buf, 24, &fq) == 1 && fq.on == 1 && fq.flags == 1 && fq.pos[0] == 1, "FIRE 回读");
    fi.on = 2; CHECK(s2a_coop_fire_ok(&fi) == 0, "FIRE on 非 0/1 拒绝"); fi.on = 0;
    fi.flags = 2; CHECK(s2a_coop_fire_ok(&fi) == 0, "FIRE flags 未定义位拒绝"); fi.flags = 0;
    fi.area = 0; CHECK(s2a_coop_fire_ok(&fi) == 0, "FIRE area 0 拒绝"); fi.area = 1;
    fi.pad[1] = 1; CHECK(s2a_coop_fire_ok(&fi) == 0, "FIRE pad 非 0 拒绝");

    // GRASSFIRE 28
    s2a_coop_grassfire gf;
    memset(&gf, 0, sizeof gf);
    gf.area = 1; gf.pos[0] = 1; gf.pos[1] = 2; gf.pos[2] = 3;
    CHECK(s2a_coop_grassfire_ok(&gf) == 1, "GRASSFIRE 合法");
    CHECK(s2a_coop_grassfire_encode(&gf, buf) == 1 && buf[0] == 1 && buf[7] == 0x3f, "GRASSFIRE 偏移");
    s2a_coop_grassfire gfq;
    CHECK(s2a_coop_grassfire_decode(buf, 16, &gfq) == 1 && gfq.pos[2] == 3, "GRASSFIRE 回读");
    gf.area = 0; CHECK(s2a_coop_grassfire_ok(&gf) == 0, "GRASSFIRE area 0 拒绝"); gf.area = 1;
    gf.pos[1] = INFINITY; CHECK(s2a_coop_grassfire_ok(&gf) == 0, "GRASSFIRE 非有限位置拒绝");

    // TREE_LIVE 52
    s2a_coop_tree_live tl;
    memset(&tl, 0, sizeof tl);
    tl.area = 1; tl.n = 2; tl.e[0].hash = 5; tl.e[0].life = 0; tl.e[1].hash = 6; tl.e[1].life = 100;
    CHECK(s2a_coop_tree_live_ok(&tl) == 1, "TREE_LIVE 合法");
    CHECK(s2a_coop_tree_live_encode(&tl, buf) == 1 && buf[4] == 2 && buf[8] == 5, "TREE_LIVE 偏移");
    s2a_coop_tree_live tlq;
    CHECK(s2a_coop_tree_live_decode(buf, 112, &tlq) == 1 && tlq.n == 2 && tlq.e[1].hash == 6 &&
          tlq.e[1].life == 100, "TREE_LIVE 回读");
    tl.n = 0; CHECK(s2a_coop_tree_live_ok(&tl) == 0, "TREE_LIVE n 0 拒绝"); tl.n = 2;
    tl.n = S2A_COOP_TREE_LIVE_N + 1; CHECK(s2a_coop_tree_live_ok(&tl) == 0, "TREE_LIVE n 越界拒绝"); tl.n = 2;
    tl.e[2].hash = 1; CHECK(s2a_coop_tree_live_ok(&tl) == 0, "TREE_LIVE 未用项非 0 拒绝"); tl.e[2].hash = 0;
    tl.e[0].hash = 0; CHECK(s2a_coop_tree_live_ok(&tl) == 0, "TREE_LIVE 有效项 hash 0 拒绝"); tl.e[0].hash = 5;
    tl.e[0].life = S2A_COOP_TREE_LIFE_MAX + 1; CHECK(s2a_coop_tree_live_ok(&tl) == 0, "TREE_LIVE life 越界拒绝");
    tl.e[0].life = 0; tl.pad[2] = 1; CHECK(s2a_coop_tree_live_ok(&tl) == 0, "TREE_LIVE pad 非 0 拒绝");

    // FRUIT 54
    s2a_coop_fruit fr;
    memset(&fr, 0, sizeof fr);
    fr.hash = 41; fr.area = 42; fr.kind = S2A_COOP_FRUIT_REST; fr.pos[0] = 1; fr.rot[3] = 1;
    CHECK(s2a_coop_fruit_ok(&fr) == 1, "FRUIT REST 合法");
    CHECK(s2a_coop_fruit_encode(&fr, buf) == 1 && buf[8] == 1 && buf[15] == 0x3f, "FRUIT 偏移");
    s2a_coop_fruit frq;
    CHECK(s2a_coop_fruit_decode(buf, 64, &frq) == 1 && frq.kind == S2A_COOP_FRUIT_REST && frq.rot[3] == 1,
          "FRUIT 回读");
    fr.kind = S2A_COOP_FRUIT_MOVE; fr.vel[0] = 1; fr.ang[2] = 2;
    CHECK(s2a_coop_fruit_ok(&fr) == 1, "FRUIT MOVE 合法");
    fr.vel[0] = 61; CHECK(s2a_coop_fruit_ok(&fr) == 0, "FRUIT MOVE 速度越界拒绝"); fr.vel[0] = 1;
    fr.kind = S2A_COOP_FRUIT_REST;
    CHECK(s2a_coop_fruit_ok(&fr) == 0, "FRUIT REST 速度必须 0 拒绝"); fr.vel[0] = 0; fr.ang[2] = 0;
    fr.kind = S2A_COOP_FRUIT_TAKEN; memset(fr.pos, 0, sizeof fr.pos); memset(fr.rot, 0, sizeof fr.rot);
    CHECK(s2a_coop_fruit_ok(&fr) == 1, "FRUIT TAKEN 零点合法");
    fr.pos[0] = 1; CHECK(s2a_coop_fruit_ok(&fr) == 0, "FRUIT TAKEN 位置非 0 拒绝"); fr.pos[0] = 0;
    fr.kind = 5; CHECK(s2a_coop_fruit_ok(&fr) == 0, "FRUIT kind 非法拒绝"); fr.kind = S2A_COOP_FRUIT_REST;
    fr.rot[3] = 0.5f; CHECK(s2a_coop_fruit_ok(&fr) == 0, "FRUIT 非单位四元数拒绝"); fr.rot[3] = 1;
    fr.pad[0] = 1; CHECK(s2a_coop_fruit_ok(&fr) == 0, "FRUIT pad 非 0 拒绝"); fr.pad[0] = 0;
    fr.pos[1] = 100001; CHECK(s2a_coop_fruit_ok(&fr) == 0, "FRUIT 位置越界拒绝");

    // 分发校验
    {
        uint8_t b[128];
        s2a_coop_tree_hit h0 = {0};
        h0.hash = 1; h0.area = 2; h0.life = 1;
        CHECK(s2a_coop_tree_hit_encode(&h0, b) == 1 && s2a_coop_obj_events_check(S2A_COOP_EV_TREE_HIT, b, 20) == 1,
              "分发 TREE_HIT 通过");
        CHECK(s2a_coop_obj_events_check(S2A_COOP_EV_TREE_HIT, b, 19) == 0, "分发 TREE_HIT 截短拒绝");
        CHECK(s2a_coop_obj_events_check(123, b, 20) == 0, "分发未知类型拒绝");
        s2a_coop_fire f0 = {0};
        f0.area = 1; f0.on = 1;
        CHECK(s2a_coop_fire_encode(&f0, b) == 1 && s2a_coop_obj_events_check(S2A_COOP_EV_FIRE, b, 24) == 1,
              "分发 FIRE 通过");
        s2a_coop_ice i0 = {0};
        i0.id = S2A_COOP_ICE_ID | 1; i0.area = 1; i0.kind = S2A_COOP_ICE_GONE;
        CHECK(s2a_coop_ice_encode(&i0, b) == 1 && s2a_coop_obj_events_check(S2A_COOP_EV_ICE, b, 60) == 1,
              "分发 ICE 通过");
    }

    // B1 EV_OBJ 8：投放物松手（RELEASE）/ 碎掉（GONE），48 B，单位四元数，速度上限 25 m/s。
    {
        uint8_t b[64];
        s2a_coop_obj_ev o = {0};
        o.hash = 0x1234u; o.gen = 7; o.kind = S2A_COOP_OBJ_RELEASE;
        o.pos[0] = 1.0f; o.pos[1] = 2.0f; o.pos[2] = 3.0f;
        o.rot[3] = 1.0f;
        o.vel[1] = 0.5f;
        CHECK(sizeof o == 48, "EV_OBJ 布局 48 字节");
        CHECK(s2a_coop_obj_ev_encode(&o, b) == 1 && s2a_coop_obj_events_check(S2A_COOP_EV_OBJ, b, 48) == 1,
              "分发 EV_OBJ release 通过");
        s2a_coop_obj_ev back = {0};
        CHECK(s2a_coop_obj_ev_decode(b, 48, &back) == 1 && back.hash == o.hash && back.gen == 7 &&
                  back.kind == S2A_COOP_OBJ_RELEASE,
              "EV_OBJ 往返");
        CHECK(s2a_coop_obj_events_check(S2A_COOP_EV_OBJ, b, 47) == 0, "EV_OBJ 截短拒绝");
        CHECK(s2a_coop_obj_events_check(S2A_COOP_EV_OBJ, b, 49) == 0, "EV_OBJ 超长拒绝");
        s2a_coop_obj_ev bad = o;
        bad.hash = 0;
        CHECK(s2a_coop_obj_ev_ok(&bad) == 0, "EV_OBJ hash=0 拒绝");
        bad = o;
        bad.kind = 3;
        CHECK(s2a_coop_obj_ev_ok(&bad) == 0, "EV_OBJ 未知 kind 拒绝");
        bad = o;
        bad.vel[0] = 26.0f;
        CHECK(s2a_coop_obj_ev_ok(&bad) == 0, "EV_OBJ 速度超 25 m/s 拒绝");
        bad = o;
        bad.rot[0] = 1.0f;
        bad.rot[3] = 1.0f;
        CHECK(s2a_coop_obj_ev_ok(&bad) == 0, "EV_OBJ 非单位四元数拒绝");
        bad = o;
        bad.pad = S2A_COOP_OBJ_FAR_BREAK;
        CHECK(s2a_coop_obj_ev_ok(&bad) == 1, "EV_OBJ pad=1（大世界破坏）接受");
        bad.pad = 2;
        CHECK(s2a_coop_obj_ev_ok(&bad) == 0, "EV_OBJ pad=2 拒绝");
        s2a_coop_obj_ev g = o;
        g.kind = S2A_COOP_OBJ_GONE;
        CHECK(s2a_coop_obj_ev_ok(&g) == 1, "EV_OBJ gone 通过");
    }

    if (fails) { printf("✗ t_s2a_coop_obj_events：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_obj_events\n");
    return 0;
}
