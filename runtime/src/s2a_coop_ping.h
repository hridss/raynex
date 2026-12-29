// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// B8 望远镜指点（COOP_EV_PING 50）的标记表。参考 ping.inc：
//   每人最多一处标记（新点替换旧点），按 owner+id 撤销，到 secs 秒自动消失，不写存档。
// 纯逻辑：不读游戏内存，也不画界面（世界里/地图上的图标由宿主渲染层按这张表来画）。
#ifndef S2A_COOP_PING_H
#define S2A_COOP_PING_H

#include <stdint.h>

#include "s2a_coop_progev.h"

#ifdef __cplusplus
extern "C" {
#endif

#define S2A_COOP_PING_MAX 8

typedef struct {
    int used;
    uint8_t owner, id;
    uint32_t area;
    float pos[3];
    uint64_t placed_ns;
    uint64_t until_ns;
} s2a_coop_ping_mark;

typedef struct {
    s2a_coop_ping_mark m[S2A_COOP_PING_MAX];
} s2a_coop_pings;

void s2a_coop_pings_init(s2a_coop_pings *p);
// 应用一条 PING；返回 1 有变化，0 忽略（非法 / 撤销没命中）。
int s2a_coop_pings_apply(s2a_coop_pings *p, const s2a_coop_ping *e, uint64_t now_ns);
// 丢弃到点的标记；返回删除数量。
int s2a_coop_pings_expire(s2a_coop_pings *p, uint64_t now_ns);
int s2a_coop_pings_count(const s2a_coop_pings *p);
// 第 i 个有效标记；越界返回 NULL。
const s2a_coop_ping_mark *s2a_coop_pings_at(const s2a_coop_pings *p, int i);

#ifdef __cplusplus
}
#endif

#endif
