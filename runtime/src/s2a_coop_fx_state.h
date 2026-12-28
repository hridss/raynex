// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W5 敌方效果状态（离线）：守护者激光/光束（BEAM 33）、雷击警告/命中共享掉落（DROPBOLT 49）、闪电（LIGHTNING 30）。
// 只保留最近状态供适配层读取；同键重复事件以最新为准，闪电按 at_ns 只应用一次。
#ifndef S2A_COOP_FX_STATE_H
#define S2A_COOP_FX_STATE_H

#include <stdint.h>

#define S2A_COOP_FX_BEAMS 16
#define S2A_COOP_FX_DROPS 16

typedef struct {
    uint32_t hash, area;
    uint8_t what, kind;
    int8_t target;
    float pos[3], aim[3], speed;
} s2a_coop_fx_beam;

typedef struct {
    uint32_t id, area;
    uint8_t what;
    float warn;
} s2a_coop_fx_drop;

typedef struct {
    uint64_t at_ns;
    uint32_t area;
    float pos[3];
} s2a_coop_fx_lightning;

typedef struct {
    s2a_coop_fx_beam beam[S2A_COOP_FX_BEAMS];
    int beam_n;
    s2a_coop_fx_drop drop[S2A_COOP_FX_DROPS];
    int drop_n;
    s2a_coop_fx_lightning lightning;
    int have_lightning;
} s2a_coop_fx_state;

void s2a_coop_fx_init(s2a_coop_fx_state *s);
// 1 应用/更新；0 非法。
int s2a_coop_fx_beam_apply(s2a_coop_fx_state *s, const s2a_coop_fx_beam *b);
int s2a_coop_fx_drop_apply(s2a_coop_fx_state *s, const s2a_coop_fx_drop *d);
// 同一 at_ns 只应用一次；1 新闪电，0 重复/非法。
int s2a_coop_fx_lightning_apply(s2a_coop_fx_state *s, const s2a_coop_fx_lightning *l);

#endif
