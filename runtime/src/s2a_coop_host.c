// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_host.h"

#include <string.h>

void s2a_coop_host_init(s2a_coop_host *h, uint64_t host_session) {
    if (!h) return;
    memset(h, 0, sizeof *h);
    h->host_session = host_session ? host_session : 1;
    h->cookie_seq = 1;
}

static s2a_coop_host_peer *find_addr(s2a_coop_host *h, uint32_t ip, uint16_t port) {
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++) {
        s2a_coop_host_peer *p = &h->peers[i];
        if (p->used && p->id != 0 && p->ip == ip && p->port == port) return p;
    }
    return NULL;
}
static s2a_coop_host_peer *find_session(s2a_coop_host *h, uint64_t session) {
    if (!session) return NULL;
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++) {
        s2a_coop_host_peer *p = &h->peers[i];
        if (p->used && p->id != 0 && p->session == session) return p;
    }
    return NULL;
}
static uint8_t alloc_id(s2a_coop_host *h) {
    for (uint8_t id = 1; id < S2A_COOP_HOST_MAX_PLAYERS; id++) {
        int used = 0;
        for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++)
            if (h->peers[i].used && h->peers[i].id == id) used = 1;
        if (!used) return id;
    }
    return 0;
}
static s2a_coop_host_peer *alloc_slot(s2a_coop_host *h) {
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++)
        if (!h->peers[i].used) return &h->peers[i];
    return NULL;
}

s2a_coop_host_reply s2a_coop_host_rx_state(s2a_coop_host *h, uint32_t ip, uint16_t port, uint64_t guest_session,
                                           uint64_t guest_echo, uint64_t cookie, uint64_t now_ns) {
    s2a_coop_host_reply r;
    memset(&r, 0, sizeof r);
    if (!h || !guest_session) return r;
    // 已被超时回收的会话不在此处检查，由调用方按 timeout 定期 expire
    s2a_coop_host_peer *p = find_session(h, guest_session);
    if (!p) p = find_addr(h, ip, port);
    if (!p) {
        for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++) {
            s2a_coop_host_peer *q = &h->peers[i];
            if (q->used && q->id == 0 && q->ip == ip && q->port == port) { p = q; break; }
        }
    }
    if (p) {
        if (p->session && p->session != guest_session) {
            // 同地址换新 session：视为新连接，释放旧会话
            if (p->id == 0) { memset(p, 0, sizeof *p); }
            else if (p->echo && guest_echo != p->echo) { /* 仍按旧会话校验 */ }
            else if (guest_session != p->session) {
                // 旧会话已确认但地址复用且 cookie 对不上：拒绝，防止顶号
                if (cookie != p->cookie) return r;
                memset(p, 0, sizeof *p);
            }
        }
    }
    if (p && p->id != 0) {
        if (p->session != guest_session || guest_echo != h->host_session || cookie != p->cookie) return r;
        p->last_ns = now_ns;
        r.status = 2;
        r.id = p->id;
        return r;
    }
    if (!p) {
        p = alloc_slot(h);
        if (!p) return r;
        memset(p, 0, sizeof *p);
    }
    // 未确认或挑战中：校验/发放 cookie 挑战
    if (p->id == 0) {
        if (p->cookie && cookie == 0 && p->session == guest_session) {
            p->last_ns = now_ns;
            r.status = 1;
            r.cookie = p->cookie;
            return r;
        }
        if (!p->cookie || cookie != p->cookie) {
            if (cookie != 0) return r;   // 带着错误 cookie 的新请求拒绝
            p->used = 1;
            p->ip = ip, p->port = port;
            p->session = guest_session;
            p->cookie = 0x9e3779b97f4a7c15ull * (++h->cookie_seq) ^ h->host_session;
            if (!p->cookie) p->cookie = 1;
            p->last_ns = now_ns;
            r.status = 1;
            r.cookie = p->cookie;
            return r;
        }
        // 带正确 cookie 回来：访客尚未知房主 session 时 echo=自己的 session（或已知的 host_session）都接受
        if (guest_echo != h->host_session && guest_echo != guest_session) return r;
        uint8_t id = alloc_id(h);
        if (!id) return r;
        p->used = 1;
        p->ip = ip, p->port = port;
        p->id = id;
        p->session = guest_session;
        p->echo = h->host_session;
        p->last_ns = now_ns;
        r.status = 2;
        r.id = id;
        return r;
    }
    return r;
}

int s2a_coop_host_check_peer(const s2a_coop_host *h, uint32_t ip, uint16_t port, uint64_t session, uint64_t echo,
                             uint64_t now_ns, uint8_t *id_out) {
    if (!h) return 0;
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++) {
        const s2a_coop_host_peer *p = &h->peers[i];
        if (!p->used || !p->id) continue;
        if (p->ip != ip || p->port != port) continue;
        if (p->session != session || p->echo != echo || echo != h->host_session) return 0;
        if (now_ns > p->last_ns && now_ns - p->last_ns > S2A_COOP_HOST_TIMEOUT_NS) return 0;
        if (id_out) *id_out = p->id;
        return 1;
    }
    return 0;
}

int s2a_coop_host_expire(s2a_coop_host *h, uint64_t now_ns, uint64_t timeout_ns) {
    if (!h) return 0;
    if (!timeout_ns) timeout_ns = S2A_COOP_HOST_TIMEOUT_NS;
    int n = 0;
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++) {
        s2a_coop_host_peer *p = &h->peers[i];
        if (!p->used) continue;
        if (now_ns > p->last_ns && now_ns - p->last_ns > timeout_ns) {
            memset(p, 0, sizeof *p);
            n++;
        }
    }
    return n;
}

int s2a_coop_host_count(const s2a_coop_host *h) {
    int n = 0;
    if (!h) return 0;
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++)
        if (h->peers[i].used && h->peers[i].id) n++;
    return n;
}
