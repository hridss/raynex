// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D2/D4 独立决斗 UDP 承载：本机回环收发 RXD1 HELLO / RULES / READY / START / ACK / POSE，
// 非法帧与 SW129 magic 不进入通道；不连接普通 SW129 房间。
#include "../src/s2a_coop_duel_udp.h"

#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

static void peer4(struct sockaddr_in *a, uint16_t port) {
    memset(a, 0, sizeof *a);
    a->sin_family = AF_INET;
    a->sin_port = htons(port);
    a->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
}

static int recv_wait(int fd, s2a_duel_frame *fr, s2a_duel_msg *m, struct sockaddr_in *from) {
    for (int i = 0; i < 200; i++) {
        int r = s2a_duel_udp_recv(fd, fr, m, from);
        if (r == 1) return 1;
        usleep(1000);   // 0 暂无数据 / -1 已丢弃的非法包：继续等合法帧
    }
    return 0;
}

static int build(uint8_t type, uint32_t *seq, uint32_t *rev, const s2a_duel_msg *m, uint8_t *buf, size_t cap) {
    s2a_duel_hdr h;
    memset(&h, 0, sizeof h);
    h.room_gen = 0x1234;
    h.match_id = 0x55aa0001u;
    h.round_no = 1;
    h.seat = 0;
    h.seq = ++*seq;
    h.tick = 100;
    h.revision = *rev;
    return s2a_coop_duel_pack(type, &h, m, buf, cap);
}

