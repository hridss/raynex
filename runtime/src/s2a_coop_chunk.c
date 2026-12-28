// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// SWCK 两片分片与重组（参考 runtime/coop_net.c coop_sendto_chunked / handle_frag_chunk）。
#include "s2a_coop_chunk.h"

#include <string.h>

static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

size_t s2a_coop_chunk_build(const s2a_coop_key *key, const uint8_t *body, size_t len, uint32_t msg_id,
                            int part, uint8_t *out, size_t cap) {
    if (!key || !body || !out || len == 0 || len > S2A_COOP_CHUNK_MAX || part < 0 || part > 1) return 0;
    size_t half = (len + 1) / 2, off = part ? half : 0, clen = part ? len - half : half;
    if (clen > S2A_COOP_CHUNK_PAYLOAD) return 0;
    size_t need = S2A_COOP_CHUNK_HDR + clen + S2A_COOP_CHUNK_TAG;
    if (cap < need) return 0;
    put32(out + 0, S2A_COOP_CHUNK_MAGIC);
    out[4] = (uint8_t)S2A_COOP_VERSION;
    out[5] = (uint8_t)part;
    out[6] = 2;
    out[7] = 0;
    put32(out + 8, msg_id);
    put16(out + 12, (uint16_t)len);
    put16(out + 14, (uint16_t)clen);
    memcpy(out + S2A_COOP_CHUNK_HDR, body + off, clen);
    uint64_t tag = s2a_coop_siphash24(key->k0, key->k1, out, S2A_COOP_CHUNK_HDR + clen);
    for (int i = 0; i < 8; i++) out[S2A_COOP_CHUNK_HDR + clen + (size_t)i] = (uint8_t)(tag >> (8 * i));
    return need;
}

void s2a_coop_chunk_rx_reset(s2a_coop_chunk_rx *rx) {
    if (rx) memset(rx, 0, sizeof *rx);
}

static uint64_t tag_of(const uint8_t *p) {
    uint64_t v = 0;
    for (int i = 7; i >= 0; i--) v = v << 8 | p[i];
    return v;
}

int s2a_coop_chunk_feed(s2a_coop_chunk_rx *rx, const s2a_coop_key *key, const uint8_t *datagram, size_t len,
                        uint32_t ip, uint16_t port, uint64_t now_ns, uint8_t *out_body, size_t *out_len) {
    if (!rx || !key || !datagram || len < S2A_COOP_CHUNK_HDR + S2A_COOP_CHUNK_TAG) return 0;
    if (get32(datagram) != S2A_COOP_CHUNK_MAGIC) return 0;
    if (datagram[4] != S2A_COOP_VERSION) return 1;
    size_t body_n = len - S2A_COOP_CHUNK_TAG;
    if (tag_of(datagram + body_n) != s2a_coop_siphash24(key->k0, key->k1, datagram, body_n)) return 1;
    uint8_t part = datagram[5], cnt = datagram[6], pad = datagram[7];
    uint32_t msg_id = get32(datagram + 8);
    uint16_t total = get16(datagram + 12), clen = get16(datagram + 14);
    if (pad || cnt != 2 || part >= 2 || total == 0 || total > S2A_COOP_CHUNK_MAX) return 1;
    if ((size_t)clen != body_n - S2A_COOP_CHUNK_HDR) return 1;
    size_t half = ((size_t)total + 1) / 2;
    size_t expect = part ? (size_t)total - half : half;
    if ((size_t)clen != expect) return 1;
    int k = -1, free_i = -1, oldest = 0;
    for (unsigned i = 0; i < S2A_COOP_CHUNK_SLOTS; i++) {
        if (rx->slot[i].mask && now_ns > rx->slot[i].at_ns && now_ns - rx->slot[i].at_ns > S2A_COOP_CHUNK_TTL_NS) {
            rx->slot[i].mask = 0;
            rx->slot[i].at_ns = 0;
        }
        if (rx->slot[i].mask && rx->slot[i].ip == ip && rx->slot[i].port == port &&
            rx->slot[i].msg_id == msg_id && rx->slot[i].total_len == total) { k = (int)i; break; }
        if (!rx->slot[i].mask && free_i < 0) free_i = (int)i;
        if (rx->slot[i].at_ns < rx->slot[oldest].at_ns) oldest = (int)i;
    }
    if (k < 0) {
        k = free_i >= 0 ? free_i : oldest;
        memset(&rx->slot[k], 0, sizeof rx->slot[k]);
        rx->slot[k].ip = ip, rx->slot[k].port = port;
        rx->slot[k].msg_id = msg_id, rx->slot[k].total_len = total;
    }
    rx->slot[k].at_ns = now_ns;
    size_t off = part ? half : 0;
    memcpy(rx->slot[k].buf + off, datagram + S2A_COOP_CHUNK_HDR, clen);
    rx->slot[k].mask |= (uint8_t)(1u << part);
    if (rx->slot[k].mask == 3u) {
        size_t n = rx->slot[k].total_len;
        uint32_t inner = n >= 4 ? get32(rx->slot[k].buf) : 0;
        if (inner != S2A_COOP_CHUNK_MAGIC) {
            if (out_body) memcpy(out_body, rx->slot[k].buf, n);
            if (out_len) *out_len = n;
        }
        rx->slot[k].mask = 0;
        rx->slot[k].at_ns = 0;
        if (inner != S2A_COOP_CHUNK_MAGIC) return 2;
    }
    return 1;
}

void s2a_coop_mtu_init(s2a_coop_mtu *m) { if (m) memset(m, 0, sizeof *m); }

void s2a_coop_mtu_rx(s2a_coop_mtu *m, int len, int was_chunk, uint64_t now_ns) {
    if (!m) return;
    if (was_chunk) {
        m->peer_chunked = 1;
        m->chunk_on = 1;
        m->big_stall_ns = 0;
    } else if (len >= S2A_COOP_MTU_BIG_LEN) {
        m->last_big_rx_ns = now_ns;
        m->big_stall_ns = 0;
        if (!m->peer_chunked) m->chunk_on = 0;
    }
}

int s2a_coop_mtu_want(s2a_coop_mtu *m, int body_len, int mode, uint64_t now_ns, int *say) {
    if (say) *say = 0;
    if (!m) return 0;
    if (body_len <= (int)S2A_COOP_CHUNK_PAYLOAD) return 0;
    if (mode == 0) return 0;
    if (mode == 1) return 1;
    if (!m->first_big_tx_ns) m->first_big_tx_ns = now_ns;
    if (!m->chunk_on) {
        if (!m->last_big_rx_ns) {
            if (now_ns > m->first_big_tx_ns && now_ns - m->first_big_tx_ns > 2500000000ull) {
                m->chunk_on = 1;
                if (say) *say = 1;
            }
        } else if (now_ns > m->last_big_rx_ns && now_ns - m->last_big_rx_ns > 2500000000ull) {
            if (!m->big_stall_ns || now_ns - m->last_big_tx_ns > 1000000000ull) m->big_stall_ns = now_ns;
            if (now_ns > m->big_stall_ns && now_ns - m->big_stall_ns > 2500000000ull) {
                m->chunk_on = 1;
                if (say) *say = 2;
            }
        } else {
            m->big_stall_ns = 0;
        }
    }
    m->last_big_tx_ns = now_ns;
    return m->chunk_on;
}
