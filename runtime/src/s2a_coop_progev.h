// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W6 进度 / 机关可靠事件（参考 SavageWind-Coop runtime/coop_net.h、coop/gate.inc、switches.inc、
// story.inc、gyro.inc、water.inc、beastwp.inc、mapmark.inc、ping.inc）：
//   GATE_RIDE 3 / GATE_LEAVE 4 / SWITCH 5 / SWITCH_HIT 6 / STORY 7 / STORY_ACK 13 / STORYREQ 51 /
//   CHEST_SHUT 23 / BEAST_ROT 12 / GYRO 15 / WATERPUZ 29 / SHRINE_RIDE 37 / SHRINE_DOOR 38 /
//   KOROK 43 / MAPMARK 34 / PING 50 / BEAST_WP 56。
// 本模块只做与参考一致的定长线格式校验 / 编解码（结构体布局即线上布局，小端）；不触碰游戏内存。
#ifndef S2A_COOP_PROGEV_H
#define S2A_COOP_PROGEV_H

#include <stddef.h>
#include <stdint.h>

#define S2A_COOP_MAX_PLAYERS 8u
#define S2A_COOP_EV_GATE_RIDE 3
#define S2A_COOP_EV_GATE_LEAVE 4
#define S2A_COOP_EV_SWITCH 5
#define S2A_COOP_EV_SWITCH_HIT 6
#define S2A_COOP_EV_STORY 7
#define S2A_COOP_EV_BEAST_ROT 12
#define S2A_COOP_EV_STORY_ACK 13
#define S2A_COOP_EV_GYRO 15
#define S2A_COOP_EV_CHEST_SHUT 23
#define S2A_COOP_EV_WATERPUZ 29
#define S2A_COOP_EV_MAPMARK 34
#define S2A_COOP_EV_SHRINE_RIDE 37
#define S2A_COOP_EV_SHRINE_DOOR 38
#define S2A_COOP_EV_KOROK 43
#define S2A_COOP_EV_PING 50
#define S2A_COOP_EV_STORYREQ 51
#define S2A_COOP_EV_BEAST_WP 56

#define S2A_COOP_SHRINE_MAX 136u
#define S2A_COOP_SHRINE_DOOR_SCENE 0xffffu
#define S2A_COOP_GYRO_DRIVING 1u
#define S2A_COOP_MAPMARK_ADD 1
#define S2A_COOP_MAPMARK_DEL 2
#define S2A_COOP_PING_ADD 1
#define S2A_COOP_PING_DEL 2
#define S2A_COOP_KOROK_APPEAR 1
#define S2A_COOP_BEAST_WP_MASK 0x1ffffu
#define S2A_COOP_WP_WHEEL 1
#define S2A_COOP_WP_WATER 2
#define S2A_COOP_WP_TIMER 3
#define S2A_COOP_WP_LIMITED 4
#define S2A_COOP_WP_TIMELAG 5
#define S2A_COOP_WP_FLAGS 3u

// 塔 / 神庙入口的过场乘坐（EvRide）：pos + 事件名（如 Demo004_0）。
typedef struct {
    float pos[3];
    char event[32];
} s2a_coop_gate_ride;
int s2a_coop_gate_ride_ok(const s2a_coop_gate_ride *e);
int s2a_coop_gate_ride_encode(const s2a_coop_gate_ride *e, uint8_t out[44]);
int s2a_coop_gate_ride_decode(const uint8_t *in, size_t len, s2a_coop_gate_ride *out);

// 一方离开神庙 / 神兽时通知仍在里面的对端（EvLeave）：area + 区域名。
typedef struct {
    uint32_t area;
    char name[64];
} s2a_coop_gate_leave;
int s2a_coop_gate_leave_ok(const s2a_coop_gate_leave *e);
int s2a_coop_gate_leave_encode(const s2a_coop_gate_leave *e, uint8_t out[68]);
int s2a_coop_gate_leave_decode(const uint8_t *in, size_t len, s2a_coop_gate_leave *out);

// 地板开关（SWITCH）/ 命中开关和火把（SWITCH_HIT）：同一 12 字节布局（EvSwitch）。
typedef struct {
    uint32_t hash, area;
    uint8_t on, pad[3];
} s2a_coop_switch;
int s2a_coop_switch_ok(const s2a_coop_switch *e);
int s2a_coop_switch_encode(const s2a_coop_switch *e, uint8_t out[12]);
int s2a_coop_switch_decode(const uint8_t *in, size_t len, s2a_coop_switch *out);

// 共享过场（EvStory 112 B）与应答（EvStoryAck 100 B）、起始矩阵（CoopStoryReq 96 B）。
typedef struct {
    char flow[48], entry[48];
    float pos[3];
    uint32_t area;
} s2a_coop_story;
typedef struct {
    char flow[48], entry[48];
    uint32_t started;
} s2a_coop_story_ack;
typedef struct {
    char flow[48];
    float m[12];   // 行主序 3x4：旋转 + 平移
} s2a_coop_story_req;
int s2a_coop_story_ok(const s2a_coop_story *e);
int s2a_coop_story_encode(const s2a_coop_story *e, uint8_t out[112]);
int s2a_coop_story_decode(const uint8_t *in, size_t len, s2a_coop_story *out);
int s2a_coop_story_ack_ok(const s2a_coop_story_ack *e);
int s2a_coop_story_ack_encode(const s2a_coop_story_ack *e, uint8_t out[100]);
int s2a_coop_story_ack_decode(const uint8_t *in, size_t len, s2a_coop_story_ack *out);
int s2a_coop_story_req_ok(const s2a_coop_story_req *e);
int s2a_coop_story_req_encode(const s2a_coop_story_req *e, uint8_t out[96]);
int s2a_coop_story_req_decode(const uint8_t *in, size_t len, s2a_coop_story_req *out);

