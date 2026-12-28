// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_duel_udp.h"

#include <arpa/inet.h>
#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int s2a_duel_udp_open(uint16_t port) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -1;
    struct sockaddr_in me;
    memset(&me, 0, sizeof me);
    me.sin_family = AF_INET;
    me.sin_port = htons(port);
    me.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (struct sockaddr *)&me, sizeof me)) {
        close(fd);
        return -1;
    }
    return fd;
}

int s2a_duel_udp_port(int fd, uint16_t *port) {
    struct sockaddr_in me;
    socklen_t n = sizeof me;
    if (fd < 0 || !port || getsockname(fd, (struct sockaddr *)&me, &n)) return 0;
    *port = ntohs(me.sin_port);
    return 1;
}

int s2a_duel_udp_send(int fd, const struct sockaddr_in *to, const uint8_t *frame, size_t len) {
    s2a_duel_frame fr;
    s2a_duel_msg m;
    if (fd < 0 || !to || !frame || len < S2A_DUEL_HDR_SIZE || len > S2A_DUEL_MAX_FRAME) return 0;
    if (!s2a_coop_duel_unpack(frame, len, &fr, &m)) return 0;
    return sendto(fd, frame, len, 0, (const struct sockaddr *)to, sizeof *to) == (ssize_t)len ? 1 : 0;
}

int s2a_duel_udp_recv(int fd, s2a_duel_frame *out, s2a_duel_msg *m, struct sockaddr_in *from) {
    if (fd < 0 || !out || !m) return 0;
    for (int i = 0; i < S2A_DUEL_UDP_RECV_MAX; i++) {
        uint8_t buf[S2A_DUEL_MAX_FRAME + 64];
        struct sockaddr_in src;
        socklen_t n = sizeof src;
        memset(&src, 0, sizeof src);
        ssize_t got = recvfrom(fd, buf, sizeof buf, MSG_DONTWAIT, (struct sockaddr *)&src, &n);
        if (got < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) return 0;
            return -1;
        }
        s2a_duel_frame fr;
        s2a_duel_msg msg;
        if (got >= S2A_DUEL_HDR_SIZE && (size_t)got <= S2A_DUEL_MAX_FRAME &&
            s2a_coop_duel_unpack(buf, (size_t)got, &fr, &msg)) {
            if (from) *from = src;
            *out = fr;
            *m = msg;
            return 1;
        }
    }
    return -1;
}
