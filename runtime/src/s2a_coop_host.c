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
        if (p->used && p->ip == ip && p->port == port) return p;
    }
    return NULL;
}
static s2a_coop_host_peer *find_session(s2a_coop_host *h, uint64_t session) {
    if (!session) return NULL;
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++) {
        s2a_coop_host_peer *p = &h->peers[i];
        if (p->used && p->session == session) return p;
    }
    return NULL;
}
static uint8_t alloc_id(s2a_coop_host *h) {
    for (uint8_t id = 1; id < S2A_COOP_HOST_MAX_PLAYERS; id++) {
        int used = 0;
        for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++)
            if (h->peers[i].used && (h->peers[i].id == id || h->peers[i].pending_id == id)) used = 1;
        if (!used) return id;
    }
    return 0;
}
static s2a_coop_host_peer *alloc_slot(s2a_coop_host *h) {
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++)
        if (!h->peers[i].used) return &h->peers[i];
    return NULL;
}

static int expired_challenge(const s2a_coop_host *h, uint32_t ip, uint16_t port, uint64_t session, uint64_t cookie) {
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++) {
        const s2a_coop_host_expired *e = &h->expired[i];
        if (e->ip == ip && e->port == port && e->session == session &&
            (e->issued == cookie || e->returned == cookie)) return 1;
    }
    return 0;
}

s2a_coop_host_reply s2a_coop_host_rx_state(s2a_coop_host *h, uint32_t ip, uint16_t port, uint64_t guest_session,
                                           uint64_t guest_echo, uint64_t cookie, uint32_t origin, uint64_t now_ns) {
    s2a_coop_host_reply r = {0};
    if (!h || !guest_session || guest_session == h->host_session || origin >= S2A_COOP_HOST_MAX_PLAYERS) return r;
    if (!origin && guest_echo) return r;
    if (guest_echo && guest_echo != guest_session && guest_echo != h->host_session) return r;

    // 挑战、预留和确认共用同一个端点绑定。收包先于每帧的超时回收，过期包不能续期。
    s2a_coop_host_peer *p = find_session(h, guest_session);
    if (!p) p = find_addr(h, ip, port);
    if (p && (p->ip != ip || p->port != port)) return r;
    if (p && now_ns > p->last_ns && now_ns - p->last_ns > S2A_COOP_HOST_TIMEOUT_NS) return r;
    // 分配包全丢时，未编号访客只知道旧挑战。明确回收后可重发新挑战，不能凭旧值进入预留。
    int retry = !origin && cookie && expired_challenge(h, ip, port, guest_session, cookie);
    if (!p || p->session != guest_session) {
        if (p && (cookie || p->id || p->pending_id)) return r;
        if (cookie && !retry) return r;
        if (!p) p = alloc_slot(h);
        if (!p) return r;
        *p = (s2a_coop_host_peer){.used = 1, .ip = ip, .port = port, .session = guest_session,
                                  .unnumbered = !origin, .last_ns = now_ns};
        p->cookie = 0x9e3779b97f4a7c15ull * (++h->cookie_seq) ^ h->host_session;
        if (!p->cookie) p->cookie = 1;
    }

    if (p->id) {
        if (origin != p->id || guest_echo != h->host_session || cookie != p->cookie) return r;
    } else if (p->pending_id) {
        // 首次分配和重发都沿用同一编号。访客收到 SWCO 后清掉一次性挑战，回显房主会话。
        if (origin != p->pending_id || cookie || !p->echo || guest_echo != p->echo) return r;
        p->id = p->pending_id;
        p->pending_id = 0;
        p->returned_cookie = 0;
    } else {
        if (p->unnumbered != (origin == 0)) return r;
        if (!cookie || retry) {
            if (retry) p->returned_cookie = cookie;
            r.status = 1;
            r.cookie = p->cookie;
            return r;
        }
        if (cookie != p->cookie || (origin && !guest_echo)) return r;
        uint8_t id = alloc_id(h);
        if (!id) return r;
        if (!origin) {
            p->pending_id = id;
            p->returned_cookie = p->cookie;
            p->cookie = 0;
            p->last_ns = now_ns;
            r.status = 3;
            return r;
        }
        // Raynex 初始编号可能与他人相同，只使用房主分配的编号，后续逐包核对。
        p->id = id;
        p->echo = h->host_session;
    }
    p->last_ns = now_ns;
    r.status = 2;
    r.id = p->id;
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
            if (p->unnumbered && !p->id) {
                // 新挑战也可能未送达，同时记下发的值和访客实际回传的值。两者都只能换新挑战。
                h->expired[h->expired_next] = (s2a_coop_host_expired){
                    .ip = p->ip, .port = p->port, .session = p->session, .issued = p->cookie, .returned = p->returned_cookie};
                h->expired_next = (h->expired_next + 1) % S2A_COOP_HOST_MAX_PLAYERS;
            }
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
