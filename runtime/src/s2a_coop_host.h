// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// N4 Raynex 开房（纯会话状态机，参考 SW129 访客握手语义）：最多 8 人（房主 0 + 访客 1..7）。
// 未编号的 SW129 访客回传挑战后预留编号，回显房主会话后才上线。Raynex 访客直接回显自己的会话。
// 两条路径都验证地址、会话和挑战，超时（默认 5 s 无状态）回收。
#ifndef S2A_COOP_HOST_H
#define S2A_COOP_HOST_H

#include <stdint.h>

#define S2A_COOP_HOST_MAX_PLAYERS 8
#define S2A_COOP_HOST_TIMEOUT_NS 5000000000ull

typedef struct {
    int used;
    uint32_t ip;
    uint16_t port;
    uint8_t id;                 // 已确认的编号 1..7
    uint8_t pending_id;         // 已回传挑战但尚未回显房主会话，只收房主状态
    uint8_t unnumbered;         // 发挑战时就区分未编号的 SW129 和已有初始编号的 Raynex
    uint64_t session, echo, cookie;   // echo 是待核对的房主会话，SW129 发出分配后才设置
    uint64_t returned_cookie;   // 访客上次回传的已知挑战，只供握手超时回收时记录
    uint64_t last_ns;
} s2a_coop_host_peer;

// 最近 8 次过期握手只供原未编号访客重领挑战，不占席位，不能确认。
typedef struct {
    uint32_t ip;
    uint16_t port;
    uint64_t session, issued, returned;
} s2a_coop_host_expired;

typedef struct {
    uint64_t host_session;
    uint64_t cookie_seq;
    s2a_coop_host_peer peers[S2A_COOP_HOST_MAX_PLAYERS];
    s2a_coop_host_expired expired[S2A_COOP_HOST_MAX_PLAYERS];
    unsigned expired_next;
} s2a_coop_host;

typedef struct {
    int status;                 // 0 忽略 / 1 发挑战 / 2 已确认 / 3 已预留，等待回显
    uint8_t id;                 // 分配给访客的 id（1..7）
    uint64_t cookie;            // 挑战 cookie（status=1 时给访客）
} s2a_coop_host_reply;

void s2a_coop_host_init(s2a_coop_host *h, uint64_t host_session);
// 处理一个访客 state。origin 和会话字段来自包，now_ns 为单调时间。
// status=3 后按 pending_id 单发 SWCO，发送成功时把该包的 session 记入对应 peer.echo。
s2a_coop_host_reply s2a_coop_host_rx_state(s2a_coop_host *h, uint32_t ip, uint16_t port, uint64_t guest_session,
                                            uint64_t guest_echo, uint64_t cookie, uint32_t origin, uint64_t now_ns);
// 已确认访客后续包（state/SWCA/SWCE/SWCB/SWCV）校验：session 与 echo 必须匹配已分配会话。
int s2a_coop_host_check_peer(const s2a_coop_host *h, uint32_t ip, uint16_t port, uint64_t session, uint64_t echo,
                             uint64_t now_ns, uint8_t *id_out);
// 回收超时会话（now_ns - last_ns > timeout_ns）；返回回收数量。
int s2a_coop_host_expire(s2a_coop_host *h, uint64_t now_ns, uint64_t timeout_ns);
int s2a_coop_host_count(const s2a_coop_host *h);

#endif