// 神兽运动部件角度（12 B）。
typedef struct {
    uint32_t hash, area;
    float angle;
} s2a_coop_beast_rot;
int s2a_coop_beast_rot_ok(const s2a_coop_beast_rot *e);
int s2a_coop_beast_rot_encode(const s2a_coop_beast_rot *e, uint8_t out[12]);
int s2a_coop_beast_rot_decode(const uint8_t *in, size_t len, s2a_coop_beast_rot *out);

// 体感平台（CoopGyro 48 B）。
typedef struct {
    uint32_t hash, area;
    uint16_t gen;
    uint8_t flags, pad;
    float rot[9];
} s2a_coop_gyro;
int s2a_coop_gyro_ok(const s2a_coop_gyro *e);
int s2a_coop_gyro_encode(const s2a_coop_gyro *e, uint8_t out[48]);
int s2a_coop_gyro_decode(const uint8_t *in, size_t len, s2a_coop_gyro *out);

// 宝箱满包重新关上（CoopChestShut 24 B）。
typedef struct {
    uint32_t hash, area;
    float pos[3];
    uint32_t flags;
} s2a_coop_chest_shut;
int s2a_coop_chest_shut_ok(const s2a_coop_chest_shut *e);
int s2a_coop_chest_shut_encode(const s2a_coop_chest_shut *e, uint8_t out[24]);
int s2a_coop_chest_shut_decode(const uint8_t *in, size_t len, s2a_coop_chest_shut *out);

// 水轮 / 水位 / 定时开关（CoopWaterPuz 52 B）。
typedef struct {
    uint32_t hash, area;
    uint16_t gen;
    uint8_t kind, flags;
    float pos[3];
    float rot[4];
    float val[3];
} s2a_coop_waterpuz;
int s2a_coop_waterpuz_ok(const s2a_coop_waterpuz *e);
int s2a_coop_waterpuz_encode(const s2a_coop_waterpuz *e, uint8_t out[52]);
int s2a_coop_waterpuz_decode(const uint8_t *in, size_t len, s2a_coop_waterpuz *out);

// 神庙缆车（SHRINE_RIDE 16 B）与门（SHRINE_DOOR 16 B）。
typedef struct {
    uint32_t hash;
    float pos[3];
} s2a_coop_shrine_ride;
typedef struct {
    uint32_t dungeon;
    float pos[3];
} s2a_coop_shrine_door;
int s2a_coop_shrine_ride_ok(const s2a_coop_shrine_ride *e);
int s2a_coop_shrine_ride_encode(const s2a_coop_shrine_ride *e, uint8_t out[16]);
int s2a_coop_shrine_ride_decode(const uint8_t *in, size_t len, s2a_coop_shrine_ride *out);
int s2a_coop_shrine_door_ok(const s2a_coop_shrine_door *e);
int s2a_coop_shrine_door_encode(const s2a_coop_shrine_door *e, uint8_t out[16]);
int s2a_coop_shrine_door_decode(const uint8_t *in, size_t len, s2a_coop_shrine_door *out);

// 呀哈哈出现（CoopKorok 24 B）。
typedef struct {
    uint32_t hashid, area;
    float pos[3];
    uint8_t kind, pad[3];
} s2a_coop_korok;
int s2a_coop_korok_ok(const s2a_coop_korok *e);
int s2a_coop_korok_encode(const s2a_coop_korok *e, uint8_t out[24]);
int s2a_coop_korok_decode(const uint8_t *in, size_t len, s2a_coop_korok *out);

// 地图标记增删（CoopMapMark 16 B）。
typedef struct {
    uint8_t what, no, pad[2];
    float pos[3];
} s2a_coop_mapmark;
int s2a_coop_mapmark_ok(const s2a_coop_mapmark *e);
int s2a_coop_mapmark_encode(const s2a_coop_mapmark *e, uint8_t out[16]);
int s2a_coop_mapmark_decode(const uint8_t *in, size_t len, s2a_coop_mapmark *out);

// 望远镜指向标记（CoopPing 24 B）。
typedef struct {
    uint8_t what, owner;
    uint16_t id;
    uint32_t area;
    float pos[3];
    uint16_t secs;
    uint8_t pad[2];
} s2a_coop_ping;
int s2a_coop_ping_ok(const s2a_coop_ping *e);
int s2a_coop_ping_encode(const s2a_coop_ping *e, uint8_t out[24]);
int s2a_coop_ping_decode(const uint8_t *in, size_t len, s2a_coop_ping *out);

// 暗黑兽盖侬弱点（CoopBeastWp 16 B）。
typedef struct {
    uint32_t hash, active, alive;
    uint8_t eye, pad[3];
} s2a_coop_beast_wp;
int s2a_coop_beast_wp_ok(const s2a_coop_beast_wp *e);
int s2a_coop_beast_wp_encode(const s2a_coop_beast_wp *e, uint8_t out[16]);
int s2a_coop_beast_wp_decode(const uint8_t *in, size_t len, s2a_coop_beast_wp *out);


// 按事件号分发校验（负载长度与字段规则）；未知类型返回 0。
int s2a_coop_progev_check(uint16_t type, const uint8_t *in, size_t len);

#endif
