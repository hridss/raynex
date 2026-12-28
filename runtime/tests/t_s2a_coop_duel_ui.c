// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D4 决斗界面状态文本单测：大厅（规则未到/延迟未测）、准备、倒计时、比赛、失联暂停与重连倒计时、结算、中止、截断。
#include "../src/s2a_coop_duel_ui.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    s2a_duel_cfg cfg;
    s2a_duel_cfg_default(&cfg);
    s2a_duel d;
    s2a_duel_init(&d, &cfg, 7);
    s2a_coop_duel_ui_state ui;
    char buf[1024];

    // 大厅：房规未到、延迟未测
    s2a_coop_duel_ui_from(&d, 1, -1, 0, &ui);
    s2a_coop_duel_ui_format(&ui, buf, sizeof buf);
    CHECK(ui.mode == S2A_DUEL_UI_MODE_DUEL && !ui.rules_ready && ui.phase == 0, "大厅字段");
    CHECK(strstr(buf, "规则：等待房主设置") && strstr(buf, "延迟：未测"), "规则未到/延迟未测文案");
    CHECK(strstr(buf, "准备：主未准备 客未准备") && strstr(buf, "阶段：大厅"), "大厅准备与阶段文案");
    CHECK(strstr(buf, "比分：主 0 : 0 客（第 0/5 局，先赢 2 局）"), "大厅比分文案");

    // 只主方准备
    uint64_t t = 1000000000ull;   // 1 s
    s2a_duel_ready_set(&d, 0, 1, t);
    s2a_coop_duel_ui_from(&d, t / 1000000ull, 42, 3, &ui);
    s2a_coop_duel_ui_format(&ui, buf, sizeof buf);
    CHECK(ui.rules_ready && ui.latency_ms == 42 && ui.ready[0] == 1 && ui.ready[1] == 0 && ui.phase == 0, "单方准备");
    CHECK(strstr(buf, "规则：第 3 版") && strstr(buf, "延迟：42 ms") && !strstr(buf, "等待房主设置"),
          "规则版本与延迟数值");
    CHECK(strstr(buf, "准备：主已准备 客未准备"), "单方准备文案");

    // 双方准备 → 倒计时
    s2a_duel_ready_set(&d, 1, 1, t);
    s2a_coop_duel_ui_from(&d, t / 1000000ull + 1000, 42, 3, &ui);
    s2a_coop_duel_ui_format(&ui, buf, sizeof buf);
    CHECK(ui.phase == 2 && ui.countdown_ms == 2000 && ui.remain_ms == 0, "倒计时剩余 2 s");
    CHECK(strstr(buf, "阶段：倒计时") && strstr(buf, "倒计时：2.0 s"), "倒计时文案");

    // 进入比赛
    s2a_duel_tick(&d, t + 3000000000ull);
    s2a_coop_duel_ui_from(&d, t / 1000000ull + 3000 + 5000, 42, 3, &ui);
    s2a_coop_duel_ui_format(&ui, buf, sizeof buf);
    CHECK(ui.phase == 3 && ui.remain_ms == 85000 && ui.hp[0] == 12 && ui.hp[1] == 12, "比赛剩余 85 s");
    CHECK(strstr(buf, "阶段：比赛") && strstr(buf, "剩余：85.0 s") && strstr(buf, "生命：主 12 / 客 12"), "比赛文案");

    // 命中一次：客方掉 2 点
    int dmg = 0;
    uint64_t hit_ns = t + 8000000000ull;
    CHECK(s2a_duel_contact(&d, 0, 1, 0, 1, hit_ns, &dmg) == 1 && dmg == 2, "命中生效");
    s2a_coop_duel_ui_from(&d, hit_ns / 1000000ull, 42, 3, &ui);
    s2a_coop_duel_ui_format(&ui, buf, sizeof buf);
    CHECK(ui.hp[1] == 10 && ui.hp[0] == 12, "生命变化");
    CHECK(strstr(buf, "生命：主 12 / 客 10"), "生命文案");

    // 失联暂停：重连倒计时
    s2a_duel_disconnect(&d, 1, hit_ns);
    s2a_coop_duel_ui_from(&d, hit_ns / 1000000ull + 1000, 42, 3, &ui);
    s2a_coop_duel_ui_format(&ui, buf, sizeof buf);
    CHECK(ui.phase == 4 && ui.pause_reason == 1 && ui.reconnect_ms == 9000, "失联暂停字段");
    CHECK(strstr(buf, "阶段：暂停") && strstr(buf, "暂停原因：失联（重连倒计时 9.0 s）"), "失联暂停文案");
    CHECK(ui.remain_ms == 85000 && ui.countdown_ms == 0, "暂停期间剩余时间冻结");

    // 重连恢复
    s2a_duel_reconnect(&d, 1, hit_ns + 1000000000ull);
    s2a_coop_duel_ui_from(&d, hit_ns / 1000000ull + 1000, 42, 3, &ui);
    s2a_coop_duel_ui_format(&ui, buf, sizeof buf);
    CHECK(ui.phase == 3 && ui.pause_reason == 0 && ui.reconnect_ms == 0, "重连恢复");
    CHECK(!strstr(buf, "暂停原因"), "恢复后不显示暂停原因");

    // 打完两局：主方先赢 2 局
    uint64_t now = t + 9000000000ull;
    for (int round = 0; round < 2; round++) {
        for (int i = 0; i < 6; i++) s2a_duel_contact(&d, 0, 1, 0, (uint32_t)(round * 100 + i + 10), now, &dmg);
        s2a_duel_tick(&d, now);   // → ROUND_END 或 MATCH_END
        now += 2000000000ull;     // 超过 round_break_ms
        s2a_duel_tick(&d, now);   // 下一局 COUNTDOWN
        now += 4000000000ull;
        s2a_duel_tick(&d, now);   // COUNTDOWN → FIGHT
    }
    s2a_coop_duel_ui_from(&d, now / 1000000ull, 42, 3, &ui);
    s2a_coop_duel_ui_format(&ui, buf, sizeof buf);
    CHECK(ui.phase == 6 && ui.result == 1 && ui.score[0] == 2 && ui.score[1] == 0, "主方 2:0 结束");
    CHECK(strstr(buf, "阶段：结束") && strstr(buf, "结果：主胜") && strstr(buf, "比分：主 2 : 0 客"), "结算文案");

    // 主动中止
    s2a_duel d2;
    s2a_duel_init(&d2, &cfg, 8);
    s2a_duel_abort(&d2, t, 2);
    s2a_coop_duel_ui_from(&d2, t / 1000000ull, 42, 3, &ui);
    s2a_coop_duel_ui_format(&ui, buf, sizeof buf);
    CHECK(ui.phase == 6 && ui.aborted_reason == 2, "中止字段");
    CHECK(strstr(buf, "中止：主动中止"), "中止文案");

    // 截断：小缓冲仍以 NUL 结尾且不越界
    {
        char small[12];
        memset(small, 0x7f, sizeof small);
        size_t n = s2a_coop_duel_ui_format(&ui, small, 8);
        CHECK(n < 8 && small[7] == 0 && small[8] == 0x7f, "小缓冲截断不越界");
    }
    // 空状态：d == NULL 只填模式与规则
    s2a_coop_duel_ui_from(NULL, 0, 5, 0, &ui);
    CHECK(ui.mode == S2A_DUEL_UI_MODE_DUEL && !ui.rules_ready && ui.phase == 0 && ui.latency_ms == 5, "空状态");

    if (fails) { printf("✗ t_s2a_coop_duel_ui：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_duel_ui\n");
    return 0;
}
