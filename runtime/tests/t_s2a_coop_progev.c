// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W6 进度 / 机关可靠事件（3/4/5/6/7/12/13/15/23/29/34/37/38/43/50/51/56）编解码与校验单测。
#include "../src/s2a_coop_progev.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    CHECK(S2A_COOP_EV_GATE_RIDE == 3 && S2A_COOP_EV_GATE_LEAVE == 4 && S2A_COOP_EV_SWITCH == 5 &&
          S2A_COOP_EV_SWITCH_HIT == 6 && S2A_COOP_EV_STORY == 7 && S2A_COOP_EV_BEAST_ROT == 12 &&
          S2A_COOP_EV_STORY_ACK == 13 && S2A_COOP_EV_GYRO == 15 && S2A_COOP_EV_CHEST_SHUT == 23 &&
          S2A_COOP_EV_WATERPUZ == 29 && S2A_COOP_EV_MAPMARK == 34 && S2A_COOP_EV_SHRINE_RIDE == 37 &&
          S2A_COOP_EV_SHRINE_DOOR == 38 && S2A_COOP_EV_KOROK == 43 && S2A_COOP_EV_PING == 50 &&
          S2A_COOP_EV_STORYREQ == 51 && S2A_COOP_EV_BEAST_WP == 56, "事件号与 07 注册表一致");
    CHECK(sizeof(s2a_coop_gate_ride) == 44 && sizeof(s2a_coop_gate_leave) == 68 && sizeof(s2a_coop_switch) == 12 &&
          sizeof(s2a_coop_story) == 112 && sizeof(s2a_coop_story_ack) == 100 && sizeof(s2a_coop_story_req) == 96 &&
          sizeof(s2a_coop_beast_rot) == 12 && sizeof(s2a_coop_gyro) == 48 && sizeof(s2a_coop_chest_shut) == 24 &&
          sizeof(s2a_coop_waterpuz) == 52 && sizeof(s2a_coop_shrine_ride) == 16 && sizeof(s2a_coop_shrine_door) == 16 &&
          sizeof(s2a_coop_korok) == 24 && sizeof(s2a_coop_mapmark) == 16 && sizeof(s2a_coop_ping) == 24 &&
          sizeof(s2a_coop_beast_wp) == 16, "结构尺寸与参考一致");
    uint8_t buf[128];

    // GATE_RIDE
    s2a_coop_gate_ride gr;
    memset(&gr, 0, sizeof gr);
    gr.pos[0] = 10.0f; gr.pos[2] = -5.5f;
    snprintf(gr.event, sizeof gr.event, "Demo004_0");
    CHECK(s2a_coop_gate_ride_ok(&gr) == 1, "GATE_RIDE 合法");
    CHECK(s2a_coop_gate_ride_encode(&gr, buf) == 1 && buf[3] == 0x41 && buf[12] == 'D' && buf[20] == '0' && buf[21] == 0, "GATE_RIDE 偏移");
    s2a_coop_gate_ride grq;
    CHECK(s2a_coop_gate_ride_decode(buf, 44, &grq) == 1 && grq.pos[0] == 10.0f && !strcmp(grq.event, "Demo004_0"),
          "GATE_RIDE 回读");
    gr.event[0] = 0; CHECK(s2a_coop_gate_ride_ok(&gr) == 0, "GATE_RIDE 空事件名拒绝");
    snprintf(gr.event, sizeof gr.event, "Demo 004");
    CHECK(s2a_coop_gate_ride_ok(&gr) == 0, "GATE_RIDE 事件名含空格拒绝");
    gr.event[0] = 'D'; gr.pos[1] = NAN; CHECK(s2a_coop_gate_ride_ok(&gr) == 0, "GATE_RIDE 非有限位置拒绝");

    // GATE_LEAVE
    s2a_coop_gate_leave gl;
    memset(&gl, 0, sizeof gl);
    gl.area = 0x11223344u; snprintf(gl.name, sizeof gl.name, "CDungeon");
    CHECK(s2a_coop_gate_leave_ok(&gl) == 1, "GATE_LEAVE 合法");
    CHECK(s2a_coop_gate_leave_encode(&gl, buf) == 1 && buf[0] == 0x44 && buf[4] == 'C', "GATE_LEAVE 偏移");
    s2a_coop_gate_leave glq;
    CHECK(s2a_coop_gate_leave_decode(buf, 68, &glq) == 1 && glq.area == gl.area && !strcmp(glq.name, "CDungeon"),
          "GATE_LEAVE 回读");
    gl.area = 0; CHECK(s2a_coop_gate_leave_ok(&gl) == 0, "GATE_LEAVE area 0 拒绝"); gl.area = 1;
    memset(gl.name, 'A', sizeof gl.name); CHECK(s2a_coop_gate_leave_ok(&gl) == 0, "GATE_LEAVE 未 NUL 结尾拒绝");

    // SWITCH / SWITCH_HIT
    s2a_coop_switch sw;
    memset(&sw, 0, sizeof sw);
    sw.hash = 0xabcdef01u; sw.area = 7; sw.on = 1;
    CHECK(s2a_coop_switch_ok(&sw) == 1, "SWITCH 合法");
    CHECK(s2a_coop_switch_encode(&sw, buf) == 1 && buf[0] == 0x01 && buf[4] == 7 && buf[8] == 1, "SWITCH 偏移");
    s2a_coop_switch swq;
    CHECK(s2a_coop_switch_decode(buf, 12, &swq) == 1 && swq.hash == sw.hash && swq.on == 1, "SWITCH 回读");
    sw.on = 2; CHECK(s2a_coop_switch_ok(&sw) == 0, "SWITCH on 非 0/1 拒绝"); sw.on = 0;
    sw.pad[2] = 1; CHECK(s2a_coop_switch_ok(&sw) == 0, "SWITCH pad 非 0 拒绝"); sw.pad[2] = 0;
    sw.hash = 0; CHECK(s2a_coop_switch_ok(&sw) == 0, "SWITCH hash 0 拒绝");
    CHECK(s2a_coop_switch_decode(buf, 11, &swq) == 0, "SWITCH 长度不符拒绝");

    // STORY / STORY_ACK / STORYREQ
    s2a_coop_story st;
    memset(&st, 0, sizeof st);
    snprintf(st.flow, sizeof st.flow, "Demo040_0");
    snprintf(st.entry, sizeof st.entry, "EnemyKillAll");
    st.pos[0] = 1.0f; st.pos[1] = 2.0f; st.pos[2] = 3.0f; st.area = 99;
    CHECK(s2a_coop_story_ok(&st) == 1, "STORY 合法");
    CHECK(s2a_coop_story_encode(&st, buf) == 1 && buf[0] == 'D' && buf[48] == 'E' && buf[108] == 99, "STORY 偏移");
    s2a_coop_story stq;
    CHECK(s2a_coop_story_decode(buf, 112, &stq) == 1 && !strcmp(stq.flow, "Demo040_0") &&
          !strcmp(stq.entry, "EnemyKillAll") && stq.area == 99, "STORY 回读");
    st.area = 0; CHECK(s2a_coop_story_ok(&st) == 0, "STORY area 0 拒绝"); st.area = 99;
    st.entry[0] = 0; CHECK(s2a_coop_story_ok(&st) == 0, "STORY 空 entry 拒绝");

    s2a_coop_story_ack sa;
    memset(&sa, 0, sizeof sa);
    snprintf(sa.flow, sizeof sa.flow, "Demo040_0"); snprintf(sa.entry, sizeof sa.entry, "EnemyKillAll");
    sa.started = 1;
    CHECK(s2a_coop_story_ack_ok(&sa) == 1, "STORY_ACK 合法");
    CHECK(s2a_coop_story_ack_encode(&sa, buf) == 1 && buf[96] == 1, "STORY_ACK 偏移");
    s2a_coop_story_ack saq;
    CHECK(s2a_coop_story_ack_decode(buf, 100, &saq) == 1 && saq.started == 1 &&
          !strcmp(saq.flow, "Demo040_0"), "STORY_ACK 回读");
    sa.started = 2; CHECK(s2a_coop_story_ack_ok(&sa) == 0, "STORY_ACK started 非 0/1 拒绝");

    s2a_coop_story_req sr;
    memset(&sr, 0, sizeof sr);
    snprintf(sr.flow, sizeof sr.flow, "Demo145_0");
    sr.m[0] = 1; sr.m[5] = 1; sr.m[10] = 1; sr.m[3] = 5; sr.m[7] = 6; sr.m[11] = 7;
    CHECK(s2a_coop_story_req_ok(&sr) == 1, "STORYREQ 合法");
    CHECK(s2a_coop_story_req_encode(&sr, buf) == 1 && buf[51] == 0x3f && buf[63] == 0x40, "STORYREQ 偏移");
    s2a_coop_story_req srq;
    CHECK(s2a_coop_story_req_decode(buf, 96, &srq) == 1 && srq.m[3] == 5 && srq.m[11] == 7 &&
          !strcmp(srq.flow, "Demo145_0"), "STORYREQ 回读");
    sr.m[0] = 2; CHECK(s2a_coop_story_req_ok(&sr) == 0, "STORYREQ 旋转行长度不符拒绝"); sr.m[0] = 1;
    sr.m[11] = 100001.0f; CHECK(s2a_coop_story_req_ok(&sr) == 0, "STORYREQ 平移越界拒绝");

    // BEAST_ROT
    s2a_coop_beast_rot br;
    memset(&br, 0, sizeof br);
    br.hash = 3; br.area = 4; br.angle = -0.35f;
    CHECK(s2a_coop_beast_rot_ok(&br) == 1, "BEAST_ROT 合法");
    CHECK(s2a_coop_beast_rot_encode(&br, buf) == 1 && buf[8] != 0, "BEAST_ROT 偏移");
    s2a_coop_beast_rot brq;
    CHECK(s2a_coop_beast_rot_decode(buf, 12, &brq) == 1 && brq.angle == -0.35f, "BEAST_ROT 回读");
    br.angle = 6.4f; CHECK(s2a_coop_beast_rot_ok(&br) == 0, "BEAST_ROT 角度越界拒绝");
    br.angle = 0.0f; CHECK(s2a_coop_beast_rot_ok(&br) == 1, "BEAST_ROT 0 角度合法（参考只查有限与范围）");
    br.angle = INFINITY; CHECK(s2a_coop_beast_rot_ok(&br) == 0, "BEAST_ROT 非有限角度拒绝");

    // GYRO
    s2a_coop_gyro gy;
    memset(&gy, 0, sizeof gy);
    gy.hash = 5; gy.area = 6; gy.gen = 1; gy.flags = S2A_COOP_GYRO_DRIVING;
    gy.rot[0] = 1; gy.rot[4] = 1; gy.rot[8] = 1;
    CHECK(s2a_coop_gyro_ok(&gy) == 1, "GYRO 合法");
    CHECK(s2a_coop_gyro_encode(&gy, buf) == 1 && buf[10] == 1 && buf[15] == 0x3f, "GYRO 偏移");
    s2a_coop_gyro gyq;
    CHECK(s2a_coop_gyro_decode(buf, 48, &gyq) == 1 && gyq.rot[4] == 1 && gyq.gen == 1, "GYRO 回读");
    gy.rot[0] = 2; CHECK(s2a_coop_gyro_ok(&gy) == 0, "GYRO 旋转行长度不符拒绝"); gy.rot[0] = 1;
    gy.pad = 1; CHECK(s2a_coop_gyro_ok(&gy) == 0, "GYRO pad 非 0 拒绝"); gy.pad = 0;
    gy.flags = 2; CHECK(s2a_coop_gyro_ok(&gy) == 0, "GYRO flags 未定义位拒绝"); gy.flags = 0;

    // CHEST_SHUT
    s2a_coop_chest_shut cs;
    memset(&cs, 0, sizeof cs);
    cs.hash = 11; cs.area = 12; cs.pos[0] = 1; cs.pos[1] = 2; cs.pos[2] = 3;
    CHECK(s2a_coop_chest_shut_ok(&cs) == 1, "CHEST_SHUT 合法");
    CHECK(s2a_coop_chest_shut_encode(&cs, buf) == 1 && buf[0] == 11 && buf[11] == 0x3f, "CHEST_SHUT 偏移");
    s2a_coop_chest_shut csq;
    CHECK(s2a_coop_chest_shut_decode(buf, 24, &csq) == 1 && csq.hash == 11 && csq.pos[2] == 3, "CHEST_SHUT 回读");
    cs.flags = 1; CHECK(s2a_coop_chest_shut_ok(&cs) == 0, "CHEST_SHUT flags 非 0 拒绝"); cs.flags = 0;
    cs.pos[1] = INFINITY; CHECK(s2a_coop_chest_shut_ok(&cs) == 0, "CHEST_SHUT 非有限位置拒绝");

    // WATERPUZ
    s2a_coop_waterpuz wp;
    memset(&wp, 0, sizeof wp);
    wp.hash = 21; wp.area = 22; wp.gen = 1; wp.kind = S2A_COOP_WP_WHEEL; wp.flags = S2A_COOP_WP_FLAGS;
    wp.pos[0] = 1; wp.rot[3] = 1; wp.val[2] = 1.5f;
    CHECK(s2a_coop_waterpuz_ok(&wp) == 1, "WATERPUZ WHEEL 合法");
    CHECK(s2a_coop_waterpuz_encode(&wp, buf) == 1 && buf[10] == 1 && buf[11] == 3, "WATERPUZ 偏移");
    s2a_coop_waterpuz wpq;
    CHECK(s2a_coop_waterpuz_decode(buf, 52, &wpq) == 1 && wpq.rot[3] == 1 && wpq.val[2] == 1.5f, "WATERPUZ 回读");
    wp.val[2] = 60; CHECK(s2a_coop_waterpuz_ok(&wp) == 0, "WATERPUZ 角速度越界拒绝"); wp.val[2] = 0;
    wp.kind = S2A_COOP_WP_WATER; wp.pos[0] = 0; wp.pos[1] = 3; wp.pos[2] = 0; wp.val[0] = 2; wp.val[1] = 0.5f;
    CHECK(s2a_coop_waterpuz_ok(&wp) == 1, "WATERPUZ WATER 合法");
    wp.rot[0] = 0.5f; CHECK(s2a_coop_waterpuz_ok(&wp) == 0, "WATERPUZ 非轮转动的 rot 必须 (0,0,0,1)");
    wp.rot[0] = 0; wp.val[2] = 1; CHECK(s2a_coop_waterpuz_ok(&wp) == 0, "WATERPUZ WATER val[2] 必须 0");
    wp.val[2] = 0; wp.kind = S2A_COOP_WP_TIMER; memset(wp.pos, 0, sizeof wp.pos); wp.val[0] = 0.5f; wp.val[1] = 2;
    CHECK(s2a_coop_waterpuz_ok(&wp) == 1, "WATERPUZ TIMER 合法");
    wp.val[1] = 0; CHECK(s2a_coop_waterpuz_ok(&wp) == 0, "WATERPUZ TIMER wait 必须 > 0");
    wp.kind = 6; CHECK(s2a_coop_waterpuz_ok(&wp) == 0, "WATERPUZ kind 越界拒绝");

    // SHRINE_RIDE / SHRINE_DOOR
    s2a_coop_shrine_ride sr2;
    memset(&sr2, 0, sizeof sr2);
    sr2.hash = 31; sr2.pos[0] = 10; sr2.pos[1] = 20; sr2.pos[2] = 30;
    CHECK(s2a_coop_shrine_ride_ok(&sr2) == 1, "SHRINE_RIDE 合法");
    CHECK(s2a_coop_shrine_ride_encode(&sr2, buf) == 1 && buf[0] == 31, "SHRINE_RIDE 偏移");
    CHECK(s2a_coop_shrine_ride_decode(buf, 16, &sr2) == 1 && sr2.pos[1] == 20, "SHRINE_RIDE 回读");
    sr2.pos[0] = 10001.0f; CHECK(s2a_coop_shrine_ride_ok(&sr2) == 0, "SHRINE_RIDE 位置越界拒绝");

    s2a_coop_shrine_door sd;
    memset(&sd, 0, sizeof sd);
    sd.dungeon = 136; sd.pos[2] = 5;
    CHECK(s2a_coop_shrine_door_ok(&sd) == 1, "SHRINE_DOOR 上限 136 合法");
    sd.dungeon = S2A_COOP_SHRINE_DOOR_SCENE;
    CHECK(s2a_coop_shrine_door_ok(&sd) == 1, "SHRINE_DOOR 场景号 0xffff 合法");
    CHECK(s2a_coop_shrine_door_encode(&sd, buf) == 1 && buf[0] == 0xff && buf[1] == 0xff, "SHRINE_DOOR 偏移");
    s2a_coop_shrine_door sdq;
    CHECK(s2a_coop_shrine_door_decode(buf, 16, &sdq) == 1 && sdq.dungeon == 0xffff && sdq.pos[2] == 5,
          "SHRINE_DOOR 回读");
    sd.dungeon = 137; CHECK(s2a_coop_shrine_door_ok(&sd) == 0, "SHRINE_DOOR 越界拒绝");

    // KOROK
    s2a_coop_korok kr;
    memset(&kr, 0, sizeof kr);
    kr.hashid = 41; kr.area = 42; kr.pos[0] = 1; kr.kind = S2A_COOP_KOROK_APPEAR;
    CHECK(s2a_coop_korok_ok(&kr) == 1, "KOROK 合法");
    CHECK(s2a_coop_korok_encode(&kr, buf) == 1 && buf[20] == 1, "KOROK 偏移");
    s2a_coop_korok krq;
    CHECK(s2a_coop_korok_decode(buf, 24, &krq) == 1 && krq.hashid == 41 && krq.kind == 1, "KOROK 回读");
    kr.kind = 2; CHECK(s2a_coop_korok_ok(&kr) == 0, "KOROK kind 非法拒绝"); kr.kind = 1;
    kr.pad[1] = 1; CHECK(s2a_coop_korok_ok(&kr) == 0, "KOROK pad 非 0 拒绝"); kr.pad[1] = 0;
    kr.pos[1] = 10001.0f; CHECK(s2a_coop_korok_ok(&kr) == 0, "KOROK 位置越界拒绝");

    // MAPMARK
    s2a_coop_mapmark mm;
    memset(&mm, 0, sizeof mm);
    mm.what = S2A_COOP_MAPMARK_ADD; mm.no = 27; mm.pos[2] = -5;
    CHECK(s2a_coop_mapmark_ok(&mm) == 1, "MAPMARK 图章合法");
    CHECK(s2a_coop_mapmark_encode(&mm, buf) == 1 && buf[0] == 1 && buf[1] == 27, "MAPMARK 偏移");
    s2a_coop_mapmark mmq;
    CHECK(s2a_coop_mapmark_decode(buf, 16, &mmq) == 1 && mmq.no == 27 && mmq.pos[2] == -5, "MAPMARK 回读");
    mm.no = 41; CHECK(s2a_coop_mapmark_ok(&mm) == 1, "MAPMARK 彩色图钉 41 合法");
    mm.no = 36; CHECK(s2a_coop_mapmark_ok(&mm) == 0, "MAPMARK 36 未定义拒绝");
    mm.no = 27; mm.what = 3; CHECK(s2a_coop_mapmark_ok(&mm) == 0, "MAPMARK what 非法拒绝");
    mm.what = S2A_COOP_MAPMARK_DEL; mm.pad[0] = 1; CHECK(s2a_coop_mapmark_ok(&mm) == 0, "MAPMARK pad 非 0 拒绝");

    // PING
    s2a_coop_ping pg;
    memset(&pg, 0, sizeof pg);
    pg.what = S2A_COOP_PING_ADD; pg.owner = 7; pg.id = 1; pg.area = 5; pg.pos[0] = 1; pg.secs = 30;
    CHECK(s2a_coop_ping_ok(&pg) == 1, "PING ADD 合法");
    CHECK(s2a_coop_ping_encode(&pg, buf) == 1 && buf[0] == 1 && buf[1] == 7 && buf[4] == 5 && buf[20] == 30,
          "PING 偏移");
    s2a_coop_ping pgq;
    CHECK(s2a_coop_ping_decode(buf, 24, &pgq) == 1 && pgq.owner == 7 && pgq.secs == 30 && pgq.pos[0] == 1, "PING 回读");
    pg.owner = 8; CHECK(s2a_coop_ping_ok(&pg) == 0, "PING owner 越界拒绝"); pg.owner = 1;
    pg.secs = 0; CHECK(s2a_coop_ping_ok(&pg) == 0, "PING ADD secs 0 拒绝"); pg.secs = 601;
    CHECK(s2a_coop_ping_ok(&pg) == 0, "PING ADD secs 越界拒绝");
    memset(&pg.pos, 0, sizeof pg.pos); pg.secs = 0; pg.what = S2A_COOP_PING_DEL;
    CHECK(s2a_coop_ping_ok(&pg) == 1, "PING DEL 零点合法");
    pg.pos[1] = 1; CHECK(s2a_coop_ping_ok(&pg) == 0, "PING DEL 位置非 0 拒绝");
    pg.pos[1] = 0; pg.id = 0; CHECK(s2a_coop_ping_ok(&pg) == 0, "PING id 0 拒绝");

    // BEAST_WP
    s2a_coop_beast_wp bw;
    memset(&bw, 0, sizeof bw);
    bw.hash = 51; bw.active = 0x1ffffu; bw.alive = 0x15555u; bw.eye = 1;
    CHECK(s2a_coop_beast_wp_ok(&bw) == 1, "BEAST_WP 合法");
    CHECK(s2a_coop_beast_wp_encode(&bw, buf) == 1 && buf[0] == 51 && buf[12] == 1, "BEAST_WP 偏移");
    s2a_coop_beast_wp bwq;
    CHECK(s2a_coop_beast_wp_decode(buf, 16, &bwq) == 1 && bwq.active == 0x1ffffu && bwq.alive == 0x15555u &&
          bwq.eye == 1, "BEAST_WP 回读");
    bw.active = 0x20000u; CHECK(s2a_coop_beast_wp_ok(&bw) == 0, "BEAST_WP active 越界拒绝"); bw.active = 1;
    bw.alive = 0x40000u; CHECK(s2a_coop_beast_wp_ok(&bw) == 0, "BEAST_WP alive 越界拒绝"); bw.alive = 1;
    bw.eye = 2; CHECK(s2a_coop_beast_wp_ok(&bw) == 0, "BEAST_WP eye 非法拒绝"); bw.eye = 1;
    bw.pad[0] = 1; CHECK(s2a_coop_beast_wp_ok(&bw) == 0, "BEAST_WP pad 非 0 拒绝"); bw.pad[0] = 0;
    bw.hash = 0; CHECK(s2a_coop_beast_wp_ok(&bw) == 0, "BEAST_WP hash 0 拒绝");

    // 截短 / 加长一律拒绝
    {
        s2a_coop_story s0 = {0};
        snprintf(s0.flow, sizeof s0.flow, "Demo040_0");
        snprintf(s0.entry, sizeof s0.entry, "EnemyKillAll");
        s0.pos[0] = 1; s0.area = 1;
        uint8_t out[112];
        CHECK(s2a_coop_story_encode(&s0, out) == 1, "编 STORY 样本");
        CHECK(s2a_coop_story_decode(out, 111, &stq) == 0 && s2a_coop_story_decode(out, 113, &stq) == 0,
              "STORY 长度不符拒绝");
    }

    // 按事件号分发校验
    {
        uint8_t b[128];
        s2a_coop_story s0;
        memset(&s0, 0, sizeof s0);
        snprintf(s0.flow, sizeof s0.flow, "Demo004_0");
        snprintf(s0.entry, sizeof s0.entry, "Appear");
        s0.pos[0] = 1.0f;
        s0.area = 3;
        CHECK(s2a_coop_story_encode(&s0, b) == 1, "编 STORY 分发样本");
        CHECK(s2a_coop_progev_check(S2A_COOP_EV_STORY, b, 112) == 1, "分发 STORY 通过");
        CHECK(s2a_coop_progev_check(S2A_COOP_EV_STORY, b, 111) == 0, "分发 STORY 截短拒绝");
        CHECK(s2a_coop_progev_check(99, b, 112) == 0, "分发未知类型拒绝");
        s2a_coop_switch w0;
        memset(&w0, 0, sizeof w0);
        w0.hash = 1; w0.area = 2; w0.on = 1;
        CHECK(s2a_coop_switch_encode(&w0, b) == 1, "编 SWITCH 分发样本");
        CHECK(s2a_coop_progev_check(S2A_COOP_EV_SWITCH, b, 12) == 1 &&
              s2a_coop_progev_check(S2A_COOP_EV_SWITCH_HIT, b, 12) == 1, "分发 SWITCH / SWITCH_HIT 同布局");
        CHECK(s2a_coop_progev_check(S2A_COOP_EV_SWITCH, b, 11) == 0, "分发 SWITCH 截短拒绝");
        s2a_coop_ping p0;
        memset(&p0, 0, sizeof p0);
        p0.what = S2A_COOP_PING_ADD; p0.owner = 0; p0.id = 1; p0.area = 1; p0.secs = 5;
        p0.pos[0] = 1;
        CHECK(s2a_coop_ping_encode(&p0, b) == 1 && s2a_coop_progev_check(S2A_COOP_EV_PING, b, 24) == 1,
              "分发 PING 通过");
        s2a_coop_mapmark m0;
        memset(&m0, 0, sizeof m0);
        m0.what = S2A_COOP_MAPMARK_ADD; m0.no = 28; m0.pos[0] = 1;
        CHECK(s2a_coop_mapmark_encode(&m0, b) == 1 && s2a_coop_progev_check(S2A_COOP_EV_MAPMARK, b, 16) == 1,
              "分发 MAPMARK 通过");
        s2a_coop_beast_wp bw0;
        memset(&bw0, 0, sizeof bw0);
        bw0.hash = 1; bw0.eye = 1;
        CHECK(s2a_coop_beast_wp_encode(&bw0, b) == 1 && s2a_coop_progev_check(S2A_COOP_EV_BEAST_WP, b, 16) == 1,
              "分发 BEAST_WP 通过");
    }

    if (fails) { printf("✗ t_s2a_coop_progev：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_progev\n");
    return 0;
}
