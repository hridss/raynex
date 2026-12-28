// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W5/W7/W8 其余可靠事件（19/24/25/26/30/33/39/41/44/48/49）编解码与校验单测。
#include "../src/s2a_coop_misc_events.h"
#include "../../mods/botw_coop/botw_species.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    s2a_coop_species_set_tables(BOTW_WILD_NAMES, BOTW_WILD_N, BOTW_FAUNA_NAMES, BOTW_FAUNA_N);
    CHECK(S2A_COOP_EV_WORLD == 1 && S2A_COOP_EV_ITEM == 2 && S2A_COOP_EV_CRITTER == 19 && S2A_COOP_EV_WILD_POLL == 24 && S2A_COOP_EV_WILD_ROSTER == 25 &&
          S2A_COOP_EV_FAUNA_GONE == 26 && S2A_COOP_EV_LIGHTNING == 30 && S2A_COOP_EV_BEAM == 33 &&
          S2A_COOP_EV_REVIVE == 39 && S2A_COOP_EV_REST == 41 && S2A_COOP_EV_BULLET == 44 &&
          S2A_COOP_EV_HOSTSAVE == 48 && S2A_COOP_EV_DROPBOLT == 49, "事件号与 07 注册表一致");
    CHECK(sizeof(s2a_coop_world) == 116 && sizeof(s2a_coop_item) == 68 && sizeof(s2a_coop_critter) == 20 && sizeof(s2a_coop_wild_poll) == 28 && sizeof(s2a_coop_wild_roster) == 116 &&
          sizeof(s2a_coop_fauna_gone) == 24 && sizeof(s2a_coop_lightning) == 24 && sizeof(s2a_coop_beam) == 40 &&
          sizeof(s2a_coop_revive) == 16 && sizeof(s2a_coop_rest) == 4 && sizeof(s2a_coop_bullet) == 24 &&
          sizeof(s2a_coop_hostsave) == 8 && sizeof(s2a_coop_dropbolt) == 16, "结构尺寸与参考一致");
    CHECK(!strcmp(s2a_coop_wild_name(1), "Animal_Insect_A") && !strcmp(s2a_coop_wild_name(23), "Animal_Insect_Z") &&
          s2a_coop_wild_name(24) == NULL && s2a_coop_wild_name(0) == NULL, "wild 物种表边界");
    CHECK(s2a_coop_wild_species("Animal_Insect_AA") == 2 && s2a_coop_wild_species("Animal_Crow_A") == 0,
          "wild 物种名查号");
    CHECK(!strcmp(s2a_coop_fauna_name(1), "Animal_Crow_A") && !strcmp(s2a_coop_fauna_name(53), "Animal_Insect_Z") &&
          s2a_coop_fauna_name(54) == NULL, "fauna 物种表边界");
    CHECK(s2a_coop_fauna_species("Animal_Fish_X") != 0 && s2a_coop_fauna_species("Animal_Nope") == 0,
          "fauna 物种名查号");
    uint8_t buf[128];

    // WORLD 1 / ITEM 2
    s2a_coop_world wd;
    memset(&wd, 0, sizeof wd);
    wd.pos[0] = 1; wd.pos[1] = 2; wd.pos[2] = 3;
    wd.hashid = 0x12345678u;
    snprintf(wd.flag, sizeof wd.flag, "MainField_Korok_123");
    wd.area = 0x01020304u;
    CHECK(s2a_coop_world_ok(&wd) == 1, "WORLD 合法");
    {
        uint8_t wb[116];
        CHECK(s2a_coop_world_encode(&wd, wb) == 1 && wb[3] == 0x3f && wb[12] == 0x78 && wb[16] == 'M' &&
              wb[112] == 0x04 && wb[115] == 0x01, "WORLD 偏移");
        s2a_coop_world wq;
        CHECK(s2a_coop_world_decode(wb, 116, &wq) == 1 && wq.hashid == wd.hashid && wq.area == wd.area &&
              !strcmp(wq.flag, wd.flag) && wq.pos[1] == 2, "WORLD 回读");
        CHECK(s2a_coop_world_decode(wb, 115, &wq) == 0, "WORLD 长度不符拒绝");
        CHECK(s2a_coop_misc_events_check(S2A_COOP_EV_WORLD, wb, 116) == 1, "分发 WORLD 通过");
    }
    wd.flag[0] = 0; CHECK(s2a_coop_world_ok(&wd) == 0, "WORLD 空 flag 拒绝");
    memset(wd.flag, 'A', sizeof wd.flag); CHECK(s2a_coop_world_ok(&wd) == 0, "WORLD flag 未 NUL 结尾拒绝");
    snprintf(wd.flag, sizeof wd.flag, "MainField_Korok_123");
    wd.flag[sizeof wd.flag - 1] = 'X'; CHECK(s2a_coop_world_ok(&wd) == 0, "WORLD NUL 后非 0 拒绝");
    wd.flag[sizeof wd.flag - 1] = 0;
    wd.flag[1] = ' '; CHECK(s2a_coop_world_ok(&wd) == 0, "WORLD flag 含空格拒绝"); wd.flag[1] = 'a';
    wd.pos[2] = NAN; CHECK(s2a_coop_world_ok(&wd) == 0, "WORLD 非有限位置拒绝");

    s2a_coop_item it;
    memset(&it, 0, sizeof it);
    it.count = 3; snprintf(it.name, sizeof it.name, "Obj_KorokNuts");
    CHECK(s2a_coop_item_ok(&it) == 1, "ITEM 合法");
    {
        uint8_t ib[68];
        CHECK(s2a_coop_item_encode(&it, ib) == 1 && ib[0] == 3 && ib[4] == 'O', "ITEM 偏移");
        s2a_coop_item iq;
        CHECK(s2a_coop_item_decode(ib, 68, &iq) == 1 && iq.count == 3 && !strcmp(iq.name, "Obj_KorokNuts"),
              "ITEM 回读");
        CHECK(s2a_coop_item_decode(ib, 67, &iq) == 0, "ITEM 长度不符拒绝");
        CHECK(s2a_coop_misc_events_check(S2A_COOP_EV_ITEM, ib, 68) == 1, "分发 ITEM 通过");
    }
    it.count = 0; CHECK(s2a_coop_item_ok(&it) == 0, "ITEM count 0 拒绝");
    it.count = 1000; CHECK(s2a_coop_item_ok(&it) == 0, "ITEM count 越界拒绝"); it.count = 1;
    memset(it.name, 0, sizeof it.name);
    snprintf(it.name, sizeof it.name, "Weapon_Sword_001");
    it.name[17] = (char)0xb1; it.name[18] = 0x02;
    CHECK(s2a_coop_item_ok(&it) == 1, "ITEM NUL 后 weaponbonus 二进制数据允许");
    memset(it.name, 0, sizeof it.name);
    CHECK(s2a_coop_item_ok(&it) == 0, "ITEM 空名拒绝");
    memset(it.name, 'A', sizeof it.name); CHECK(s2a_coop_item_ok(&it) == 0, "ITEM 未 NUL 结尾拒绝");
    snprintf(it.name, sizeof it.name, "Obj_A\x01");
    CHECK(s2a_coop_item_ok(&it) == 0, "ITEM 名称控制字符拒绝");

    // CRITTER 19
    s2a_coop_critter cr;
    memset(&cr, 0, sizeof cr);
    cr.hash = 1; cr.area = 2; cr.pos[0] = 1; cr.pos[1] = 2; cr.pos[2] = 3;
    CHECK(s2a_coop_critter_ok(&cr) == 1, "CRITTER 合法");
    CHECK(s2a_coop_critter_encode(&cr, buf) == 1 && buf[0] == 1 && buf[11] == 0x3f, "CRITTER 偏移");
    s2a_coop_critter crq;
    CHECK(s2a_coop_critter_decode(buf, 20, &crq) == 1 && crq.area == 2 && crq.pos[2] == 3, "CRITTER 回读");
    cr.hash = 0; CHECK(s2a_coop_critter_ok(&cr) == 0, "CRITTER hash 0 拒绝"); cr.hash = 1;
    cr.pos[1] = 100001; CHECK(s2a_coop_critter_ok(&cr) == 0, "CRITTER 位置越界拒绝");

    // WILD_POLL 24
    s2a_coop_wild_poll wp;
    memset(&wp, 0, sizeof wp);
    wp.area = 1; wp.token = 2; wp.previous = 3; wp.caught[0] = 4; wp.caught[1] = 5;
    CHECK(s2a_coop_wild_poll_ok(&wp) == 1, "WILD_POLL 合法");
    CHECK(s2a_coop_wild_poll_encode(&wp, buf) == 1 && buf[4] == 2 && buf[8] == 3 && buf[12] == 4, "WILD_POLL 偏移");
    s2a_coop_wild_poll wpq;
    CHECK(s2a_coop_wild_poll_decode(buf, 28, &wpq) == 1 && wpq.token == 2 && wpq.caught[1] == 5, "WILD_POLL 回读");
    wp.previous = 0; CHECK(s2a_coop_wild_poll_ok(&wp) == 0, "WILD_POLL caught 非空但 previous=0 拒绝");
    wp.previous = 3; wp.caught[1] = 4; CHECK(s2a_coop_wild_poll_ok(&wp) == 0, "WILD_POLL caught 重复拒绝");
    wp.caught[1] = 0; wp.token = 0; CHECK(s2a_coop_wild_poll_ok(&wp) == 0, "WILD_POLL token 0 拒绝");

    // WILD_ROSTER 25
    s2a_coop_wild_roster wr;
    memset(&wr, 0, sizeof wr);
    wr.area = 1; wr.token = 2;
    wr.animals[0].id = 10; wr.animals[0].species = 1; wr.animals[0].pos[0] = 1.0f; wr.animals[0].yaw = 0.5f;
    wr.animals[1].id = 11; wr.animals[1].species = 23; wr.animals[1].pos[0] = 2.0f; wr.animals[1].yaw = -0.5f;
    CHECK(s2a_coop_wild_roster_ok(&wr) == 1, "WILD_ROSTER 合法");
    CHECK(s2a_coop_wild_roster_encode(&wr, buf) == 1 && buf[20] == 10 && buf[24] == 1 && buf[44] == 11,
          "WILD_ROSTER 偏移");
    s2a_coop_wild_roster wrq;
    CHECK(s2a_coop_wild_roster_decode(buf, 116, &wrq) == 1 && wrq.animals[1].species == 23 &&
          wrq.animals[1].pos[0] == 2.0f && wrq.animals[0].yaw == 0.5f, "WILD_ROSTER 回读");
    wr.animals[0].species = 24; CHECK(s2a_coop_wild_roster_ok(&wr) == 0, "WILD_ROSTER 物种越界拒绝");
    wr.animals[0].species = 0; CHECK(s2a_coop_wild_roster_ok(&wr) == 0, "WILD_ROSTER 物种 0 拒绝");
    wr.animals[0].species = 1;
    wr.animals[1].id = 10; CHECK(s2a_coop_wild_roster_ok(&wr) == 0, "WILD_ROSTER id 重复拒绝"); wr.animals[1].id = 11;
    wr.animals[1].pos[0] = 0.5f; CHECK(s2a_coop_wild_roster_ok(&wr) == 0, "WILD_ROSTER 距离非递增拒绝");
    wr.animals[1].pos[0] = 2.0f;
    wr.animals[1].pos[0] = 25.0f; CHECK(s2a_coop_wild_roster_ok(&wr) == 0, "WILD_ROSTER 超出 24 m 拒绝");
    wr.animals[1].pos[0] = 2.0f;
    wr.animals[1].yaw = 3.15f; CHECK(s2a_coop_wild_roster_ok(&wr) == 0, "WILD_ROSTER yaw 越界拒绝");
    wr.animals[1].yaw = 0.0f;
    wr.animals[2].yaw = 1; CHECK(s2a_coop_wild_roster_ok(&wr) == 0, "WILD_ROSTER 未用项非 0 拒绝");
    wr.animals[2].yaw = 0;
    wr.animals[0].pos[0] = 0; wr.animals[1].pos[0] = 1.0f; wr.animals[0].id = 0;
    CHECK(s2a_coop_wild_roster_ok(&wr) == 0, "WILD_ROSTER 有效项在后面/空洞拒绝");
    wr.animals[0].id = 10;
    wr.center[0] = 100001.0f; CHECK(s2a_coop_wild_roster_ok(&wr) == 0, "WILD_ROSTER 中心越界拒绝");

    // FAUNA_GONE 26
    s2a_coop_fauna_gone fg;
    memset(&fg, 0, sizeof fg);
    fg.area = 1; fg.id = 2; fg.species = 1; fg.flags = S2A_COOP_FAUNA_PLACED; fg.why = S2A_COOP_FAUNA_CAUGHT;
    fg.pos[0] = 1;
    CHECK(s2a_coop_fauna_gone_ok(&fg) == 1, "FAUNA_GONE 合法");
    CHECK(s2a_coop_fauna_gone_encode(&fg, buf) == 1 && buf[8] == 1 && buf[9] == 1 && buf[10] == 1, "FAUNA_GONE 偏移");
    s2a_coop_fauna_gone fgq;
    CHECK(s2a_coop_fauna_gone_decode(buf, 24, &fgq) == 1 && fgq.id == 2 && fgq.species == 1 && fgq.why == 1,
          "FAUNA_GONE 回读");
    fg.species = 54; CHECK(s2a_coop_fauna_gone_ok(&fg) == 0, "FAUNA_GONE 物种越界拒绝"); fg.species = 53;
    CHECK(s2a_coop_fauna_gone_ok(&fg) == 1, "FAUNA_GONE 末位物种合法"); fg.species = 1;
    fg.flags = 2; CHECK(s2a_coop_fauna_gone_ok(&fg) == 0, "FAUNA_GONE flags 未定义位拒绝"); fg.flags = 0;
    fg.why = S2A_COOP_FAUNA_KILLED; CHECK(s2a_coop_fauna_gone_ok(&fg) == 1, "FAUNA_GONE KILLED 合法");
    fg.why = 3; CHECK(s2a_coop_fauna_gone_ok(&fg) == 0, "FAUNA_GONE why 非法拒绝"); fg.why = 1;
    fg.pad = 1; CHECK(s2a_coop_fauna_gone_ok(&fg) == 0, "FAUNA_GONE pad 非 0 拒绝"); fg.pad = 0;
    fg.area = 0; CHECK(s2a_coop_fauna_gone_ok(&fg) == 0, "FAUNA_GONE area 0 拒绝"); fg.area = 1;
    fg.pos[2] = INFINITY; CHECK(s2a_coop_fauna_gone_ok(&fg) == 0, "FAUNA_GONE 非有限位置拒绝");

    // LIGHTNING 30
    s2a_coop_lightning li;
    memset(&li, 0, sizeof li);
    li.at_ns = 123456789ull; li.area = 4; li.pos[0] = 1; li.pos[1] = 2; li.pos[2] = 3;
    CHECK(s2a_coop_lightning_ok(&li) == 1, "LIGHTNING 合法");
    CHECK(s2a_coop_lightning_encode(&li, buf) == 1 && buf[8] == 4 && buf[15] == 0x3f, "LIGHTNING 偏移");
    s2a_coop_lightning liq;
    CHECK(s2a_coop_lightning_decode(buf, 24, &liq) == 1 && liq.at_ns == li.at_ns && liq.area == 4 && liq.pos[1] == 2,
          "LIGHTNING 回读");
    li.at_ns = 0; CHECK(s2a_coop_lightning_ok(&li) == 0, "LIGHTNING at_ns 0 拒绝"); li.at_ns = 1;
    li.area = 0; CHECK(s2a_coop_lightning_ok(&li) == 0, "LIGHTNING area 0 拒绝"); li.area = 4;
    li.pos[0] = 100001; CHECK(s2a_coop_lightning_ok(&li) == 0, "LIGHTNING 位置越界拒绝");

    // BEAM 33
    s2a_coop_beam bm;
    memset(&bm, 0, sizeof bm);
    bm.hash = 7; bm.area = 8; bm.what = S2A_COOP_BEAM_SHOT; bm.kind = 0; bm.target = 1;
    bm.pos[0] = 1; bm.aim[0] = 2; bm.speed = 50.0f;
    CHECK(s2a_coop_beam_ok(&bm) == 1, "BEAM SHOT 合法");
    CHECK(s2a_coop_beam_encode(&bm, buf) == 1 && buf[8] == 1 && buf[9] == 0 && buf[10] == 1 && buf[39] == 0x42,
          "BEAM 偏移");
    s2a_coop_beam bmq;
    CHECK(s2a_coop_beam_decode(buf, 40, &bmq) == 1 && bmq.what == 1 && bmq.target == 1 && bmq.speed == 50.0f &&
          bmq.aim[0] == 2, "BEAM 回读");
    bm.speed = 0.5f; CHECK(s2a_coop_beam_ok(&bm) == 0, "BEAM SHOT 速度下界拒绝");
    bm.speed = 1001; CHECK(s2a_coop_beam_ok(&bm) == 0, "BEAM SHOT 速度上界拒绝");
    bm.what = S2A_COOP_BEAM_AIM; bm.target = -1; bm.speed = 0; bm.aim[0] = 50000;
    CHECK(s2a_coop_beam_ok(&bm) == 1, "BEAM AIM 无目标合法");
    bm.speed = 1; CHECK(s2a_coop_beam_ok(&bm) == 0, "BEAM 非 SHOT speed 必须 0");
    bm.speed = 0; bm.kind = 3; CHECK(s2a_coop_beam_ok(&bm) == 0, "BEAM kind 越界拒绝"); bm.kind = 1;
    bm.target = 8; CHECK(s2a_coop_beam_ok(&bm) == 0, "BEAM target 越界拒绝");
    bm.target = 0; bm.aim[0] = 21; CHECK(s2a_coop_beam_ok(&bm) == 0, "BEAM 指定玩家 aim 偏移越界拒绝");
    bm.aim[0] = 2; bm.pad = 1; CHECK(s2a_coop_beam_ok(&bm) == 0, "BEAM pad 非 0 拒绝"); bm.pad = 0;
    bm.area = 0; CHECK(s2a_coop_beam_ok(&bm) == 0, "BEAM area 0 拒绝");

    // REVIVE 39
    s2a_coop_revive rv;
    memset(&rv, 0, sizeof rv);
    rv.what = S2A_COOP_REVIVE_EV_DOWNED; rv.seconds = 10; rv.pos[0] = 1; rv.pos[1] = 2; rv.pos[2] = 3;
    CHECK(s2a_coop_revive_ok(&rv) == 1, "REVIVE DOWNED 合法");
    CHECK(s2a_coop_revive_encode(&rv, buf) == 1 && buf[0] == 1 && buf[2] == 10 && buf[15] == 0x40, "REVIVE 偏移");
    s2a_coop_revive rvq;
    CHECK(s2a_coop_revive_decode(buf, 16, &rvq) == 1 && rvq.what == 1 && rvq.seconds == 10 && rvq.pos[0] == 1,
          "REVIVE 回读");
    rv.what = S2A_COOP_REVIVE_EV_REVIVE; rv.target = 7; rv.seconds = 0;
    CHECK(s2a_coop_revive_ok(&rv) == 1, "REVIVE REVIVE 目标合法");
    rv.target = 8; CHECK(s2a_coop_revive_ok(&rv) == 0, "REVIVE target 越界拒绝"); rv.target = 1;
    rv.what = S2A_COOP_REVIVE_EV_UP; rv.target = 0; rv.seconds = 1;
    CHECK(s2a_coop_revive_ok(&rv) == 0, "REVIVE UP seconds 必须 0"); rv.seconds = 0; rv.target = 1;
    CHECK(s2a_coop_revive_ok(&rv) == 0, "REVIVE UP target 必须 0"); rv.target = 0;
    rv.what = S2A_COOP_REVIVE_EV_DOWNED; rv.seconds = 61;
    CHECK(s2a_coop_revive_ok(&rv) == 0, "REVIVE DOWNED seconds 越界拒绝"); rv.seconds = 0;
    CHECK(s2a_coop_revive_ok(&rv) == 0, "REVIVE DOWNED seconds 0 拒绝"); rv.seconds = 1;
    rv.pad = 1; CHECK(s2a_coop_revive_ok(&rv) == 0, "REVIVE pad 非 0 拒绝"); rv.pad = 0;
    rv.pos[0] = 10001; CHECK(s2a_coop_revive_ok(&rv) == 0, "REVIVE 位置越界拒绝");

    // REST 41
    s2a_coop_rest rs;
    rs.what = S2A_COOP_REST_EV_PROPOSE; rs.proposer = 7; rs.target_hour = 12; rs.vote_id = 1;
    CHECK(s2a_coop_rest_ok(&rs) == 1, "REST 合法");
    CHECK(s2a_coop_rest_encode(&rs, buf) == 1 && buf[0] == 1 && buf[1] == 7 && buf[2] == 12 && buf[3] == 1, "REST 偏移");
    s2a_coop_rest rsq;
    CHECK(s2a_coop_rest_decode(buf, 4, &rsq) == 1 && rsq.target_hour == 12 && rsq.vote_id == 1, "REST 回读");
    rs.proposer = 8; CHECK(s2a_coop_rest_ok(&rs) == 0, "REST proposer 越界拒绝"); rs.proposer = 0;
    rs.target_hour = 6; CHECK(s2a_coop_rest_ok(&rs) == 0, "REST target_hour 非法拒绝"); rs.target_hour = 21;
    CHECK(s2a_coop_rest_ok(&rs) == 1, "REST 夜间合法");
    rs.vote_id = 0; CHECK(s2a_coop_rest_ok(&rs) == 0, "REST vote_id 0 拒绝"); rs.vote_id = 1;
    rs.what = 5; CHECK(s2a_coop_rest_ok(&rs) == 0, "REST what 越界拒绝");

    // BULLET 44
    s2a_coop_bullet bt;
    memset(&bt, 0, sizeof bt);
    bt.area = 1; bt.pos[0] = 1; bt.pos[1] = 2; bt.pos[2] = 3; bt.speed = 0.5f; bt.seq = 9;
    CHECK(s2a_coop_bullet_ok(&bt) == 1, "BULLET 合法");
    CHECK(s2a_coop_bullet_encode(&bt, buf) == 1 && buf[0] == 1 && buf[16] == 0 && buf[19] == 0x3f && buf[20] == 9,
          "BULLET 偏移");
    s2a_coop_bullet btq;
    CHECK(s2a_coop_bullet_decode(buf, 24, &btq) == 1 && btq.speed == 0.5f && btq.seq == 9 && btq.pos[2] == 3,
          "BULLET 回读");
    bt.speed = 0.01f; CHECK(s2a_coop_bullet_ok(&bt) == 0, "BULLET speed 下界拒绝");
    bt.speed = 1.01f; CHECK(s2a_coop_bullet_ok(&bt) == 0, "BULLET speed 上界拒绝");
    bt.speed = 1.0f; CHECK(s2a_coop_bullet_ok(&bt) == 1, "BULLET speed 1 合法");
    bt.pos[0] = 10001; CHECK(s2a_coop_bullet_ok(&bt) == 0, "BULLET 位置越界拒绝"); bt.pos[0] = 1;
    bt.pad[1] = 1; CHECK(s2a_coop_bullet_ok(&bt) == 0, "BULLET pad 非 0 拒绝"); bt.pad[1] = 0;
    bt.area = 0; CHECK(s2a_coop_bullet_ok(&bt) == 0, "BULLET area 0 拒绝");

    // HOSTSAVE 48
    s2a_coop_hostsave hs;
    memset(&hs, 0, sizeof hs);
    hs.kind = S2A_COOP_HOSTSAVE_MANUAL; hs.id = 5;
    CHECK(s2a_coop_hostsave_ok(&hs) == 1, "HOSTSAVE MANUAL 合法");
    CHECK(s2a_coop_hostsave_encode(&hs, buf) == 1 && buf[0] == 1 && buf[4] == 5, "HOSTSAVE 偏移");
    s2a_coop_hostsave hq;
    CHECK(s2a_coop_hostsave_decode(buf, 8, &hq) == 1 && hq.kind == 1 && hq.id == 5, "HOSTSAVE 回读");
    hs.id = 0; CHECK(s2a_coop_hostsave_ok(&hs) == 0, "HOSTSAVE 存档 id 必须非 0");
    hs.kind = S2A_COOP_HOSTSAVE_LOAD;
    CHECK(s2a_coop_hostsave_ok(&hs) == 1, "HOSTSAVE LOAD id 0 合法");
    hs.kind = S2A_COOP_HOSTSAVE_AUTO; CHECK(s2a_coop_hostsave_ok(&hs) == 0, "HOSTSAVE AUTO id 0 拒绝");
    hs.kind = 4; CHECK(s2a_coop_hostsave_ok(&hs) == 0, "HOSTSAVE kind 越界拒绝");
    hs.kind = S2A_COOP_HOSTSAVE_LOAD; hs.pad[2] = 1;
    CHECK(s2a_coop_hostsave_ok(&hs) == 0, "HOSTSAVE pad 非 0 拒绝");

    // DROPBOLT 49
    s2a_coop_dropbolt db;
    memset(&db, 0, sizeof db);
    db.id = S2A_COOP_DROPBOLT_ID | 1; db.area = 1; db.what = S2A_COOP_DROPBOLT_WARN; db.warn = 10.0f;
    CHECK(s2a_coop_dropbolt_ok(&db) == 1, "DROPBOLT WARN 合法");
    CHECK(s2a_coop_dropbolt_encode(&db, buf) == 1 && (buf[3] & 0x80) && buf[8] == 1 && buf[15] == 0x41,
          "DROPBOLT 偏移");
    s2a_coop_dropbolt dq;
    CHECK(s2a_coop_dropbolt_decode(buf, 16, &dq) == 1 && dq.what == 1 && dq.warn == 10.0f && dq.area == 1,
          "DROPBOLT 回读");
    db.what = S2A_COOP_DROPBOLT_STRIKE; db.warn = 0.0f;
    CHECK(s2a_coop_dropbolt_ok(&db) == 1, "DROPBOLT STRIKE 合法");
    db.warn = 1.0f; CHECK(s2a_coop_dropbolt_ok(&db) == 0, "DROPBOLT STRIKE warn 必须 0");
    db.what = S2A_COOP_DROPBOLT_WARN; db.warn = 65.0f;
    CHECK(s2a_coop_dropbolt_ok(&db) == 0, "DROPBOLT WARN warn 越界拒绝"); db.warn = -1;
    CHECK(s2a_coop_dropbolt_ok(&db) == 0, "DROPBOLT WARN warn 负值拒绝"); db.warn = 0;
    db.what = 3; CHECK(s2a_coop_dropbolt_ok(&db) == 0, "DROPBOLT what 非法拒绝"); db.what = 1;
    db.id = 1; CHECK(s2a_coop_dropbolt_ok(&db) == 0, "DROPBOLT id 缺 bit31 拒绝"); db.id = S2A_COOP_DROPBOLT_ID | 1;
    db.pad[0] = 1; CHECK(s2a_coop_dropbolt_ok(&db) == 0, "DROPBOLT pad 非 0 拒绝"); db.pad[0] = 0;
    db.area = 0; CHECK(s2a_coop_dropbolt_ok(&db) == 0, "DROPBOLT area 0 拒绝");

    // 分发校验
    {
        uint8_t b[128];
        s2a_coop_hostsave h0 = {0};
        h0.kind = S2A_COOP_HOSTSAVE_AUTO; h0.id = 9;
        CHECK(s2a_coop_hostsave_encode(&h0, b) == 1 && s2a_coop_misc_events_check(S2A_COOP_EV_HOSTSAVE, b, 8) == 1,
              "分发 HOSTSAVE 通过");
        CHECK(s2a_coop_misc_events_check(S2A_COOP_EV_HOSTSAVE, b, 7) == 0, "分发 HOSTSAVE 截短拒绝");
        CHECK(s2a_coop_misc_events_check(200, b, 8) == 0, "分发未知类型拒绝");
        s2a_coop_rest r0 = {S2A_COOP_REST_EV_ACCEPT, 1, 5, 9};
        CHECK(s2a_coop_rest_encode(&r0, b) == 1 && s2a_coop_misc_events_check(S2A_COOP_EV_REST, b, 4) == 1,
              "分发 REST 通过");
        s2a_coop_revive v0 = {0};
        v0.what = S2A_COOP_REVIVE_EV_UP;
        CHECK(s2a_coop_revive_encode(&v0, b) == 1 && s2a_coop_misc_events_check(S2A_COOP_EV_REVIVE, b, 16) == 1,
              "分发 REVIVE 通过");
    }

    if (fails) { printf("✗ t_s2a_coop_misc_events：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_misc_events\n");
    return 0;
}
