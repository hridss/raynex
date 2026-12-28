// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D2 独立决斗应用帧编解码（docs 09 D2，固定头 40 B，magic "RXD1"，版本 1；小端、紧密字节拼接、无宿主对齐）。
// 与 SW129 无关：magic 不是 SWCO/SWCN/SWCV/SWCA/SWCK/SWCB/SWCE/SWCD，禁止向普通 SW129 房间发送。
#ifndef S2A_COOP_DUEL_PROTO_H
#define S2A_COOP_DUEL_PROTO_H

#include <stddef.h>
#include <stdint.h>

#define S2A_DUEL_MAGIC 0x31445852u   // "RXD1"（小端字节 R X D 1）
#define S2A_DUEL_VERSION 1u
#define S2A_DUEL_HDR_SIZE 40u
#define S2A_DUEL_MAX_PAYLOAD 66u
#define S2A_DUEL_MAX_FRAME (S2A_DUEL_HDR_SIZE + S2A_DUEL_MAX_PAYLOAD)

enum {
    S2A_DUEL_MSG_HELLO = 1,
    S2A_DUEL_MSG_RULES = 2,
    S2A_DUEL_MSG_READY = 3,
    S2A_DUEL_MSG_START = 4,
    S2A_DUEL_MSG_POSE = 5,
    S2A_DUEL_MSG_CONTACT = 6,
    S2A_DUEL_MSG_SCORE = 7,
    S2A_DUEL_MSG_END = 8,
    S2A_DUEL_MSG_ACK = 9,
    S2A_DUEL_MSG_RESYNC = 10,
    S2A_DUEL_MSG_ABORT = 11,
    S2A_DUEL_MSG_CLOCK = 12
};

// 阶段 0–6：大厅、准备、倒计时、比赛、暂停、结算、结束
// 原因 0–6：正常、超时、离房、切区、装备改变、失联、外部事件
// POSE 位 0/1/2：刀有效、举盾、破盾；动作 0/1：非挥击、普通挥击
// CONTACT 判定 0/1/2：落空、格挡、命中；END 胜者 0/1/2：主、客、平
#define S2A_DUEL_HELLO_CAP_TRAJ 1u
#define S2A_DUEL_HELLO_CAP_RELIABLE 2u

typedef struct {
    uint64_t room_gen, match_id;
    uint16_t round_no;
    uint8_t seat, type;       // seat 0 主 / 1 客
    uint32_t seq, tick, revision;
} s2a_duel_hdr;

// 所有类型的负载字段并集（按 type 取用其中的子集）。
typedef struct {
    // HELLO
    uint8_t hello_min, hello_max;
    uint16_t caps;
    uint32_t manifest;
    // RULES（rules_gen 同时用于 READY）
    uint32_t rules_gen, area;
    uint16_t venue, equip_set, hp, dmg, time_limit_s;
    uint8_t countdown_s, wins_needed, max_rounds, tick_hz;
    uint16_t window_ms;
    // READY
    uint32_t ready_gen;
    uint8_t ready;
    // START
    uint32_t start_tick, deadline_tick;
    float spawn[2][3];
    // POSE
    uint32_t sample_seq, ext_instance;
    uint16_t anim, flags;
    float foot[3], root[3], tip[3], facing[3];
    // CONTACT
    uint32_t verdict_id, instance;
    uint8_t attacker, target, verdict;
    uint16_t hp_before, hp_after;
    // SCORE（hp_now / wins 也用于 END）
    uint16_t hp_now[2];
    uint8_t wins[2], phase;
    uint32_t remain_tick;
    // END / ABORT
    uint32_t result_id;
    uint8_t winner, reason;
    uint8_t abort_scope;
    uint32_t known_rev;
    // ACK
    uint8_t ack_type;
    uint32_t ack_seq, applied_rev;
    // RESYNC
    uint32_t last_rev, resync_result_id;
    // CLOCK
    uint32_t clock_req;
    uint64_t t1, t2, t3;
} s2a_duel_msg;

typedef struct {
    s2a_duel_hdr h;
    uint8_t payload[S2A_DUEL_MAX_PAYLOAD];
    uint16_t payload_len;
} s2a_duel_frame;

uint8_t s2a_coop_duel_payload_size(uint8_t type);   // 未知类型 0
// 打包：返回完整帧长度（40+负载），失败 0。会强制填 magic/version/payload_len 和保留字节 0。
int s2a_coop_duel_pack(uint8_t type, const s2a_duel_hdr *h, const s2a_duel_msg *m, uint8_t *out, size_t cap);
// 解包 + 校验（长度、magic/版本/类型、保留字节 0、枚举范围、f32 有限、生命/胜局范围）：1 合法，0 拒绝。
int s2a_coop_duel_unpack(const uint8_t *buf, size_t len, s2a_duel_frame *out, s2a_duel_msg *m);
// HELLO 版本/能力协商：返回共同最高版本（0 无交集或能力不全）。
int s2a_coop_duel_hello_common(uint8_t min_a, uint8_t max_a, uint16_t caps_a, uint8_t min_b, uint8_t max_b,
                               uint16_t caps_b);
// ACK 只允许确认 START(4)、SCORE(7)、END(8)。
int s2a_coop_duel_ack_allowed(uint8_t acked_type);

#endif
