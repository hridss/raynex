// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D2 独立决斗应用帧（RXD1）单测：头布局、12 种负载大小、READY 固定样本、回读、拒绝异常与保留字节。
#include "../src/s2a_coop_duel_proto.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    CHECK(s2a_coop_duel_payload_size(1) == 8 && s2a_coop_duel_payload_size(2) == 24 && s2a_coop_duel_payload_size(3) == 9 &&
          s2a_coop_duel_payload_size(4) == 36 && s2a_coop_duel_payload_size(5) == 66 && s2a_coop_duel_payload_size(6) == 16 &&
          s2a_coop_duel_payload_size(7) == 12 && s2a_coop_duel_payload_size(8) == 12 && s2a_coop_duel_payload_size(9) == 9 &&
          s2a_coop_duel_payload_size(10) == 8 && s2a_coop_duel_payload_size(11) == 6 && s2a_coop_duel_payload_size(12) == 28 &&
          s2a_coop_duel_payload_size(0) == 0 && s2a_coop_duel_payload_size(13) == 0, "12 种负载长度");

    // READY 固定样本：规则代 1、准备代 2、已准备，负载 01 00 00 00 02 00 00 00 01，总长 49
    s2a_duel_hdr h;
    memset(&h, 0, sizeof h);
    h.room_gen = 0x1122334455667788ull;
    h.match_id = 0x99aabbccddeeff00ull;
    h.round_no = 0;
    h.seat = 0;
    h.seq = 5;
    h.tick = 10;
    h.revision = 1;
    s2a_duel_msg m;
    memset(&m, 0, sizeof m);
    m.rules_gen = 1;
    m.ready_gen = 2;
    m.ready = 1;
    uint8_t buf[S2A_DUEL_MAX_FRAME];
    int n = s2a_coop_duel_pack(S2A_DUEL_MSG_READY, &h, &m, buf, sizeof buf);
    CHECK(n == 49, "READY 总长 49 B");
    CHECK(!memcmp(buf, "RXD1", 4) && buf[4] == 1 && buf[5] == 3 && buf[6] == 9 && buf[7] == 0, "头 magic/版本/类型/负载长度");
    uint64_t u64;
    memcpy(&u64, buf + 8, 8); CHECK(u64 == 0x1122334455667788ull, "房间代次偏移 8");
    memcpy(&u64, buf + 16, 8); CHECK(u64 == 0x99aabbccddeeff00ull, "比赛 ID 偏移 16");
    CHECK(buf[26] == 0 && buf[27] == 0, "席位 26 / 保留 27");
    uint32_t u32;
    memcpy(&u32, buf + 28, 4); CHECK(u32 == 5, "序号偏移 28");
    memcpy(&u32, buf + 32, 4); CHECK(u32 == 10, "tick 偏移 32");
    memcpy(&u32, buf + 36, 4); CHECK(u32 == 1, "修订偏移 36");
    CHECK(!memcmp(buf + 40, "\x01\x00\x00\x00\x02\x00\x00\x00\x01", 9), "READY 负载固定字节样本");
    s2a_duel_frame fr;
    CHECK(s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 1, "READY 解包成功");
    CHECK(m.rules_gen == 1 && m.ready_gen == 2 && m.ready == 1 && fr.h.type == 3 && fr.h.seq == 5, "READY 回读");

    // READY 变异：长度写成 10、复用旧准备代检测由上层比较（这里验证长度拒绝）
    uint8_t bad[128];
    memcpy(bad, buf, (size_t)n);
    bad[6] = 10;
    CHECK(s2a_coop_duel_unpack(bad, (size_t)n, &fr, &m) == 0, "负载长度 10 拒绝");
    memcpy(bad, buf, (size_t)n);
    bad[27] = 1;
    CHECK(s2a_coop_duel_unpack(bad, (size_t)n, &fr, &m) == 0, "头保留字节非 0 拒绝");
    memcpy(bad, buf, (size_t)n);
    bad[26] = 2;
    CHECK(s2a_coop_duel_unpack(bad, (size_t)n, &fr, &m) == 0, "席位越界拒绝");
    memcpy(bad, buf, (size_t)n);
    bad[4] = 2;
    CHECK(s2a_coop_duel_unpack(bad, (size_t)n, &fr, &m) == 0, "版本不符拒绝");
    memcpy(bad, buf, (size_t)n);
    bad[0] = 'S';
    CHECK(s2a_coop_duel_unpack(bad, (size_t)n, &fr, &m) == 0, "magic 不符拒绝");
    CHECK(s2a_coop_duel_unpack(buf, (size_t)n - 1, &fr, &m) == 0, "长度少 1 拒绝");

    // 其余 11 种类型打包/解包回读
    s2a_duel_hdr h2 = h;
    h2.seat = 1;
    h2.type = 5;
    memset(&m, 0, sizeof m);
    m.hello_min = 1; m.hello_max = 1; m.caps = 3; m.manifest = 77;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_HELLO, &h2, &m, buf, sizeof buf);
    CHECK(n == 48 && s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 1 && m.caps == 3 && m.manifest == 77, "HELLO 往返");
    CHECK(s2a_coop_duel_hello_common(1, 1, 3, 1, 1, 3) == 1, "HELLO 共同版本 1");
    CHECK(s2a_coop_duel_hello_common(1, 2, 3, 1, 2, 3) == 2, "HELLO 取共同最高版本");
    CHECK(s2a_coop_duel_hello_common(1, 1, 1, 1, 1, 3) == 0, "HELLO 能力不全无交集");
    CHECK(s2a_coop_duel_hello_common(2, 3, 3, 1, 1, 3) == 0, "HELLO 版本无交集");
    CHECK(s2a_coop_duel_ack_allowed(4) && s2a_coop_duel_ack_allowed(7) && s2a_coop_duel_ack_allowed(8) &&
          !s2a_coop_duel_ack_allowed(5) && !s2a_coop_duel_ack_allowed(9), "ACK 只允许 START/SCORE/END");

    memset(&m, 0, sizeof m);
    m.rules_gen = 1; m.area = 0xa553aa86u; m.venue = 1; m.equip_set = 1; m.hp = 12; m.dmg = 2; m.time_limit_s = 90;
    m.countdown_s = 3; m.wins_needed = 2; m.max_rounds = 5; m.tick_hz = 30; m.window_ms = 100;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_RULES, &h, &m, buf, sizeof buf);
    CHECK(n == 64 && s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 1 && m.hp == 12 && m.time_limit_s == 90 &&
          m.window_ms == 100 && m.area == 0xa553aa86u, "RULES 往返");
    m.max_rounds = 1;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_RULES, &h, &m, buf, sizeof buf);
    CHECK(n == 64 && s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 0, "RULES max_rounds < wins_needed 拒绝");

    memset(&m, 0, sizeof m);
    m.ready_gen = 2; m.start_tick = 100; m.deadline_tick = 2800;
    m.spawn[0][0] = 1; m.spawn[0][1] = 2; m.spawn[0][2] = 3; m.spawn[1][0] = 4; m.spawn[1][1] = 5; m.spawn[1][2] = 6;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_START, &h, &m, buf, sizeof buf);
    CHECK(n == 76 && s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 1 && m.deadline_tick == 2800 &&
          m.spawn[1][2] == 6, "START 往返");

    memset(&m, 0, sizeof m);
    m.sample_seq = 9; m.ext_instance = 4; m.area = 0xa553aa86u; m.equip_set = 1; m.anim = 1; m.flags = 3;
    m.foot[0] = 1; m.foot[1] = 2; m.foot[2] = 3; m.root[0] = 4; m.root[1] = 5; m.root[2] = 6; m.tip[0] = 7;
    m.tip[1] = 8; m.tip[2] = 9; m.facing[0] = 0; m.facing[1] = 0; m.facing[2] = 1;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_POSE, &h, &m, buf, sizeof buf);
    CHECK(n == 106 && s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 1 && m.tip[2] == 9 && m.flags == 3,
          "POSE 往返（总长 106）");
    m.foot[0] = NAN;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_POSE, &h, &m, buf, sizeof buf);
    CHECK(n == 106 && s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 0, "POSE 非有限值拒绝");
    m.foot[0] = 1; m.flags = 8;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_POSE, &h, &m, buf, sizeof buf);
    CHECK(s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 0, "POSE 未定义位拒绝");

    memset(&m, 0, sizeof m);
    m.verdict_id = 11; m.instance = 22; m.attacker = 0; m.target = 1; m.verdict = 2; m.hp_before = 12; m.hp_after = 10;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_CONTACT, &h, &m, buf, sizeof buf);
    CHECK(n == 56 && s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 1 && m.verdict == 2 && m.hp_after == 10,
          "CONTACT 往返");
    m.hp_before = 10; m.hp_after = 12;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_CONTACT, &h, &m, buf, sizeof buf);
    CHECK(s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 0, "CONTACT 生命上升拒绝");
    m.hp_before = 12; m.hp_after = 10; m.verdict = 3;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_CONTACT, &h, &m, buf, sizeof buf);
    CHECK(s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 0, "CONTACT 判定枚举越界拒绝");

    memset(&m, 0, sizeof m);
    m.hp_now[0] = 8; m.hp_now[1] = 12; m.wins[0] = 1; m.phase = 3; m.remain_tick = 1234;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_SCORE, &h, &m, buf, sizeof buf);
    CHECK(n == 52 && s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 1 && m.remain_tick == 1234 && m.phase == 3,
          "SCORE 往返");
    m.phase = 7;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_SCORE, &h, &m, buf, sizeof buf);
    CHECK(s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 0, "SCORE 阶段越界拒绝");

    memset(&m, 0, sizeof m);
    m.result_id = 7; m.winner = 2; m.reason = 1; m.wins[0] = 1; m.wins[1] = 1; m.hp_now[0] = 6; m.hp_now[1] = 8;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_END, &h, &m, buf, sizeof buf);
    CHECK(n == 52 && s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 1 && m.result_id == 7 && m.winner == 2,
          "END 往返");
    m.winner = 3;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_END, &h, &m, buf, sizeof buf);
    CHECK(s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 0, "END 胜者越界拒绝");

    memset(&m, 0, sizeof m);
    m.ack_type = 7; m.ack_seq = 55; m.applied_rev = 4;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_ACK, &h, &m, buf, sizeof buf);
    CHECK(n == 49 && s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 1 && m.ack_seq == 55 && m.applied_rev == 4,
          "ACK 往返");
    memset(&m, 0, sizeof m);
    m.last_rev = 4; m.resync_result_id = 7;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_RESYNC, &h, &m, buf, sizeof buf);
    CHECK(n == 48 && s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 1 && m.resync_result_id == 7, "RESYNC 往返");
    memset(&m, 0, sizeof m);
    m.reason = 5; m.abort_scope = 1; m.known_rev = 9;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_ABORT, &h, &m, buf, sizeof buf);
    CHECK(n == 46 && s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 1 && m.reason == 5 && m.known_rev == 9,
          "ABORT 往返");
    m.abort_scope = 2;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_ABORT, &h, &m, buf, sizeof buf);
    CHECK(s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 0, "ABORT 范围越界拒绝");
    memset(&m, 0, sizeof m);
    m.clock_req = 3; m.t1 = 1000; m.t2 = 2000; m.t3 = 3000;
    n = s2a_coop_duel_pack(S2A_DUEL_MSG_CLOCK, &h, &m, buf, sizeof buf);
    CHECK(n == 68 && s2a_coop_duel_unpack(buf, (size_t)n, &fr, &m) == 1 && m.t3 == 3000, "CLOCK 往返");

    // 与 SW129 协议 magic 不冲突（RXD1 首字节 R，不是 S）
    CHECK(buf[0] == 'R' && buf[1] == 'X' && buf[2] == 'D' && buf[3] == '1', "独立 magic RXD1");

    if (fails) { printf("✗ t_s2a_coop_duel_proto：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_duel_proto\n");
    return 0;
}
