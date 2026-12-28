// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D3 房主裁决状态机单测：RULES/READY/START、时间窗接触队列、同 tick 双杀、去重、格挡、超时、END/ACK、RESYNC 填充。
#include "../src/s2a_coop_duel_host.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)
#define MS(x) ((uint64_t)(x))   // 本单测的宿主 API 统一用毫秒

static void start_match(s2a_coop_duel_host *h) {
    s2a_duel_cfg cf;
    s2a_duel_cfg_default(&cf);
    s2a_coop_duel_host_init(h, &cf, 0x1234, 1, 0xa553aa86u, 1, 1, 30, 100, 0);
    s2a_duel_msg m;
    uint32_t gen = s2a_coop_duel_host_announce_ready(h, &m, 0);
    CHECK(gen == 1 && m.ready_gen == 1 && m.ready == 1 && m.rules_gen == 1, "READY 代号递增");
    uint32_t st = 0, dl = 0;
    CHECK(s2a_coop_duel_host_confirm_ready(h, 1, 0, &st, &dl) == 1 && st == 90 && dl == 2790,
          "确认 READY 后 START tick（3 s 倒计时、90 s 局）");
    s2a_coop_duel_host_commit(h, MS(3000));
    CHECK(h->duel.phase == S2A_DUEL_FIGHT, "倒计时结束进入 FIGHT");
}

