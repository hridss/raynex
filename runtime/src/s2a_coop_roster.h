// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// N4/W8 名册与席位状态（纯逻辑）：房主 0 + 访客 1..7，记录会话、区域、在世界内、倒地、位置、昵称与最后活跃时间。
// 用于多人会话的名单/超时回收/席位复用；不写游戏内存、不发包。
#ifndef S2A_COOP_ROSTER_H
#define S2A_COOP_ROSTER_H

#include <stdint.h>

#define S2A_COOP_ROSTER_MAX 8
#define S2A_COOP_ROSTER_NAME 24
#define S2A_COOP_ROSTER_TIMEOUT_NS 5000000000ull

typedef struct {
    int used;
    uint8_t id;              // 0 房主，1..7 访客
    uint64_t session;
    uint32_t area;
    int in_world;
    int downed;
    float pos[3];
    char name[S2A_COOP_ROSTER_NAME];
    uint64_t joined_ns;       // 本地入席时刻，中继复用同一房主 session 时区分已观察到的换人
    int anim;
    uint64_t last_ns;
} s2a_coop_roster_player;

typedef struct {
    uint64_t host_session;
    s2a_coop_roster_player p[S2A_COOP_ROSTER_MAX];
    int n;
} s2a_coop_roster;

void s2a_coop_roster_init(s2a_coop_roster *r, uint64_t host_session);
// 占用席位：id 0..7 且未占用；昵称截断并 NUL 结尾。返回 1 成功。
int s2a_coop_roster_join(s2a_coop_roster *r, uint8_t id, uint64_t session, const char *name, uint64_t now_ns);
int s2a_coop_roster_leave(s2a_coop_roster *r, uint8_t id);
// 更新席位状态（unknown id / 不匹配 session 返回 0）。
int s2a_coop_roster_update(s2a_coop_roster *r, uint8_t id, uint64_t session, uint32_t area, const float pos[3],
                           int in_world, int downed, uint64_t now_ns);
// 回收超时访客（房主 0 不回收）；返回回收数量。
int s2a_coop_roster_expire(s2a_coop_roster *r, uint64_t now_ns, uint64_t timeout_ns);
int s2a_coop_roster_count(const s2a_coop_roster *r);
const s2a_coop_roster_player *s2a_coop_roster_find(const s2a_coop_roster *r, uint8_t id);

#endif
