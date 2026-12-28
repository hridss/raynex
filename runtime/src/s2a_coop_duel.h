// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D 线双人决斗纯规则（docs 09/03 D1 草案的离线可测实现）：
// 独立房间、仅近战、虚拟生命 12、标准剑 2 点、正面举盾 0 点、每局 90 秒、先赢 2 局、最多 5 局。
// 状态机：LOBBY → READY → COUNTDOWN(3 s) → FIGHT → ROUND_END → (下一局 COUNTDOWN) → MATCH_END；超时判余血高者胜、同血平；
// 同一 tick 内先收完所有 CONTACT 再由 tick 统一结算（支持同 tick 双杀平局）；同一 (match, round, attacker, target, instance)
// 只生效一次；失联暂停计时，超过 10 s 无恢复 → ABORTED。不直接对 SW129 房间发包，也不写真实存档。
#ifndef S2A_COOP_DUEL_H
#define S2A_COOP_DUEL_H

#include <stdint.h>

#define S2A_DUEL_MAX_DEDUP 64

typedef struct {
    int round_ms;           // 单局时长
    int hp;                 // 虚拟生命
    int dmg_light;          // 普通命中扣点
    int dmg_guarded;        // 举盾格挡扣点（0）
    int wins_needed;        // 先赢几局
    int max_rounds;         // 最多几局
    int countdown_ms;       // 开局倒计时
    int round_break_ms;     // 两局之间间隔
    int reconnect_grace_ms; // 失联容忍
} s2a_duel_cfg;

typedef enum {
    S2A_DUEL_LOBBY = 0,
    S2A_DUEL_READY,
    S2A_DUEL_COUNTDOWN,
    S2A_DUEL_FIGHT,
    S2A_DUEL_ROUND_END,
    S2A_DUEL_MATCH_END,
    S2A_DUEL_ABORTED
} s2a_duel_phase;

typedef struct {
    uint32_t match_id, round_no;
    uint8_t attacker, target, pad[2];
    uint32_t instance;
} s2a_duel_key;

typedef struct {
    s2a_duel_cfg cfg;
    s2a_duel_phase phase;
    uint32_t match_id, revision;
    int round_no;           // 1 起
    int hp[2], wins[2];
    int ready[2];
    int round_result;       // 0 未结算 / 1 玩家0胜 / 2 玩家1胜 / 3 平
    int match_result;       // 0 未结束 / 1 玩家0胜 / 2 玩家1胜 / 3 平
    int aborted_reason;     // 0 无 / 1 失联超时 / 2 主动中止
    uint64_t phase_ns, fight_start_ns, pause_start_ns, paused_total_ns;
    int paused;
    int disconnected[2];
    s2a_duel_key seen[S2A_DUEL_MAX_DEDUP];
    int seen_n, seen_next;
} s2a_duel;

void s2a_duel_cfg_default(s2a_duel_cfg *c);
void s2a_duel_init(s2a_duel *d, const s2a_duel_cfg *cfg, uint32_t match_id);
void s2a_duel_ready_set(s2a_duel *d, int pid, int ready, uint64_t now);
void s2a_duel_tick(s2a_duel *d, uint64_t now);
// 传入一次命中（guarded=1 表示被正面盾牌格挡）：返回 1 生效并写 *dmg_out，0 忽略（阶段/失联/去重/参数错）。
int s2a_duel_contact(s2a_duel *d, int attacker, int target, int guarded, uint32_t instance, uint64_t now,
                     int *dmg_out);
void s2a_duel_disconnect(s2a_duel *d, int pid, uint64_t now);
void s2a_duel_reconnect(s2a_duel *d, int pid, uint64_t now);
void s2a_duel_abort(s2a_duel *d, uint64_t now, int reason);
int s2a_duel_paused_ms(const s2a_duel *d, uint64_t now);
int s2a_duel_fight_elapsed_ms(const s2a_duel *d, uint64_t now);

// 规则阶段 → 线格式 SCORE.phase（docs 09 D2：0 大厅、1 准备、2 倒计时、3 比赛、4 暂停、5 结算、6 结束）
uint8_t s2a_duel_wire_phase(s2a_duel_phase p);

#endif
