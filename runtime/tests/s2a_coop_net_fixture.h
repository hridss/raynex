// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
// 只替换套接字与单调时钟。由 recv_state 收包，保存每份出站数据报及其实际目的地址。
#include <netinet/in.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>

#define REQUIRE(expr) do { if (!(expr)) { fprintf(stderr, "%s:%d %s\n", __FILE__, __LINE__, #expr); exit(1); } } while (0)

typedef struct {
    uint8_t data[1600];
    size_t len;
    struct sockaddr_in addr;
} test_datagram;

static test_datagram incoming, outgoing[128];
static int sent_count;
static uint64_t test_ns = 10000000000ull;

static int test_clock(clockid_t id, struct timespec *ts) {
    (void)id;
    ts->tv_sec = test_ns / 1000000000ull;
    ts->tv_nsec = test_ns % 1000000000ull;
    return 0;
}

static ssize_t test_recv(int fd, void *buf, size_t cap, int flags, struct sockaddr *from, socklen_t *len) {
    (void)fd;
    (void)flags;
    if (!incoming.len) return -1;
    size_t n = incoming.len;
    REQUIRE(n <= cap && *len >= sizeof incoming.addr);
    memcpy(buf, incoming.data, n);
    memcpy(from, &incoming.addr, sizeof incoming.addr);
    incoming.len = 0;
    return (ssize_t)n;
}

static ssize_t test_send(int fd, const void *buf, size_t n, int flags, const struct sockaddr *to, socklen_t len) {
    (void)fd;
    (void)flags;
    REQUIRE(sent_count < (int)(sizeof outgoing / sizeof outgoing[0]));
    test_datagram *out = &outgoing[sent_count++];
    REQUIRE(n && n <= sizeof out->data && len == sizeof out->addr);
    memcpy(out->data, buf, n);
    memcpy(&out->addr, to, len);
    out->len = n;
    return (ssize_t)n;
}

#define recvfrom test_recv
#define sendto test_send
#define clock_gettime test_clock
#include "../src/s2a_coop_net.c"
#undef clock_gettime
#undef sendto
#undef recvfrom

static void deliver(struct sockaddr_in from, size_t len) {
    REQUIRE(len && len <= sizeof incoming.data);
    incoming.addr = from;
    incoming.len = len;
    recv_state();
    REQUIRE(!incoming.len);
}

static inline void deliver_enemy(struct sockaddr_in from, const s2a_coop_enemy_packet *ep) {
    size_t n = s2a_coop_enemy_pack(ep, incoming.data, sizeof incoming.data);
    REQUIRE(n == S2A_COOP_ENEMY_BODY_SIZE);
    uint64_t tag = s2a_coop_siphash24(g_key.k0, g_key.k1, incoming.data, n);
    memcpy(incoming.data + n, &tag, sizeof tag);
    deliver(from, n + sizeof tag);
}

static inline void start_host(int guests) {
    s2a_coop_net_stop();
    setenv("S2A_COOP_CHUNK", "0", 1);
    sent_count = 0;
    g_my_id = 0;
    g_host_mode = g_have_host = g_peer_session_known = 1;
    g_session = g_host_session = 100;
    s2a_coop_host_init(&g_host_sm, g_session);
    for (int i = 0; i < guests; i++) {
        g_host_sm.peers[i] = (s2a_coop_host_peer){.used = 1, .id = i + 1, .ip = htonl(INADDR_LOOPBACK),
            .port = 11000 + i, .session = 200 + i, .echo = g_session, .last_ns = test_ns};
        g_ev_peer_session[i + 1] = 200 + i;
    }
    g_peer = peer_addr_of(&g_host_sm.peers[0]);
    g_peer_session = g_host_sm.peers[0].session;
}

static inline void send_frame(void) {
    const float pos[3] = {10, 20, 30};
    send_state(pos, 0, 0, 0, 0, 0, 0);
}
