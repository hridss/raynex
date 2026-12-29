// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// co-op 可靠事件（协议 129 的 SWCV 1024 B 数据报；参考 SavageWind-Coop runtime/coop_net.c CoopEventPacket / link_push / take_events）：
//   - 每包最多 8 条事件，每条 124 B（id u32、type u16、len u16、data[116]）；头 32 B（magic/version/count/
//     reserved/ack/pad/session/echo）；
//   - 发送队列 128 条，id 从 1 开始（回绕跳过 0）；每个发送周期重发最旧的至多 8 条，直到对端 ACK 覆盖；
//   - 接收只接纳连续的下一 id，重复/旧重发跳过，缺口等待重发；队列满时不推进该条、不 ACK；
//   - 收到非空事件后 2 秒内回 ACK（ack_until_ns），空 ACK 不续期。
#ifndef S2A_COOP_EVENT_H
#define S2A_COOP_EVENT_H

#include <stddef.h>
#include <stdint.h>
#include "s2a_coop_proto.h"

#define S2A_COOP_EVENT_MAGIC 0x56435753u   // "SWCV"（小端）
#define S2A_COOP_EVENT_DATA 116u
#define S2A_COOP_EVENTS_PER_PACKET 8u
#define S2A_COOP_EVENT_QUEUE 128u
#define S2A_COOP_EVENT_SIZE (32u + 124u * S2A_COOP_EVENTS_PER_PACKET)   // 1024
#define S2A_COOP_EVENT_WIRE (S2A_COOP_EVENT_SIZE + 8u)                 // 1032（含 tag）
#define S2A_COOP_EVENT_ACK_NS 2000000000ull

typedef struct {
    uint32_t id;
    uint16_t type, len;
    uint8_t data[S2A_COOP_EVENT_DATA];
} s2a_coop_event_item;

typedef struct {
    uint32_t magic;
    uint8_t version, count;
    uint16_t reserved;
    uint32_t ack, pad;
    uint64_t session, echo;
    s2a_coop_event_item e[S2A_COOP_EVENTS_PER_PACKET];
} s2a_coop_event_packet;

typedef struct {
    s2a_coop_event_item out[S2A_COOP_EVENT_QUEUE];   // 未确认，最旧在前
    int out_count;
    uint32_t out_next_id;
    uint32_t in_last;
    uint64_t ack_until_ns;
} s2a_coop_event_link;

size_t s2a_coop_event_build(const s2a_coop_key *key, const s2a_coop_event_packet *p, uint8_t *out);
int s2a_coop_event_parse(const s2a_coop_key *key, const uint8_t *packet, size_t len, s2a_coop_event_packet *out);

void s2a_coop_event_link_reset(s2a_coop_event_link *l);
int s2a_coop_event_push(s2a_coop_event_link *l, uint16_t type, const void *data, int len);
// 填一条待发事件包（ack = 本端 in_last，发最旧的最多 8 条）；返回 1 = 该发（有事件，或 2 秒 ACK 窗口未过）。
int s2a_coop_event_prepare(s2a_coop_event_link *l, s2a_coop_event_packet *p, uint64_t session, uint64_t echo, uint64_t now_ns);
// 先处理反向 ACK，再逐条交付连续事件。accept 同步返回 1（已保存或按协议忽略）才推进 ACK，
// 返回 0 则停在本条等待重发。item 仅在回调内有效。
typedef int (*s2a_coop_event_accept)(const s2a_coop_event_item *item, void *ctx);
int s2a_coop_event_receive(s2a_coop_event_link *l, const s2a_coop_event_packet *p, uint64_t now_ns,
                           s2a_coop_event_accept accept, void *ctx);
// 收到一条对端事件包：先按 ack 丢已确认的发送项，再按序收事件到 out（最多 cap 条）；返回新收条数。
int s2a_coop_event_take(s2a_coop_event_link *l, const s2a_coop_event_packet *p, uint64_t now_ns,
                        s2a_coop_event_item *out, int cap);

#endif
