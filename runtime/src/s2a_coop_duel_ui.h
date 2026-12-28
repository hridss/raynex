// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D4 决斗界面状态（docs 09「UI 显示模式、规则、设备延迟、双方准备、倒计时、剩余时间、比分、暂停原因与重连倒计时」）：
// 纯视图模型，把决斗规则状态换算成界面字段和固定中文状态文本；不碰游戏内存、不读系统时钟、不做渲染。
#ifndef S2A_COOP_DUEL_UI_H
#define S2A_COOP_DUEL_UI_H

#include <stddef.h>
#include <stdint.h>

#include "s2a_coop_duel.h"

#define S2A_DUEL_UI_MODE_DUEL 1

typedef struct {
    int mode;                 // 1 = 双人决斗
    uint32_t match_id;
    uint32_t rules_gen;       // 0 = 还没收到房规（界面显示「等待房主设置」）
    int rules_ready;
    int latency_ms;           // <0 = 未测（界面显示「未测」）
    int ready[2];             // 主 / 客
    int phase;                // 0 大厅、1 准备、2 倒计时、3 比赛、4 暂停、5 结算、6 结束
    int round_no, max_rounds, wins_needed;
    int countdown_ms;         // 倒计时剩余（毫秒，0 = 不在倒计时）
    int remain_ms;            // 本局剩余（毫秒，0 = 不在比赛）
    int score[2];             // 已胜局数：主 / 客
    int hp[2];                // 本局虚拟生命：主 / 客
    int pause_reason;         // 0 无 / 1 失联 / 2 主动暂停
    int reconnect_ms;         // 失联暂停剩余容忍时间（毫秒）
    int result;               // 0 未结束 / 1 主胜 / 2 客胜 / 3 平
    int aborted_reason;       // 0 无 / 1 失联超时 / 2 主动中止
} s2a_coop_duel_ui_state;

// 由决斗规则状态换算界面字段。now_ms 为毫秒单调时间；rules_gen 由房主 RULES 给出（0 = 未收到）。
void s2a_coop_duel_ui_from(const s2a_duel *d, uint64_t now_ms, int latency_ms, uint32_t rules_gen,
                           s2a_coop_duel_ui_state *out);

// 固定中文状态文本（多行，末尾换行）；返回写入字节数（不含结尾 NUL），截断时仍是合法 NUL 结尾。
size_t s2a_coop_duel_ui_format(const s2a_coop_duel_ui_state *s, char *out, size_t cap);

#endif
