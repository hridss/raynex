// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D2/D4 独立决斗承载：RXD1 应用帧的本机 UDP 传输（默认端口 47001，与 SW129 的 47000 分开）。
// 只收发已通过 s2a_coop_duel_unpack 校验的帧；不解包业务、不做可靠重传（重传 / ACK 由 D3/D4 上层负责）。
#ifndef S2A_COOP_DUEL_UDP_H
#define S2A_COOP_DUEL_UDP_H

#include <stddef.h>
#include <stdint.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include "s2a_coop_duel_proto.h"

#define S2A_DUEL_UDP_PORT 47001u
#define S2A_DUEL_UDP_RECV_MAX 8   // 一次 recv 最多跳过的非法包数

// 绑定本机端口（0 = 系统分配）；返回 fd，失败 -1。
int s2a_duel_udp_open(uint16_t port);
// 取绑定端口；成功写 *port，返回 1。
int s2a_duel_udp_port(int fd, uint16_t *port);
// 发一帧：先校验 RXD1（magic/版本/长度/字段），合法才 sendto；返回 1 已发，0 拒绝。
int s2a_duel_udp_send(int fd, const struct sockaddr_in *to, const uint8_t *frame, size_t len);
// 收一帧：非阻塞；返回 1 收到合法 RXD1，0 暂无数据，-1 只收到非法包（已丢弃）。
int s2a_duel_udp_recv(int fd, s2a_duel_frame *out, s2a_duel_msg *m, struct sockaddr_in *from);

#endif
