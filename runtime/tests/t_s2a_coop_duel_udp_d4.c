// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D4 独立决斗 UDP 双端演练：RXD1 控制帧（RULES/READY/START/ACK/SCORE/END）经独立 UDP 承载，
// 房主用 s2a_coop_duel_host 结算，客只回 ACK；不连接 SW129、不写游戏。
#include "../src/s2a_coop_duel.h"
#include "../src/s2a_coop_duel_host.h"
#include "../src/s2a_coop_duel_proto.h"
#include "../src/s2a_coop_duel_udp.h"

#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)
#define MS(x) ((uint64_t)(x))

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
        usleep(1000);
    }
    return 0;
}

static int send_type(int fd, const struct sockaddr_in *to, uint8_t seat, uint64_t room_gen, uint32_t match_id,
                     uint32_t *seq, uint32_t tick, uint32_t rev, uint8_t type, const s2a_duel_msg *m) {
    s2a_duel_hdr h;
    memset(&h, 0, sizeof h);
    h.room_gen = room_gen;
    h.match_id = match_id;
    h.round_no = 1;
    h.seat = seat;
    h.seq = ++*seq;
    h.tick = tick;
    h.revision = rev;
    uint8_t buf[S2A_DUEL_MAX_FRAME];
    int n = s2a_coop_duel_pack(type, &h, m, buf, sizeof buf);
    return n > 0 && s2a_duel_udp_send(fd, to, buf, (size_t)n) == 1;
}

static int guest_ack(int fd, const struct sockaddr_in *to, uint32_t *seq, uint32_t room_gen, uint32_t match_id,
                     uint32_t tick, const s2a_duel_frame *fr, uint8_t acked_type) {
    s2a_duel_msg a;
    memset(&a, 0, sizeof a);
    a.ack_type = acked_type;
    a.ack_seq = fr->h.seq;
    a.applied_rev = fr->h.revision;
    return send_type(fd, to, 1, room_gen, match_id, seq, tick, 0, S2A_DUEL_MSG_ACK, &a);
}

