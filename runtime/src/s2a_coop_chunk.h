// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// co-op 传输层分片（协议 115 的 SWCK；参考 SavageWind-Coop runtime/coop_net.c CoopFragHdr / coop_sendto_chunked / handle_frag_chunk）：
//   - 大于 1160 B 的主体拆成两片：前半 ceil(n/2)，后半 floor(n/2)；每片独立带 8 字节 SipHash tag；
//   - 头部 16 B：magic "SWCK"、version 129、part_idx、part_cnt=2、pad=0、msg_id、total_len、chunk_len；
//   - 接收按 (ip, port, msg_id, total_len) 匹配 8 个重组槽，优先空槽、否则最旧槽；重复片按掩码去重；
//   - 未拼齐的重组槽超过 2 秒未完成即作废（限制寿命，防止半包长期占槽/跨会话拼错）；
//   - 拼回后若主体本身又是 SWCK 则丢弃（禁止嵌套）；总长上限 1464 B。
#ifndef S2A_COOP_CHUNK_H
#define S2A_COOP_CHUNK_H

#include <stddef.h>
#include <stdint.h>
#include "s2a_coop_proto.h"

#define S2A_COOP_CHUNK_MAGIC 0x4b435753u   // "SWCK"（小端）
#define S2A_COOP_CHUNK_HDR 16u
#define S2A_COOP_CHUNK_TAG 8u
#define S2A_COOP_CHUNK_PAYLOAD 1160u
#define S2A_COOP_CHUNK_MAX 1464u
#define S2A_COOP_CHUNK_SLOTS 8u
#define S2A_COOP_CHUNK_TTL_NS 2000000000ull

// 生成第 part 片（0/1）的完整数据报（16 B 头 + 片数据 + 8 B tag）；返回长度（失败 0）。
size_t s2a_coop_chunk_build(const s2a_coop_key *key, const uint8_t *body, size_t len, uint32_t msg_id,
                            int part, uint8_t *out, size_t cap);

typedef struct {
    struct {
        uint32_t ip, msg_id;
        uint16_t port, total_len;
        uint8_t mask;
        uint64_t at_ns;
        uint8_t buf[S2A_COOP_CHUNK_MAX];
    } slot[S2A_COOP_CHUNK_SLOTS];
} s2a_coop_chunk_rx;

void s2a_coop_chunk_rx_reset(s2a_coop_chunk_rx *rx);

// 喂一个数据报（已含 tag）。返回：
//   0 = 不是合法 SWCK（调用方按普通报文处理）
//   1 = 是 SWCK，但尚未拼齐（或重复/被丢弃）
//   2 = 拼齐，out_body/out_len 填重组后的主体（不再嵌套 SWCK）
int s2a_coop_chunk_feed(s2a_coop_chunk_rx *rx, const s2a_coop_key *key, const uint8_t *datagram, size_t len,
                        uint32_t ip, uint16_t port, uint64_t now_ns, uint8_t *out_body, size_t *out_len);

// N5 自动 MTU/分片切换（参考 coop_net.c mtu_want_chunk / mtu_note_rx）：
// 模式 0 关、1 强制分片、2 自动（默认）。自动：有全尺寸包进来就关分片（对端没在分片时）；
// 2.5 s 没收到全尺寸包（或中途停收）则切到 <=1200 B 分片。say 返回 0/1（一开始没收到）/2（中途停收）。
#define S2A_COOP_MTU_BIG_LEN 1464
typedef struct {
    int chunk_on, peer_chunked;
    uint64_t first_big_tx_ns, last_big_tx_ns, last_big_rx_ns, big_stall_ns;
} s2a_coop_mtu;

void s2a_coop_mtu_init(s2a_coop_mtu *m);
void s2a_coop_mtu_rx(s2a_coop_mtu *m, int len, int was_chunk, uint64_t now_ns);
int s2a_coop_mtu_want(s2a_coop_mtu *m, int body_len, int mode, uint64_t now_ns, int *say);

#endif
