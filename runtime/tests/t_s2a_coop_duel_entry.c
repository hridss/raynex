// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D4 决斗会话入口：同进程里开房主/访客两个独立 UDP 会话（RXD1），走完整场（RULES/READY/START/SCORE/CONTACT/END），
// 校验双方界面状态模型一致；同时校验不向 SW129 端口发任何包。
#include "../src/s2a_coop_duel_entry.h"
#include "../src/s2a_coop_duel_udp.h"

#include <arpa/inet.h>
#include <stdio.h>
#include <poll.h>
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
    // C1：访客启动时用本机时钟生成自己的编号，和房主不同；靠 HELLO 握手对齐。
    CHECK(s2a_coop_duel_entry_open(&guest, S2A_DUEL_ENTRY_GUEST, lo, hp, gp, room_gen + 0x99, match_id ^ 0x5a5a, 1) == 1,
          "打开访客会话（编号与房主不同）");
    CHECK(guest.room_gen != host.room_gen && guest.match_id != host.match_id, "开局两端编号不同");
    CHECK(host.local_port == hp && guest.local_port == gp, "绑定指定端口");
    CHECK(host.local_port != swp && guest.local_port != swp, "与 SW129 端口分离");

    // 在访客第一次 tick 前注入，确保只有 SWCO 在队列中，避免把迟到的合法 ACK 计入结果。
    struct sockaddr_in dst = sa;
    dst.sin_port = htons(hp);
    CHECK(sendto(sw_fd, "SWCO000000000000", 16, 0, (struct sockaddr *)&dst, sizeof dst) == 16, "注入 SWCO 包成功");
    struct pollfd pending = {.fd = host.fd, .events = POLLIN};
    CHECK(poll(&pending, 1, 500) == 1 && (pending.revents & POLLIN), "SWCO 已到达决斗端口");
    s2a_coop_duel_entry_tick(&host, 980);
    CHECK(host.rx_frames == 0 && host.rx_bad == 0 && !host.start_sent && poll(&pending, 1, 0) == 0,
          "非 RXD1 包被运输层丢弃且不推进会话");

    uint64_t now = 1000;
    uint32_t inst = 0;
    int done = 0;
    for (int i = 0; i < 6000 && !done; i++) {
        now += 20;
        // 房主本地采样的是访客命中房主。
        const s2a_coop_duel_ui_state *hu = s2a_coop_duel_entry_ui(&host, now);
        if (hu->phase == 3 && host.host.duel.hp[0] > 0) {
            s2a_coop_duel_entry_contact(&host, 1, 0, 0, ++inst, now);
        }
        s2a_coop_duel_entry_tick(&host, now);
        s2a_coop_duel_entry_tick(&guest, now);
        if (s2a_coop_duel_entry_done(&host) && s2a_coop_duel_entry_done(&guest)) done = 1;
    }
    for (int i = 0; i < 400 && !host.host.end_acked; i++) {
        now += 20;
        s2a_coop_duel_entry_tick(&host, now);
        s2a_coop_duel_entry_tick(&guest, now);
    }
    const s2a_coop_duel_ui_state *hu = s2a_coop_duel_entry_ui(&host, now);
    const s2a_coop_duel_ui_state *gu = s2a_coop_duel_entry_ui(&guest, now);
    CHECK(done, "整场自动走完（房主与访客都结束）");
    CHECK(hu->phase == 6 && hu->result == 2 && hu->score[0] == 0 && hu->score[1] == 2, "房主界面：客方 2:0 结束");
    CHECK(gu->phase == 6 && gu->result == 2 && gu->score[0] == 0 && gu->score[1] == 2, "访客界面镜像：客方 2:0 结束");
    CHECK(gu->rules_ready && gu->rules_gen == 1 && gu->ready[0] && gu->ready[1], "访客镜像房规与准备");
    // C1：开局编号不同，握手后访客对齐到房主的 room_gen/match_id，后续帧才通过过滤。
    CHECK(guest.ids_adopted && guest.room_gen == host.room_gen && guest.match_id == host.match_id,
          "访客在握手中取得房主的房间代号与比赛编号");
    CHECK(guest.rx_early > 0, "对齐前收到的帧按握手竞态计数（不计入非法帧）");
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
    // 房主未知访客地址（peer 0）：靠访客 HELLO 学习地址后开始 RULES/READY
    {
        uint16_t h2 = (uint16_t)(base + 4), g2 = (uint16_t)(base + 5);
        s2a_coop_duel_entry hh, gg2;
        CHECK(s2a_coop_duel_entry_open(&hh, S2A_DUEL_ENTRY_HOST, 0, 0, h2, room_gen + 1, match_id + 1, 1) == 1,
              "房主未知访客地址打开会话");
        CHECK(s2a_coop_duel_entry_open(&gg2, S2A_DUEL_ENTRY_GUEST, lo, h2, g2, 0, 0, 1) == 1,
              "访客打开会话");
        uint64_t t2 = 100;
        int learned = 0;
        for (int i = 0; i < 300 && !learned; i++) {
            t2 += 20;
            s2a_coop_duel_entry_tick(&hh, t2);
            s2a_coop_duel_entry_tick(&gg2, t2);
            if (hh.peer.sin_port == htons(g2) && gg2.ids_adopted && s2a_coop_duel_entry_ui(&gg2, t2)->rules_ready) learned = 1;
        }
        CHECK(learned, "房主经 HELLO 学到访客地址并下发房规");
        s2a_coop_duel_entry_close(&hh);
        s2a_coop_duel_entry_close(&gg2);
    }

    // C2：访客只上报自己受击，房主是攻击者。
    {
        uint16_t h3 = (uint16_t)(base + 6), g3 = (uint16_t)(base + 7);
        s2a_coop_duel_entry h3e, g3e;
        CHECK(s2a_coop_duel_entry_open(&h3e, S2A_DUEL_ENTRY_HOST, lo, g3, h3, 0x8888u, 0x99aabbccu, 1) == 1,
              "C2 房主打开会话");
        CHECK(s2a_coop_duel_entry_open(&g3e, S2A_DUEL_ENTRY_GUEST, lo, h3, g3, 0, 0, 1) == 1,
              "C2 访客打开会话（编号留空等对齐）");
        uint64_t t3 = 100;
        uint32_t inst3 = 0;
        int done3 = 0, reported = 0;
        for (int i = 0; i < 6000 && !done3; i++) {
            t3 += 20;
            if (!reported && s2a_coop_duel_entry_ui(&g3e, t3)->phase == 3)
                CHECK(!s2a_coop_duel_entry_report_contact(&g3e, 1, 0, 0, 1, t3), "访客不能上报房主受击");
            if (s2a_coop_duel_entry_ui(&g3e, t3)->phase == 3 &&
                s2a_coop_duel_entry_report_contact(&g3e, 0, 1, 0, ++inst3, t3))
                reported++;
            s2a_coop_duel_entry_tick(&h3e, t3);
            s2a_coop_duel_entry_tick(&g3e, t3);
            if (s2a_coop_duel_entry_done(&h3e) && s2a_coop_duel_entry_done(&g3e)) done3 = 1;
        }
        const s2a_coop_duel_ui_state *u3 = s2a_coop_duel_entry_ui(&h3e, t3);
        CHECK(reported > 0, "C2 访客在 FIGHT 阶段上报了接触");
        CHECK(done3 && u3->phase == 6 && u3->score[0] == 2 && u3->score[1] == 0 && u3->result == 1,
              "C2 房主按访客上报的接触结算（主方 2:0 胜）");
        // C3 双方结算：访客侧的界面镜像必须与房主一致（阶段、比分、胜负）
        const s2a_coop_duel_ui_state *g3u = s2a_coop_duel_entry_ui(&g3e, t3);
        CHECK(g3u->phase == 6 && g3u->result == 1 && g3u->score[0] == 2 && g3u->score[1] == 0,
              "C3 访客侧结算镜像与房主一致");
        s2a_coop_duel_entry_close(&h3e);
        s2a_coop_duel_entry_close(&g3e);
    }

    s2a_coop_duel_entry_close(&host);
    s2a_coop_duel_entry_close(&guest);
    close(sw_fd);
    if (fails) { printf("✗ t_s2a_coop_duel_entry：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_duel_entry（决斗入口 RXD1 全场 + 界面镜像 + SW129 隔离）\n");
    return 0;
}
