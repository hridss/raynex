// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// N4 Raynex 开房（纯会话状态机，参考 SW129 访客握手语义）：最多 8 人（房主 0 + 访客 1..7）。
// 新连接按 (ip,port) 建会话 → 分配 cookie 挑战 → 访客回带 cookie + echo=host_session 的状态 → 确认分配 id；
// 已确认会话校验 session/echo/cookie，超时（默认 5 s 无状态）回收；同 session 重连在超时前保留 id。
#ifndef S2A_COOP_HOST_H
#define S2A_COOP_HOST_H

#include <stdint.h>

#define S2A_COOP_HOST_MAX_PLAYERS 8
#define S2A_COOP_HOST_TIMEOUT_NS 5000000000ull

typedef struct {
    int used;
    uint32_t ip;
    uint16_t port;
    uint8_t id;                 // 1..7
    uint64_t session, echo, cookie;
    uint64_t last_ns;
} s2a_coop_host_peer;

typedef struct {
    uint64_t host_session;
    uint64_t cookie_seq;
    s2a_coop_host_peer peers[S2A_COOP_HOST_MAX_PLAYERS];
} s2a_coop_host;

typedef struct {
    int status;                 // 0 拒绝 / 1 需挑战（发 cookie）/ 2 已确认（可回 state/name）
    uint8_t id;                 // 分配给访客的 id（1..7）
    uint64_t cookie;            // 挑战 cookie（status=1 时给访客）
} s2a_coop_host_reply;

void s2a_coop_host_init(s2a_coop_host *h, uint64_t host_session);
// 处理一个访客 state。guest_session/guest_echo/cookie 来自包；now_ns 为单调时间。
s2a_coop_host_reply s2a_coop_host_rx_state(s2a_coop_host *h, uint32_t ip, uint16_t port, uint64_t guest_session,
                                            uint64_t guest_echo, uint64_t cookie, uint64_t now_ns);
// 已确认访客后续包（state/SWCA/SWCE/SWCB/SWCV）校验：session 与 echo 必须匹配已分配会话。
int s2a_coop_host_check_peer(const s2a_coop_host *h, uint32_t ip, uint16_t port, uint64_t session, uint64_t echo,
                             uint64_t now_ns, uint8_t *id_out);
// 回收超时会话（now_ns - last_ns > timeout_ns）；返回回收数量。
int s2a_coop_host_expire(s2a_coop_host *h, uint64_t now_ns, uint64_t timeout_ns);
int s2a_coop_host_count(const s2a_coop_host *h);

#endif
