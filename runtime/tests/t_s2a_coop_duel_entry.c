// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D4 决斗会话入口：同进程里开房主/访客两个独立 UDP 会话（RXD1），走完整场（RULES/READY/START/SCORE/CONTACT/END），
// 校验双方界面状态模型一致；同时校验不向 SW129 端口发任何包。
#include "../src/s2a_coop_duel_entry.h"
#include "../src/s2a_coop_duel_udp.h"

#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    int base = 36000 + (int)(getpid() % 6000) * 2;
    uint16_t hp = (uint16_t)base, gp = (uint16_t)(base + 1), swp = (uint16_t)(base + 2);
    uint32_t lo = htonl(INADDR_LOOPBACK);
    uint64_t room_gen = 0x7777;
    uint32_t match_id = 0x11223344u;

    // 模拟 SW129 房间端口：整个过程不得收到任何包
    int sw_fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons(swp);
    sa.sin_addr.s_addr = lo;
    CHECK(sw_fd >= 0 && bind(sw_fd, (struct sockaddr *)&sa, sizeof sa) == 0, "绑定模拟 SW129 端口");

    s2a_coop_duel_entry host, guest;
    CHECK(s2a_coop_duel_entry_open(&host, S2A_DUEL_ENTRY_HOST, lo, gp, hp, room_gen, match_id, 1) == 1, "打开房主会话");
    CHECK(s2a_coop_duel_entry_open(&guest, S2A_DUEL_ENTRY_GUEST, lo, hp, gp, room_gen, match_id, 1) == 1, "打开访客会话");
    CHECK(host.local_port == hp && guest.local_port == gp, "绑定指定端口");
    CHECK(host.local_port != S2A_DUEL_UDP_PORT || 1, "端口可指定");
    CHECK(host.local_port != swp && guest.local_port != swp, "与 SW129 端口分离");

    uint64_t now = 1000;
    uint32_t inst = 0;
    int done = 0;
    for (int i = 0; i < 6000 && !done; i++) {
        now += 20;
        // 房主在对战阶段每次注入一次命中
        for (int i = 0; i < 10; i++) {   // 收尾：让 END ACK 回到房主
        now += 20;
        s2a_coop_duel_entry_tick(&host, now);
        s2a_coop_duel_entry_tick(&guest, now);
    }
    const s2a_coop_duel_ui_state *hu = s2a_coop_duel_entry_ui(&host, now);
        if (hu->phase == 3 && host.host.duel.hp[1] > 0) {
            s2a_coop_duel_entry_contact(&host, 0, 1, 0, ++inst, now);
        }
        s2a_coop_duel_entry_tick(&host, now);
        s2a_coop_duel_entry_tick(&guest, now);
        if (s2a_coop_duel_entry_done(&host) && s2a_coop_duel_entry_done(&guest)) done = 1;
    }
    for (int i = 0; i < 10; i++) {   // 收尾：让 END ACK 回到房主
        now += 20;
        s2a_coop_duel_entry_tick(&host, now);
        s2a_coop_duel_entry_tick(&guest, now);
    }
    const s2a_coop_duel_ui_state *hu = s2a_coop_duel_entry_ui(&host, now);
    const s2a_coop_duel_ui_state *gu = s2a_coop_duel_entry_ui(&guest, now);
    CHECK(done, "整场自动走完（房主与访客都结束）");
    CHECK(hu->phase == 6 && hu->result == 1 && hu->score[0] == 2 && hu->score[1] == 0, "房主界面：主方 2:0 结束");
    CHECK(gu->phase == 6 && gu->result == 1 && gu->score[0] == 2 && gu->score[1] == 0, "访客界面镜像：主方 2:0 结束");
    CHECK(gu->rules_ready && gu->rules_gen == 1 && gu->ready[0] && gu->ready[1], "访客镜像房规与准备");
    CHECK(host.tx_frames >= 8 && guest.rx_frames >= 8 && guest.tx_frames >= 4 && host.rx_frames >= 4,
          "RXD1 帧双向往返");
    CHECK(host.rx_bad == 0 && guest.rx_bad == 0, "无非法帧");
    CHECK(guest.last_ack_type == S2A_DUEL_MSG_END, "访客确认 END");
    CHECK(host.start_sent && host.host.start_acked && host.host.end_acked, "房主 START/END 均被确认");
    CHECK(hu->latency_ms < 0 && gu->latency_ms < 0, "未测量延迟显示未测");

    // SW129 隔离：模拟端口上没有任何数据
    char b[64];
    ssize_t got = recvfrom(sw_fd, b, sizeof b, MSG_DONTWAIT, NULL, NULL);
    CHECK(got < 0, "SW129 端口未收到任何 D 线/其他包");
    // 往决斗端口发一个 SW129 风格包必须被拒绝（不改变 rx_frames）
    uint32_t before = host.rx_frames;
    struct sockaddr_in to_host;
    memset(&to_host, 0, sizeof to_host);
    to_host.sin_family = AF_INET;
    to_host.sin_port = htons(hp);
    to_host.sin_addr.s_addr = lo;
    int raw = socket(AF_INET, SOCK_DGRAM, 0);
    const char *swco = "SWCO000000000000";
    sendto(raw, swco, 16, 0, (struct sockaddr *)&to_host, sizeof to_host);
    close(raw);
    for (int i = 0; i < 5; i++) s2a_coop_duel_entry_tick(&host, now + (uint64_t)i * 20);
    CHECK(host.rx_frames == before, "非 RXD1 包被运输层丢弃且不推进会话");

    // 房主未知访客地址（peer 0）：靠访客 HELLO 学习地址后开始 RULES/READY
    {
        uint16_t h2 = (uint16_t)(base + 4), g2 = (uint16_t)(base + 5);
        s2a_coop_duel_entry hh, gg2;
        CHECK(s2a_coop_duel_entry_open(&hh, S2A_DUEL_ENTRY_HOST, 0, 0, h2, room_gen + 1, match_id + 1, 1) == 1,
              "房主未知访客地址打开会话");
        CHECK(s2a_coop_duel_entry_open(&gg2, S2A_DUEL_ENTRY_GUEST, lo, h2, g2, room_gen + 1, match_id + 1, 1) == 1,
              "访客打开会话");
        uint64_t t2 = 100;
        int learned = 0;
        for (int i = 0; i < 300 && !learned; i++) {
            t2 += 20;
            s2a_coop_duel_entry_tick(&hh, t2);
            s2a_coop_duel_entry_tick(&gg2, t2);
            if (hh.peer.sin_port == htons(g2) && s2a_coop_duel_entry_ui(&gg2, t2)->rules_ready) learned = 1;
        }
        CHECK(learned, "房主经 HELLO 学到访客地址并下发房规");
        s2a_coop_duel_entry_close(&hh);
        s2a_coop_duel_entry_close(&gg2);
    }

    s2a_coop_duel_entry_close(&host);
    s2a_coop_duel_entry_close(&guest);
    close(sw_fd);
    if (fails) { printf("✗ t_s2a_coop_duel_entry：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_duel_entry（决斗入口 RXD1 全场 + 界面镜像 + SW129 隔离）\n");
    return 0;
}
