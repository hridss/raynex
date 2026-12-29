// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W2/W7 接收事件的离线状态汇聚：把网络层已校验的 GONE / ENEMY_WEAPON / ENEMY_WEAPON_REST / REVIVE
// 应用到纯状态模型（墓碑、敌人武器槽、倒地倒计时），供后续游戏适配层读取；不触碰游戏内存。
#ifndef S2A_COOP_EVENTS_APPLY_H
#define S2A_COOP_EVENTS_APPLY_H

#include <stddef.h>
#include <stdint.h>

#include "s2a_coop_fx_state.h"
#include "s2a_coop_inv.h"
#include "s2a_coop_prog_state.h"
#include "s2a_coop_revive_state.h"
#include "s2a_coop_worldev.h"

typedef struct {
    uint32_t gen;
    s2a_coop_gone_set gone;
    s2a_coop_weapon_state weapons;
    s2a_coop_down down;
    s2a_coop_prog_state prog;
    s2a_coop_fx_state fx;
    s2a_coop_inv_slot inv[64];
    int inv_n;
    // W3 落地状态：树受击剩余生命、地面掉落
    struct {
        uint32_t hash;
        int32_t life;
    } trees[16];
    int tree_n;
    struct {
        uint32_t id, area;
        float pos[3];
        char name[48];
    } drops[32];
    int drop_n, drop_next;
    // B1 投放物：对端松手（release）与碎掉（gone），按 hash 记最后一次状态，适配层据此放/删本地副本。
    struct {
        uint32_t hash;
        uint16_t gen;
        uint8_t kind;        // S2A_COOP_OBJ_RELEASE / S2A_COOP_OBJ_GONE
        uint8_t far_break;   // pad==1：大世界物件的破坏（对端加载该物件时要按它恢复已破坏状态）
        float pos[3], rot[4], vel[3];
    } objs[16];
    int obj_n, obj_next;
    uint32_t tree_hit_events, drop_events, obj_events;
    uint32_t applied, rejected;
    uint16_t last_type;
} s2a_coop_events_apply;

void s2a_coop_events_apply_init(s2a_coop_events_apply *a, int players, uint32_t gen);
void s2a_coop_events_apply_generation(s2a_coop_events_apply *a, uint32_t gen);
// 应用一条已通过线路校验的事件；from 为发送席位（REVIVE 用）。返回 1 已应用，0 忽略。
int s2a_coop_events_apply_event(s2a_coop_events_apply *a, uint16_t type, const uint8_t *data, size_t len, uint8_t from,
                                uint64_t now_ms);
// 每帧推进容器的倒计时；返回本次死亡人数。
int s2a_coop_events_apply_frame(s2a_coop_events_apply *a, uint64_t now_ms);

#endif
