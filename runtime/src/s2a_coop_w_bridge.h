// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W 线事件桥（离线可测，不触碰游戏内存）：
//   发送侧：把本机采集到的开关 / 命中开关 / 过场 / 宝箱关闭 / 传送乘坐 / 树 / 树受击 / 火 / 掉落 / 共享背包
//           按区域代次去重后，用既有线格式校验 + 编码，再交给发送回调（适配层把回调接到 s2a_coop_net_send_event）。
//   落地侧：把 s2a_coop_events_apply 汇聚的纯状态（GONE 墓碑、W6 进度键、共享背包槽）按增量取出，
//           供适配层读取落地；代次变化从头计。
#ifndef S2A_COOP_W_BRIDGE_H
#define S2A_COOP_W_BRIDGE_H

#include <stddef.h>
#include <stdint.h>

#include "s2a_coop_events_apply.h"
#include "s2a_coop_inv.h"
#include "s2a_coop_obj_events.h"
#include "s2a_coop_progev.h"

typedef int (*s2a_coop_w_send_fn)(uint16_t type, const uint8_t *data, int len);

#define S2A_COOP_W_SW_MAX 32
#define S2A_COOP_W_STORY_MAX 8
#define S2A_COOP_W_CHEST_MAX 16
#define S2A_COOP_W_DROP_MAX 32

typedef struct {
    uint32_t hash, area;
    uint8_t on;
} s2a_coop_w_pair;

typedef struct {
    uint32_t gen;
    int ready;
    s2a_coop_w_pair sw[S2A_COOP_W_SW_MAX];
    int sw_n;
    s2a_coop_w_pair swh[S2A_COOP_W_SW_MAX];
    int swh_n;
    s2a_coop_w_pair fire[S2A_COOP_W_SW_MAX];
    int fire_n;
    uint32_t tree[S2A_COOP_W_SW_MAX];
    int tree_n;
    s2a_coop_w_pair chest[S2A_COOP_W_CHEST_MAX];
    int chest_n;
    uint32_t drop[S2A_COOP_W_DROP_MAX];
    int drop_n, drop_next;
    char story[S2A_COOP_W_STORY_MAX][96];
    int story_n, story_next;
    uint32_t sent, suppressed, failed;
} s2a_coop_w_sender;

void s2a_coop_w_sender_init(s2a_coop_w_sender *s, uint32_t gen);
void s2a_coop_w_sender_generation(s2a_coop_w_sender *s, uint32_t gen);

int s2a_coop_w_send_switch(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, uint32_t hash, uint32_t area, int on);
int s2a_coop_w_send_switch_hit(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, uint32_t hash, uint32_t area, int on);
int s2a_coop_w_send_story(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, const char *flow, const char *entry,
                          const float pos[3], uint32_t area);

// B4 共享过场：先发起始矩阵（STORYREQ 51，对端起同一段过场时用它对齐镜头/站位），
// 收到 EV_STORY 并处理后回「已启动/未启动」（STORY_ACK 13，参考 story.inc story_ack）。
int s2a_coop_w_send_story_req(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, const char *flow, const float m[12]);
int s2a_coop_w_send_story_ack(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, const char *flow, const char *entry,
                              int started);
int s2a_coop_w_send_chest_shut(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, uint32_t hash, uint32_t area,
                               const float pos[3], uint32_t flags);
int s2a_coop_w_send_gate_ride(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, const float pos[3], const char *event);
int s2a_coop_w_send_gate_leave(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, uint32_t area, const char *name);
int s2a_coop_w_send_tree(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, uint32_t hash, uint32_t area,
                         const float dir[3], int instant);
int s2a_coop_w_send_tree_hit(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, uint32_t hash, uint32_t area, int32_t life,
                             const float from[2]);
int s2a_coop_w_send_fire(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, uint32_t hash, uint32_t area,
                         const float pos[3], int on, uint8_t flags);
int s2a_coop_w_send_drop(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, const s2a_coop_drop *d);
int s2a_coop_w_send_drop_gone(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, uint32_t id, uint8_t reason);
int s2a_coop_w_send_sharedinv(s2a_coop_w_sender *s, s2a_coop_w_send_fn send, const s2a_coop_sharedinv *e);

// 落地读取：增量取出 apply 状态里新增的条目。
typedef struct {
    uint32_t gen;
    int ready;
    int gone_seen, prog_seen;
    s2a_coop_inv_slot inv_seen[64];
    int inv_seen_n;
    int have_inv_seen;
} s2a_coop_w_land;

void s2a_coop_w_land_init(s2a_coop_w_land *l, uint32_t gen);
void s2a_coop_w_land_generation(s2a_coop_w_land *l, uint32_t gen);
// 取出新增 GONE 墓碑（按 apply 表顺序，最多 cap 条，未取完的下次继续）；返回条数。
int s2a_coop_w_land_take_gone(s2a_coop_w_land *l, const s2a_coop_events_apply *a, s2a_coop_gone *out, int cap);
// 取出新增 W6 进度键（最多 cap 条）；返回条数。
int s2a_coop_w_land_take_prog(s2a_coop_w_land *l, const s2a_coop_events_apply *a, char keys[][S2A_COOP_PROG_KEY], int cap);
// 共享背包槽有变化时拷贝当前槽位并返回 1，否则 0。
int s2a_coop_w_land_sync_inv(s2a_coop_w_land *l, const s2a_coop_events_apply *a, s2a_coop_inv_slot *out, int cap,
                             int *n_out);

#endif