int main(void) {
    int a = s2a_duel_udp_open(0), b = s2a_duel_udp_open(0);
    CHECK(a >= 0 && b >= 0, "UDP 端口绑定");
    uint16_t pa = 0, pb = 0;
    CHECK(s2a_duel_udp_port(a, &pa) && s2a_duel_udp_port(b, &pb) && pa && pb && pa != pb, "取到不同端口");
    struct sockaddr_in to_b, to_a;
    peer4(&to_b, pb);
    peer4(&to_a, pa);

    uint32_t seq = 0, rev = 0;
    uint8_t buf[S2A_DUEL_MAX_FRAME];
    s2a_duel_msg m;
    s2a_duel_frame fr;
    struct sockaddr_in from;

    // HELLO
    memset(&m, 0, sizeof m);
    m.hello_min = 1; m.hello_max = 1; m.caps = S2A_DUEL_HELLO_CAP_TRAJ | S2A_DUEL_HELLO_CAP_RELIABLE; m.manifest = 1;
    int n = build(S2A_DUEL_MSG_HELLO, &seq, &rev, &m, buf, sizeof buf);
    CHECK(n == (int)(S2A_DUEL_HDR_SIZE + 8), "HELLO 帧长");
    CHECK(s2a_duel_udp_send(a, &to_b, buf, (size_t)n) == 1, "发 HELLO");
    CHECK(recv_wait(b, &fr, &m, &from) == 1 && fr.h.type == S2A_DUEL_MSG_HELLO &&
          m.hello_min == 1 && m.caps == 3 && from.sin_port == htons(pa), "收 HELLO 且来源端口正确");

    // RULES（房主 → 客）
    memset(&m, 0, sizeof m);
    m.rules_gen = 1; m.area = 0xa553aa86u; m.venue = 1; m.equip_set = 1; m.hp = 12; m.dmg = 2; m.time_limit_s = 90;
    m.countdown_s = 3; m.wins_needed = 2; m.max_rounds = 5; m.tick_hz = 30; m.window_ms = 100;
    n = build(S2A_DUEL_MSG_RULES, &seq, &rev, &m, buf, sizeof buf);
    CHECK(s2a_duel_udp_send(b, &to_a, buf, (size_t)n) == 1, "发 RULES");
    CHECK(recv_wait(a, &fr, &m, &from) == 1 && fr.h.type == S2A_DUEL_MSG_RULES && m.hp == 12 &&
          m.dmg == 2 && m.tick_hz == 30 && from.sin_port == htons(pb), "收 RULES");

    // READY / START
    memset(&m, 0, sizeof m);
    m.rules_gen = 1; m.ready_gen = 2; m.ready = 1;
    n = build(S2A_DUEL_MSG_READY, &seq, &rev, &m, buf, sizeof buf);
    CHECK(s2a_duel_udp_send(b, &to_a, buf, (size_t)n) == 1, "发 READY");
    CHECK(recv_wait(a, &fr, &m, &from) == 1 && fr.h.type == S2A_DUEL_MSG_READY && m.ready_gen == 2,
          "收 READY");
    memset(&m, 0, sizeof m);
    m.ready_gen = 2; m.start_tick = 100; m.deadline_tick = 2800;
    m.spawn[0][0] = -5; m.spawn[1][0] = 5;
    n = build(S2A_DUEL_MSG_START, &seq, &rev, &m, buf, sizeof buf);
    CHECK(s2a_duel_udp_send(b, &to_a, buf, (size_t)n) == 1, "发 START");
    CHECK(recv_wait(a, &fr, &m, &from) == 1 && fr.h.type == S2A_DUEL_MSG_START && m.start_tick == 100 &&
          m.deadline_tick == 2800 && m.spawn[0][0] == -5, "收 START");

    // ACK
    memset(&m, 0, sizeof m);
    m.ack_type = S2A_DUEL_MSG_START; m.ack_seq = seq; m.applied_rev = rev;
    n = build(S2A_DUEL_MSG_ACK, &seq, &rev, &m, buf, sizeof buf);
    CHECK(s2a_duel_udp_send(a, &to_b, buf, (size_t)n) == 1, "发 ACK");
    CHECK(recv_wait(b, &fr, &m, &from) == 1 && fr.h.type == S2A_DUEL_MSG_ACK &&
          m.ack_type == S2A_DUEL_MSG_START && m.ack_seq == seq - 1, "收 ACK");

    // POSE
    memset(&m, 0, sizeof m);
    m.sample_seq = 7; m.ext_instance = 9; m.area = 0xa553aa86u; m.equip_set = 1; m.anim = 1; m.flags = 1;
    m.foot[0] = 1; m.root[1] = 1; m.tip[2] = 1; m.facing[0] = 1;
    n = build(S2A_DUEL_MSG_POSE, &seq, &rev, &m, buf, sizeof buf);
    CHECK(s2a_duel_udp_send(a, &to_b, buf, (size_t)n) == 1, "发 POSE");
    CHECK(recv_wait(b, &fr, &m, &from) == 1 && fr.h.type == S2A_DUEL_MSG_POSE && m.sample_seq == 7 &&
          m.foot[0] == 1, "收 POSE");

    // 发送端拒绝非法帧 / SW129 magic
    uint8_t bad[S2A_DUEL_MAX_FRAME];
    memcpy(bad, buf, (size_t)n);
    bad[0] = 'S'; bad[1] = 'W'; bad[2] = 'C'; bad[3] = 'O';
    CHECK(s2a_duel_udp_send(a, &to_b, bad, (size_t)n) == 0, "拒绝 SW129 magic");
    CHECK(s2a_duel_udp_send(a, &to_b, buf, S2A_DUEL_HDR_SIZE - 1) == 0, "拒绝截短帧");
    // 接收端丢弃非法包，随后取到合法帧
    CHECK(sendto(a, bad, (size_t)n, 0, (struct sockaddr *)&to_b, sizeof to_b) == n, "注入非法 UDP 包");
    uint8_t good[S2A_DUEL_MAX_FRAME];
    uint32_t q = seq, r = rev;
    s2a_duel_msg h = {0};
    h.hello_min = 1; h.hello_max = 1; h.caps = S2A_DUEL_HELLO_CAP_TRAJ | S2A_DUEL_HELLO_CAP_RELIABLE; h.manifest = 1;
    int gn = build(S2A_DUEL_MSG_HELLO, &q, &r, &h, good, sizeof good);
    CHECK(gn > 0 && s2a_duel_udp_send(a, &to_b, good, (size_t)gn) == 1, "非法包后发合法帧");
    CHECK(recv_wait(b, &fr, &m, &from) == 1 && fr.h.type == S2A_DUEL_MSG_HELLO, "跳过非法包收到合法帧");

    close(a);
    close(b);
    if (fails) { printf("✗ t_s2a_coop_duel_udp：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_duel_udp\n");
    return 0;
}