int main(void) {
    int host_fd = s2a_duel_udp_open(0), guest_fd = s2a_duel_udp_open(0);
    if (host_fd < 0 || guest_fd < 0) {
        if (host_fd >= 0) close(host_fd);
        if (guest_fd >= 0) close(guest_fd);
        fprintf(stderr, "✗ t_s2a_coop_duel_udp_d4：绑定 UDP 失败\n");
        return 1;
    }
    uint16_t hp = 0, gp = 0;
    CHECK(s2a_duel_udp_port(host_fd, &hp) && s2a_duel_udp_port(guest_fd, &gp), "取端口");
    struct sockaddr_in to_guest, to_host;
    peer4(&to_guest, gp);
    peer4(&to_host, hp);

    const uint64_t room_gen = 0x1001;
    const uint32_t match_id = 0x55aa0001u;
    s2a_duel_cfg cf;
    s2a_duel_cfg_default(&cf);
    s2a_coop_duel_host h;
    s2a_coop_duel_host_init(&h, &cf, match_id, 1, 0xa553aa86u, 1, 1, 30, 100, 0);
    s2a_duel_msg m;
    uint32_t ready_gen = s2a_coop_duel_host_announce_ready(&h, &m, 0);
    CHECK(ready_gen == 1, "房主公布准备代号 1");

    uint32_t host_seq = 0, guest_seq = 0;
    s2a_duel_frame fr;
    s2a_duel_msg gm = {0};

    // RULES → 客回 READY
    memset(&m, 0, sizeof m);
    s2a_coop_duel_host_fill_rules(&h, &m);
    CHECK(send_type(host_fd, &to_guest, 0, room_gen, match_id, &host_seq, 0, 0, S2A_DUEL_MSG_RULES, &m) == 1,
          "发 RULES");
    CHECK(recv_wait(guest_fd, &fr, &gm, NULL) == 1 && fr.h.type == S2A_DUEL_MSG_RULES && gm.hp == 12 &&
          gm.tick_hz == 30, "客收 RULES");
    s2a_duel_msg rr;
    memset(&rr, 0, sizeof rr);
    rr.rules_gen = gm.rules_gen;
    rr.ready_gen = ready_gen;
    rr.ready = 1;
    CHECK(send_type(guest_fd, &to_host, 1, room_gen, match_id, &guest_seq, 0, 0, S2A_DUEL_MSG_READY, &rr) == 1,
          "客回 READY");
    CHECK(recv_wait(host_fd, &fr, &gm, NULL) == 1 && fr.h.type == S2A_DUEL_MSG_READY && gm.ready_gen == ready_gen,
          "房主收 READY");
    uint32_t start_tick = 0, deadline = 0;
    CHECK(s2a_coop_duel_host_confirm_ready(&h, gm.ready_gen, 0, &start_tick, &deadline) == 1 && deadline > start_tick,
          "房主确认准备并定 START/截止 tick");

    // START → 客 ACK
    memset(&m, 0, sizeof m);
    s2a_coop_duel_host_fill_start(&h, &m);
    CHECK(send_type(host_fd, &to_guest, 0, room_gen, match_id, &host_seq, start_tick, 0, S2A_DUEL_MSG_START, &m) == 1,
          "发 START");
    CHECK(recv_wait(guest_fd, &fr, &gm, NULL) == 1 && fr.h.type == S2A_DUEL_MSG_START &&
          gm.start_tick == start_tick && gm.deadline_tick == deadline, "客收 START");
    CHECK(guest_ack(guest_fd, &to_host, &guest_seq, room_gen, match_id, start_tick, &fr, S2A_DUEL_MSG_START) == 1,
          "客 ACK START");
    CHECK(recv_wait(host_fd, &fr, &gm, NULL) == 1 && fr.h.type == S2A_DUEL_MSG_ACK &&
          s2a_coop_duel_host_on_ack(&h, gm.ack_type, gm.ack_seq, gm.applied_rev, MS(3000)) == 1 && h.start_acked,
          "房主收 ACK START");

    // 进入对战，房主权威结算多次命中直到比赛结束；客收 CONTACT/SCORE/END 并回 ACK SCORE/END
    s2a_coop_duel_host_commit(&h, MS(3000));
    CHECK(h.duel.phase == S2A_DUEL_FIGHT, "倒计时后进入对战");
    uint64_t now = MS(3000);
    uint32_t instance = 0;
    int contacts_sent = 0, scores_sent = 0, rounds = 0;
    // READY 未送达时不会进入 FIGHT，rounds 也不会递增。
    while (!fails && h.duel.phase != S2A_DUEL_MATCH_END && rounds < 8 && !h.end_emitted) {
        if (h.duel.phase == S2A_DUEL_FIGHT) {
            while (h.duel.hp[1] > 0 && h.duel.phase == S2A_DUEL_FIGHT) {
                now += 100;
                uint32_t tick = h.start_tick + 10 + (++instance);
                CHECK(s2a_coop_duel_host_queue_contact(&h, 0, 1, 2, instance, tick, now) == 1, "命中入队");
                s2a_coop_duel_host_commit(&h, now);
                if (h.out_n > 0) {
                    int idx = h.out_n - 1;
                    memset(&m, 0, sizeof m);
                    s2a_coop_duel_host_fill_contact(&h, idx, &m);
                    CHECK(send_type(host_fd, &to_guest, 0, room_gen, match_id, &host_seq, tick, h.duel.revision,
                                    S2A_DUEL_MSG_CONTACT, &m) == 1, "发 CONTACT");
                    CHECK(recv_wait(guest_fd, &fr, &gm, NULL) == 1 && fr.h.type == S2A_DUEL_MSG_CONTACT &&
                          gm.verdict == 2, "客收 CONTACT 命中");
                    contacts_sent++;
                    memset(&m, 0, sizeof m);
                    s2a_coop_duel_host_fill_score(&h, &m);
                    CHECK(send_type(host_fd, &to_guest, 0, room_gen, match_id, &host_seq, tick, h.duel.revision,
                                    S2A_DUEL_MSG_SCORE, &m) == 1, "发 SCORE");
                    CHECK(recv_wait(guest_fd, &fr, &gm, NULL) == 1 && fr.h.type == S2A_DUEL_MSG_SCORE, "客收 SCORE");
                    scores_sent++;
                    CHECK(guest_ack(guest_fd, &to_host, &guest_seq, room_gen, match_id, tick, &fr, S2A_DUEL_MSG_SCORE) == 1,
                          "客 ACK SCORE");
                    CHECK(recv_wait(host_fd, &fr, &gm, NULL) == 1 &&
                          s2a_coop_duel_host_on_ack(&h, gm.ack_type, gm.ack_seq, gm.applied_rev, now) == 1,
                          "房主收 ACK SCORE");
                }
            }
            rounds++;
        }
        now += MS(1500);
        s2a_coop_duel_host_commit(&h, now);
        if (h.duel.phase == S2A_DUEL_ROUND_END) {
            now += MS(3000);
            s2a_coop_duel_host_commit(&h, now);
        }
    }
    CHECK(contacts_sent >= 1 && scores_sent >= 1, "至少一次 CONTACT/SCORE 经 UDP 往返");
    CHECK(h.duel.phase == S2A_DUEL_MATCH_END, "比赛结束");
    memset(&m, 0, sizeof m);
    s2a_coop_duel_host_fill_end(&h, &m);
    CHECK(send_type(host_fd, &to_guest, 0, room_gen, match_id, &host_seq, h.duel.revision, h.duel.revision,
                    S2A_DUEL_MSG_END, &m) == 1, "发 END");
    CHECK(recv_wait(guest_fd, &fr, &gm, NULL) == 1 && fr.h.type == S2A_DUEL_MSG_END, "客收 END");
    CHECK(guest_ack(guest_fd, &to_host, &guest_seq, room_gen, match_id, 0, &fr, S2A_DUEL_MSG_END) == 1, "客 ACK END");
    CHECK(recv_wait(host_fd, &fr, &gm, NULL) == 1 &&
          s2a_coop_duel_host_on_ack(&h, gm.ack_type, gm.ack_seq, gm.applied_rev, now) == 1 && h.end_acked,
          "房主收 ACK END");

    close(host_fd);
    close(guest_fd);
    if (fails) { printf("✗ t_s2a_coop_duel_udp_d4：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_duel_udp_d4\n");
    return 0;
}
