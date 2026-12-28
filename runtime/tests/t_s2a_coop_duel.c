// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D 线双人决斗纯规则单测：阶段、倒计时边界、去重、盾、同 tick 双杀、超时、三局两胜/五局限、失联暂停与中止。
#include "../src/s2a_coop_duel.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)
#define MS(x) ((uint64_t)(x) * 1000000ull)

static void start_fight(s2a_duel *d) {
    uint64_t t = 0;
    s2a_duel_init(d, NULL, 7);
    s2a_duel_ready_set(d, 0, 1, t);
    s2a_duel_ready_set(d, 1, 1, t);
    s2a_duel_tick(d, t + MS(3000));
}

int main(void) {
    s2a_duel_cfg c;
    s2a_duel_cfg_default(&c);
    CHECK(c.hp == 12 && c.dmg_light == 2 && c.dmg_guarded == 0 && c.round_ms == 90000 && c.wins_needed == 2 &&
          c.max_rounds == 5 && c.countdown_ms == 3000, "默认规则数字");

    s2a_duel d;
    start_fight(&d);
    CHECK(d.phase == S2A_DUEL_FIGHT && d.round_no == 1 && d.hp[0] == 12 && d.hp[1] == 12, "倒计时后进入对战");
    // 倒计时期间的接触无效
    s2a_duel d2;
    s2a_duel_init(&d2, NULL, 8);
    s2a_duel_ready_set(&d2, 0, 1, 0);
    s2a_duel_ready_set(&d2, 1, 1, 0);
    int dmg = -1;
    CHECK(s2a_duel_contact(&d2, 0, 1, 0, 1, MS(1000), &dmg) == 0 && d2.hp[1] == 12, "倒计时期间攻击无效");

    // 普通命中扣 2，盾 0，去重 10 次只算一次
    CHECK(s2a_duel_contact(&d, 0, 1, 0, 10, MS(4000), &dmg) == 1 && dmg == 2 && d.hp[1] == 10, "普通命中 2 点");
    for (int i = 0; i < 10; i++) CHECK(s2a_duel_contact(&d, 0, 1, 0, 10, MS(4001), &dmg) == 0, "同一实例重复 10 次忽略");
    CHECK(d.hp[1] == 10, "重复不扣血");
    CHECK(s2a_duel_contact(&d, 0, 1, 1, 11, MS(4002), &dmg) == 1 && dmg == 0 && d.hp[1] == 10, "举盾格挡 0 点");
    CHECK(s2a_duel_contact(&d, 0, 0, 0, 12, MS(4003), &dmg) == 0, "自伤忽略");
    CHECK(s2a_duel_contact(&d, 0, 1, 0, 13, MS(93001), &dmg) == 0, "超时后的接触无效");

    // 同 tick 双杀：先两次接触都生效，再由 tick 判平
    start_fight(&d);
    d.hp[0] = d.hp[1] = 2;
    CHECK(s2a_duel_contact(&d, 0, 1, 0, 20, MS(4000), &dmg) == 1, "双杀第一击");
    CHECK(s2a_duel_contact(&d, 1, 0, 0, 21, MS(4001), &dmg) == 1, "双杀第二击");
    CHECK(d.hp[0] == 0 && d.hp[1] == 0, "双方同时 0 血");
    s2a_duel_tick(&d, MS(4002));
    CHECK(d.phase == S2A_DUEL_ROUND_END && d.round_result == 3 && d.wins[0] == 0 && d.wins[1] == 0, "同 tick 双杀平局");

    // 三局两胜
    start_fight(&d);
    d.hp[1] = 2;
    s2a_duel_contact(&d, 0, 1, 0, 30, MS(4000), &dmg);
    s2a_duel_tick(&d, MS(4001));
    CHECK(d.phase == S2A_DUEL_ROUND_END && d.round_result == 1 && d.wins[0] == 1, "第一局玩家0胜");
    s2a_duel_tick(&d, MS(4001) + MS(1500) + MS(1));
    CHECK(d.phase == S2A_DUEL_COUNTDOWN && d.round_no == 2 && d.hp[0] == 12 && d.hp[1] == 12, "间隔后进入第二局倒计时");
    s2a_duel_tick(&d, MS(4001) + MS(1500) + MS(3001));
    CHECK(d.phase == S2A_DUEL_FIGHT && d.round_no == 2, "第二局开始");
    d.hp[1] = 2;
    s2a_duel_contact(&d, 0, 1, 0, 31, MS(10000), &dmg);
    s2a_duel_tick(&d, MS(10001));
    CHECK(d.phase == S2A_DUEL_MATCH_END && d.match_result == 1 && d.wins[0] == 2, "先赢 2 局结束比赛");

    // 超时：余血高者胜；同血平；五局限
    start_fight(&d);
    d.hp[0] = 8; d.hp[1] = 6;
    s2a_duel_tick(&d, MS(3000 + 90000));
    CHECK(d.phase == S2A_DUEL_ROUND_END && d.round_result == 1, "超时余血高者胜");
    start_fight(&d);
    s2a_duel_tick(&d, MS(3000 + 90000));
    CHECK(d.phase == S2A_DUEL_ROUND_END && d.round_result == 3, "超时同血平局");
    start_fight(&d);
    d.round_no = 5;
    d.hp[1] = 2;
    s2a_duel_contact(&d, 0, 1, 0, 40, MS(4000), &dmg);
    s2a_duel_tick(&d, MS(4001));
    CHECK(d.phase == S2A_DUEL_MATCH_END, "第 5 局结束比赛");

    // 失联：暂停计时，10 s 内恢复继续；超过 10 s 中止
    start_fight(&d);
    s2a_duel_contact(&d, 0, 1, 0, 50, MS(10000), &dmg);
    s2a_duel_disconnect(&d, 1, MS(10000));
    CHECK(s2a_duel_paused_ms(&d, MS(15000)) == 5000, "失联暂停计时");
    CHECK(s2a_duel_contact(&d, 0, 1, 0, 51, MS(11000), &dmg) == 0, "暂停期间接触无效");
    s2a_duel_reconnect(&d, 1, MS(15000));
    CHECK(!d.paused && s2a_duel_fight_elapsed_ms(&d, MS(15000)) == 7000, "恢复后扣除暂停时间");
    s2a_duel_contact(&d, 0, 1, 0, 52, MS(15001), &dmg);
    CHECK(d.hp[1] == 8, "恢复后可继续命中");
    s2a_duel_disconnect(&d, 0, MS(20000));
    s2a_duel_tick(&d, MS(30000));
    CHECK(d.phase == S2A_DUEL_ABORTED && d.aborted_reason == 1, "失联超过 10 s 中止");
    s2a_duel_abort(&d, MS(30001), 2);
    CHECK(d.phase == S2A_DUEL_ABORTED && d.aborted_reason == 2, "主动中止");

    // 准备撤销
    s2a_duel_init(&d, NULL, 9);
    s2a_duel_ready_set(&d, 0, 1, 0);
    s2a_duel_ready_set(&d, 0, 0, 1);
    s2a_duel_ready_set(&d, 1, 1, 2);
    CHECK(d.phase == S2A_DUEL_LOBBY, "未双方就绪不倒计时");

    CHECK(s2a_duel_wire_phase(S2A_DUEL_FIGHT) == 3 && s2a_duel_wire_phase(S2A_DUEL_ROUND_END) == 5 &&
          s2a_duel_wire_phase(S2A_DUEL_MATCH_END) == 6, "线格式阶段映射");
    if (fails) { printf("✗ t_s2a_coop_duel：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_duel\n");
    return 0;
}
