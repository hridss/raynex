// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W6 进度 / 机关幂等键表（纯状态）：按加载代次记住已应用的业务键（gate / story / switch / chest / shrine / korok），
// 重复事件不再应用，终态不因旧包回滚；代次变化整表清空。键由调用方按事件构造，不写游戏内存。
#ifndef S2A_COOP_PROG_STATE_H
#define S2A_COOP_PROG_STATE_H

#include <stdint.h>

#define S2A_COOP_PROG_MAX 256
#define S2A_COOP_PROG_KEY 96

typedef struct {
    uint32_t gen;
    int n;
    char key[S2A_COOP_PROG_MAX][S2A_COOP_PROG_KEY];
} s2a_coop_prog_state;

void s2a_coop_prog_state_init(s2a_coop_prog_state *s, uint32_t gen);
void s2a_coop_prog_state_generation(s2a_coop_prog_state *s, uint32_t gen);
// 1 = 新记入；0 = 重复 / 空键 / 超长 / 表满。
int s2a_coop_prog_state_mark(s2a_coop_prog_state *s, const char *key);
int s2a_coop_prog_state_has(const s2a_coop_prog_state *s, const char *key);

#endif