int main(void) {
    s2a_coop_duel_host h;
    start_match(&h);
    s2a_duel_msg m;
    s2a_coop_duel_host_fill_rules(&h, &m);
    CHECK(m.rules_gen == 1 && m.area == 0xa553aa86u && m.venue == 1 && m.equip_set == 1 && m.hp == 12 && m.dmg == 2 &&
          m.time_limit_s == 90 && m.countdown_s == 3 && m.wins_needed == 2 && m.max_rounds == 5 && m.tick_hz == 30 &&
          m.window_ms == 100, "RULES 负载");
    s2a_coop_duel_host_fill_start(&h, &m);
    CHECK(m.ready_gen == 1 && m.start_tick < m.deadline_tick, "START 负载");

    // 时间窗：开始前 / 截止后拒绝
    CHECK(s2a_coop_duel_host_queue_contact(&h, 0, 1, 2, 1, 89, MS(3000)) == 0, "开始 tick 之前拒绝");
    CHECK(s2a_coop_duel_host_queue_contact(&h, 0, 1, 2, 1, 2790, MS(3000)) == 0, "截止 tick 及之后拒绝");
    // 合法命中
    CHECK(s2a_coop_duel_host_queue_contact(&h, 0, 1, 2, 10, 100, MS(3500)) == 1, "时间窗内命中入队");
    s2a_coop_duel_host_commit(&h, MS(3500));
    CHECK(h.out_n == 1 && h.out[0].verdict == 2 && h.out[0].hp_before == 12 && h.out[0].hp_after == 10 &&
          h.out[0].verdict_id == 1, "命中结算 12→10 并生成 CONTACT 结果");
    s2a_coop_duel_host_fill_contact(&h, 0, &m);
    CHECK(m.verdict == 2 && m.hp_before == 12 && m.hp_after == 10 && m.verdict_id == 1, "CONTACT 负载");
    uint32_t rev1 = h.duel.revision;
    s2a_coop_duel_host_fill_score(&h, &m);
    CHECK(m.hp_now[1] == 10 && m.wins[1] == 0 && m.phase == 3, "SCORE 负载与阶段");
    // 重复实例
    CHECK(s2a_coop_duel_host_queue_contact(&h, 0, 1, 2, 10, 101, MS(3600)) == 1, "重复实例入队");
    s2a_coop_duel_host_commit(&h, MS(3600));
    CHECK(h.out_n == 0 && h.duel.revision == rev1 && h.duel.hp[1] == 10, "重复实例不重复扣血/不出结果");
    // 格挡：0 点但消耗实例
    CHECK(s2a_coop_duel_host_queue_contact(&h, 0, 1, 1, 11, 102, MS(3700)) == 1, "格挡接触入队");
    s2a_coop_duel_host_commit(&h, MS(3700));
    CHECK(h.out_n == 1 && h.out[0].verdict == 1 && h.out[0].hp_after == 10 && h.duel.hp[1] == 10,
          "格挡 0 点且消耗实例");
    CHECK(s2a_coop_duel_host_queue_contact(&h, 0, 1, 2, 11, 103, MS(3800)) == 1, "同实例再次入队");
    s2a_coop_duel_host_commit(&h, MS(3800));
    CHECK(h.out_n == 0 && h.duel.hp[1] == 10, "格挡后同实例不补伤");
    // 落空：展示但不扣血
    CHECK(s2a_coop_duel_host_queue_contact(&h, 1, 0, 0, 12, 104, MS(3900)) == 1, "落空接触入队");
    s2a_coop_duel_host_commit(&h, MS(3900));
    CHECK(h.out_n == 1 && h.out[0].verdict == 0 && h.duel.hp[0] == 12, "落空不扣血");
    // ACK
    CHECK(s2a_coop_duel_host_on_ack(&h, S2A_DUEL_MSG_START, 1, 0, MS(4000)) == 1 && h.start_acked, "ACK START");
    CHECK(s2a_coop_duel_host_on_ack(&h, S2A_DUEL_MSG_ACK, 1, 0, MS(4000)) == 0, "ACK 类型 ACK 本身无效");
    CHECK(s2a_coop_duel_host_on_ack(&h, S2A_DUEL_MSG_SCORE, 2, rev1, MS(4000)) == 1, "ACK SCORE");
    // 同 tick 双杀：先把双方设为 2 点生命
    h.duel.hp[0] = h.duel.hp[1] = 2;
    CHECK(s2a_coop_duel_host_queue_contact(&h, 0, 1, 2, 20, 110, MS(4000)) == 1, "双杀0→1入队");
    CHECK(s2a_coop_duel_host_queue_contact(&h, 1, 0, 2, 21, 110, MS(4000)) == 1, "双杀1→0入队");
    s2a_coop_duel_host_commit(&h, MS(4000));
    CHECK(h.out_n == 2 && h.duel.phase == S2A_DUEL_ROUND_END && h.duel.round_result == 3 && h.duel.wins[0] == 0 &&
          h.duel.wins[1] == 0, "同 tick 双杀平局");
    // 下一局开始：新开始/截止 tick，旧局 tick 拒绝
    s2a_coop_duel_host_commit(&h, MS(4000) + MS(1500));
    s2a_coop_duel_host_commit(&h, MS(4000) + MS(1500) + MS(3000));
    CHECK(h.duel.phase == S2A_DUEL_FIGHT && h.duel.round_no == 2, "第二局开始");
    CHECK(s2a_coop_duel_host_queue_contact(&h, 0, 1, 2, 30, 110, MS(9000)) == 0, "旧局 tick 拒绝");
    // 超时结算
    uint64_t dl_ms = (uint64_t)h.deadline_tick * 1000ull / h.tick_hz;
    h.duel.hp[0] = 8; h.duel.hp[1] = 6;
    s2a_coop_duel_host_commit(&h, dl_ms);
    CHECK(h.duel.phase == S2A_DUEL_ROUND_END && h.duel.round_result == 1 && h.duel.wins[0] == 1, "超时余血高者胜");
    // 打到结束
    s2a_coop_duel_host_commit(&h, dl_ms + MS(1500));
    s2a_coop_duel_host_commit(&h, dl_ms + MS(1500) + MS(3000));
    CHECK(h.duel.phase == S2A_DUEL_FIGHT && h.duel.round_no == 3, "第三局开始");
    CHECK(s2a_coop_duel_host_queue_contact(&h, 0, 1, 2, 40, h.start_tick + 10, dl_ms + MS(4600)) == 1, "第三局命中入队");
    h.duel.hp[1] = 2;
    s2a_coop_duel_host_commit(&h, dl_ms + MS(4600));
    CHECK(h.duel.phase == S2A_DUEL_MATCH_END && h.duel.match_result == 1 && h.end_emitted && h.result_id != 0,
          "三局两胜结束并生成 END");
    s2a_coop_duel_host_fill_end(&h, &m);
    CHECK(m.result_id == h.result_id && m.winner == 0 && m.wins[0] == 2 && m.wins[1] == 0 && m.hp_now[0] == 12,
          "END 负载");
    uint32_t rid = h.result_id;
    s2a_coop_duel_host_commit(&h, dl_ms + MS(5000));
    CHECK(h.result_id == rid, "重复提交不重复生成 END 结果 ID");
    CHECK(s2a_coop_duel_host_on_ack(&h, S2A_DUEL_MSG_END, 9, h.duel.revision, dl_ms + MS(5000)) == 1 && h.end_acked,
          "ACK END");
    // 准备代不符拒绝
    s2a_duel_cfg cf;
    s2a_duel_cfg_default(&cf);
    s2a_coop_duel_host_init(&h, &cf, 99, 1, 1, 1, 1, 30, 100, 1);
    s2a_coop_duel_host_announce_ready(&h, &m, 0);
    CHECK(s2a_coop_duel_host_confirm_ready(&h, 2, 0, NULL, NULL) == 0, "准备代不符拒绝");
    // 通知主机座位写入 START 帧
    s2a_duel_hdr hh;
    memset(&hh, 0, sizeof hh);
    hh.seat = 1;
    s2a_coop_duel_host_confirm_ready(&h, 1, 0, NULL, NULL);
    s2a_coop_duel_host_fill_start(&h, &m);
    uint8_t buf[S2A_DUEL_MAX_FRAME];
    int n = s2a_coop_duel_pack(S2A_DUEL_MSG_START, &hh, &m, buf, sizeof buf);
    CHECK(n == 76 && buf[26] == 1 && buf[5] == S2A_DUEL_MSG_START, "填好的 START 可打包为 RXD1 帧");

    if (fails) { printf("✗ t_s2a_coop_duel_host：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_duel_host\n");
    return 0;
}
