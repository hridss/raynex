// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D3 决斗房主裁决状态机（独立于游戏/网络，纯逻辑）：规则模块 + RXD1 消息填充。
// 每个 tick 先收集所有 CONTACT 回调，再统一 apply（同 tick 双杀平局），之后由规则 tick 结算并递增修订；
// 生成 CONTACT/SCORE/END 帧内容、RESYNC 全量重发、ACK 确认（仅 START/SCORE/END）；旧局/时间窗外接触丢弃。
#ifndef S2A_COOP_DUEL_HOST_H
#define S2A_COOP_DUEL_HOST_H

#include <stdint.h>
#include "s2a_coop_duel.h"
#include "s2a_coop_duel_proto.h"

#define S2A_DUEL_HOST_PEND_MAX 16

typedef struct {
    uint32_t verdict_id, instance;
    uint8_t attacker, target, verdict;   // 0 落空 / 1 格挡 / 2 命中
    uint16_t hp_before, hp_after;
} s2a_duel_contact_result;

typedef struct {
    s2a_duel_cfg cfg;
    s2a_duel duel;
    uint32_t match_id, rules_gen, ready_gen;
    uint32_t area;
    uint16_t venue, equip_set, window_ms;
    uint32_t tick_hz;
    uint8_t seat;                 // 房主席位（通常 0）
    uint32_t start_tick, deadline_tick;
    int start_sent, start_acked;
    uint32_t next_verdict_id, result_id;
    int score_dirty, end_emitted, end_acked;
    int score_acked_rev;
    struct {
        uint8_t attacker, target, verdict;
        uint32_t instance, tick;
    } pend[S2A_DUEL_HOST_PEND_MAX];
    int pend_n;
    s2a_duel_contact_result out[S2A_DUEL_HOST_PEND_MAX];
    int out_n;
    uint16_t last_hp[2];
    uint8_t last_wins[2];
} s2a_coop_duel_host;

void s2a_coop_duel_host_init(s2a_coop_duel_host *h, const s2a_duel_cfg *cfg, uint32_t match_id, uint32_t rules_gen,
                             uint32_t area, uint16_t venue, uint16_t equip_set, uint32_t tick_hz, uint16_t window_ms,
                             uint8_t seat);
// 填充 RULES 负载（规则代/区域/场地/装备集/生命/伤害/时限/倒计时/胜局/最多局/tickHz/窗口 ms）。
void s2a_coop_duel_host_fill_rules(const s2a_coop_duel_host *h, s2a_duel_msg *m);
// 新准备代：递增 ready_gen 并填充 READY（主先公布）。返回新代号。
uint32_t s2a_coop_duel_host_announce_ready(s2a_coop_duel_host *h, s2a_duel_msg *m, uint64_t now_ms);
// 客按公布代号回应 READY：代号一致才开倒计时并生成 START 的 tick（ms→tick 换算）；返回 1 接受并写 *start_tick/*deadline_tick。
int s2a_coop_duel_host_confirm_ready(s2a_coop_duel_host *h, uint32_t ready_gen, uint64_t now_ms, uint32_t *start_tick,
                                     uint32_t *deadline_tick);
void s2a_coop_duel_host_fill_start(const s2a_coop_duel_host *h, s2a_duel_msg *m);
// 收集一次接触（verdict 0/1/2，tick 必须在 [start_tick, deadline_tick) 且处于 FIGHT）；返回 1 已入待结算队列。
int s2a_coop_duel_host_queue_contact(s2a_coop_duel_host *h, uint8_t attacker, uint8_t target, uint8_t verdict,
                                     uint32_t instance, uint32_t tick, uint64_t now_ms);
// 结算：统一应用本 tick 待处理接触 → 规则 tick → 产生 out[] 结果、修订/SCORE/END 标志。
void s2a_coop_duel_host_commit(s2a_coop_duel_host *h, uint64_t now_ms);
// 填充刚结算的第 idx 条 CONTACT；填充 SCORE / END；RESYNC 重发内容（fill 函数可与 frame pack 配合）。
void s2a_coop_duel_host_fill_contact(const s2a_coop_duel_host *h, int idx, s2a_duel_msg *m);
void s2a_coop_duel_host_fill_score(const s2a_coop_duel_host *h, s2a_duel_msg *m);
void s2a_coop_duel_host_fill_end(const s2a_coop_duel_host *h, s2a_duel_msg *m);
// 处理 ACK（仅 START/SCORE/END 有效）：返回 1 接受。
int s2a_coop_duel_host_on_ack(s2a_coop_duel_host *h, uint8_t acked_type, uint32_t seq, uint32_t applied_rev,
                              uint32_t now_ms);

#endif
