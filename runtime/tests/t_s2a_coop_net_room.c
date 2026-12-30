// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_net_fixture.h"

static void host_state(uint64_t session, uint32_t seq) {
    s2a_coop_state st = {.session = session, .echo = g_session, .seq = seq, .your_id = 1,
                         .pos = {10, 20, 30}, .flags = 1};
    deliver(g_peer, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(g_have_host && g_host_session == session);
}

static void check_view(const char *step, int want, uint32_t damage, float x) {
    uint32_t value = 0;
    float pos[3] = {0};
    int found = s2a_coop_net_remote_enemy_damage(41, &value);
    int seen = s2a_coop_net_remote_enemy_pos(41, pos, NULL, NULL, NULL, 0);
    printf("%s damage=%d/%u pos=%d/%.0f\n", step, found, value, seen, pos[0]);
    REQUIRE(found == want && value == damage && seen == want && pos[0] == x);
    REQUIRE(s2a_coop_net_remote_enemies(NULL, NULL) == want);
}

static s2a_coop_state guest_state(void) {
    sent_count = 0;
    send_frame();
    s2a_coop_packet pkt;
    REQUIRE(sent_count && s2a_coop_parse(&g_key, outgoing[0].data, outgoing[0].len, &pkt) == S2A_COOP_KIND_STATE);
    return pkt.state;
}

static void challenge(uint64_t session, uint64_t cookie, struct sockaddr_in from) {
    sent_count = 0;
    send_challenge_to(&g_peer, session, cookie);
    REQUIRE(sent_count == 1);
    incoming = outgoing[0];
    deliver(from, incoming.len);
}

static void check_rejoin(void) {
    const float pos[3] = {10, 20, 30};
    setenv("S2A_COOP_CHUNK", "0", 1);
    g_init = 1;
    g_fd = 123;   // 夹具已替换 sendto / recvfrom，退出前还原，不能 close 真描述符。
    g_cookie = 71;
    test_ns += S2A_COOP_ROSTER_TIMEOUT_NS;
    s2a_coop_net_frame(pos, 0, 0, 0, 0, 0, 0);
    REQUIRE(guest_state().cookie == 71);
    test_ns++;
    s2a_coop_net_frame(pos, 0, 0, 0, 0, 0, 0);
    s2a_coop_state probe = guest_state();
    REQUIRE(probe.cookie == 0 && probe.echo == g_session);
    // 原房主还在，单向断流恢复后继续使用原链。
    host_state(101, 2);
    REQUIRE(guest_state().cookie == 71);
    uint32_t damage;
    REQUIRE(s2a_coop_net_remote_enemy_damage(41, &damage) && damage == 1);
    REQUIRE(!s2a_coop_net_remote_enemy_pos(41, NULL, NULL, NULL, NULL, 0));   // 旧位置已过期
    test_ns += S2A_COOP_ROSTER_TIMEOUT_NS + 1;
    s2a_coop_net_frame(pos, 0, 0, 0, 0, 0, 0);
    probe = guest_state();
    s2a_coop_host next;
    s2a_coop_host_init(&next, 102);
    s2a_coop_host_reply r = s2a_coop_host_rx_state(&next, 1, 12000, probe.session, probe.echo,
                                                          probe.cookie, probe.origin, test_ns);
    REQUIRE(r.status == 1);
    struct sockaddr_in other = g_peer;
    other.sin_port = htons(11001);
    challenge(g_session, r.cookie, other);
    challenge(g_session + 1, r.cookie, g_peer);
    REQUIRE(guest_state().cookie == 0);
    challenge(g_session, r.cookie, g_peer);
    test_ns += S2A_COOP_HOST_TIMEOUT_NS + 1;
    s2a_coop_net_frame(pos, 0, 0, 0, 0, 0, 0);
    probe = guest_state();
    REQUIRE(!probe.cookie && s2a_coop_host_expire(&next, test_ns, 0) == 1);
    uint64_t old = r.cookie;
    r = s2a_coop_host_rx_state(&next, 1, 12000, probe.session, probe.echo, probe.cookie, probe.origin, test_ns);
    REQUIRE(r.status == 1 && r.cookie != old);
    REQUIRE(!s2a_coop_host_rx_state(&next, 1, 12000, probe.session, probe.echo, old, probe.origin, test_ns).status);
    challenge(g_session, r.cookie, g_peer);
    s2a_coop_state reply = guest_state();
    REQUIRE(reply.cookie == r.cookie && reply.echo == g_session);
    r = s2a_coop_host_rx_state(&next, 1, 12000, reply.session, reply.echo, reply.cookie, reply.origin, test_ns);
    REQUIRE(r.status == 2 && r.id == 1);
    host_state(102, 1);
    challenge(g_session, old, g_peer);   // 迟到的 SWCV 不能覆盖已确认链的 cookie。
    s2a_coop_state joined = guest_state();
    REQUIRE(joined.echo == 102 && joined.cookie == reply.cookie);
    check_view("rejoined", 0, 0, 0);
    g_fd = -1;
}

static uint64_t request_cookie(struct sockaddr_in from, const s2a_coop_state *st) {
    sent_count = 0;
    s2a_coop_packet pkt;
    deliver(from, s2a_coop_build_state(&g_key, st, incoming.data));
    REQUIRE(sent_count == 1 && same_from(&from, &outgoing[0].addr));
    REQUIRE(s2a_coop_parse(&g_key, outgoing[0].data, outgoing[0].len, &pkt) == S2A_COOP_KIND_CHALLENGE);
    REQUIRE(pkt.challenge_session == st->session && pkt.cookie);
    return pkt.cookie;
}

// SW129 访客尚不知道编号和房主会话。先回传挑战，收到分配结果后才在状态里回显房主会话。
static void check_unassigned_guest(void) {
    // 主访客超时后，同一端点换新会话。保留旧地址不能让广播漏发分配包。
    start_host(1);
    struct sockaddr_in from = g_peer;
    s2a_coop_state st = {.session = 201, .seq = 10, .area = 42, .flags = 1, .pos = {1, 2, 3}};
    g_init = 1;
    g_fd = 123;
    test_ns += S2A_COOP_HOST_TIMEOUT_NS + 1;
    s2a_coop_net_frame(st.pos, 0, 0, 0, 0, 0, 0);
    g_fd = -1;
    REQUIRE(!peer_confirmed() && !s2a_coop_host_count(&g_host_sm));
    st.players = 1;
    deliver(from, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(!sent_count);
    st.players = 0;
    uint64_t proof = request_cookie(from, &st);
    REQUIRE(!peer_confirmed() && !s2a_coop_host_count(&g_host_sm));
    s2a_coop_packet pkt;
    sent_count = 0;
    st.seq++;
    st.cookie = proof ^ 1;
    deliver(from, s2a_coop_build_state(&g_key, &st, incoming.data));
    send_frame();
    REQUIRE(!sent_count && !peer_confirmed());
    st.cookie = proof;
    st.seq++;
    deliver(from, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(!peer_confirmed() && host_players_mask() == 1 && !s2a_coop_net_remote_count());
    REQUIRE(!s2a_coop_net_roster() && !g_ev_peer_session[1]);
    // 第一份分配结果丢失。重发同一编号，不提前发布访客的位置。
    for (int i = 0; i < 2; ++i) {
        sent_count = 0;
        st.seq++;
        deliver(from, s2a_coop_build_state(&g_key, &st, incoming.data));
        send_frame();
        REQUIRE(sent_count == 1 && same_from(&from, &outgoing[0].addr));
        REQUIRE(s2a_coop_parse(&g_key, outgoing[0].data, outgoing[0].len, &pkt) == S2A_COOP_KIND_STATE);
        REQUIRE(!pkt.state.origin && pkt.state.your_id == 1 && pkt.state.echo == st.session);
        REQUIRE(pkt.state.session == g_session && pkt.state.players == 3 && !pkt.state.cookie);
    }
    st.origin = pkt.state.your_id;
    st.echo = pkt.state.session;
    st.seq++;
    deliver(from, s2a_coop_build_state(&g_key, &st, incoming.data));   // 带回旧挑战
    REQUIRE(!peer_confirmed());
    st.cookie = 0;
    st.echo = 999;
    deliver(from, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(!peer_confirmed());
    st.echo = pkt.state.session;
    st.seq++;
    struct sockaddr_in other = from;
    other.sin_port = htons(11001);
    deliver(other, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(!peer_confirmed() && !s2a_coop_net_remote_count());
    deliver(from, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(peer_confirmed() && host_players_mask() == 3 && s2a_coop_host_count(&g_host_sm) == 1);
    REQUIRE(g_remotes[1].used && g_remotes[1].seq == st.seq && !g_remotes[0].used);
    st.seq++;
    st.pos[0] = 17;
    deliver(from, s2a_coop_build_state(&g_key, &st, incoming.data));
    st.pos[0] = 99;
    deliver(from, s2a_coop_build_state(&g_key, &st, incoming.data));   // 同序号
    st.seq++;
    st.origin = 2;
    deliver(from, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(g_remotes[1].pos[0] == 17 && !g_remotes[2].used);
    s2a_coop_net_stop();
}

// 一人已确认，另两人并发预留。对外只发布已确认席位，每个预留者另见自己的编号。
static void check_private_assignments(void) {
    start_host(1);
    s2a_coop_state st = {.session = 200, .origin = 1, .echo = g_session, .seq = 1, .pos = {10, 20, 30}};
    deliver(g_peer, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(g_remotes[1].used);
    struct sockaddr_in from = g_peer;
    for (int i = 2; i <= 3; ++i) {
        from.sin_port = htons(11000 + i - 1);
        st = (s2a_coop_state){.session = 199 + i, .seq = 1, .pos = {i, 20, 30}};
        st.cookie = request_cookie(from, &st);
        sent_count = 0;
        st.seq++;
        deliver(from, s2a_coop_build_state(&g_key, &st, incoming.data));
        REQUIRE(!sent_count && !g_remotes[i].used && !g_ev_peer_session[i]);
    }
    REQUIRE(host_players_mask() == 3 && s2a_coop_roster_count(s2a_coop_net_roster()) == 1);
    send_frame();
    send_name();
    int states[4] = {0};
    for (int i = 0; i < sent_count; ++i) {
        const test_datagram *out = &outgoing[i];
        int id = ntohs(out->addr.sin_port) - 11000 + 1;
        REQUIRE(id >= 1 && id <= 3);
        s2a_coop_packet pkt;
        if (s2a_coop_parse(&g_key, out->data, out->len, &pkt) != S2A_COOP_KIND_STATE) {
            REQUIRE(id == 1);   // 未确认者不收名册和世界包。
            continue;
        }
        REQUIRE(!pkt.state.origin && pkt.state.your_id == (uint32_t)id && pkt.state.echo == (uint64_t)(199 + id));
        REQUIRE(pkt.state.players == (3u | (1u << id)));
        states[id]++;
    }
    REQUIRE(states[1] == 1 && states[2] == 1 && states[3] == 1);
    sent_count = 0;
    st.cookie = 0;
    st.echo = g_session;
    for (st.origin = 1; st.origin <= 3; st.origin++) {
        st.seq++;
        deliver(from, s2a_coop_build_state(&g_key, &st, incoming.data));
        if (st.origin < 3) REQUIRE(!sent_count && host_players_mask() == 3);
    }
    REQUIRE(sent_count == 1 && same_from(&outgoing[0].addr, &g_peer));
    REQUIRE(host_players_mask() == 11 && g_remotes[1].pos[0] == 10 && !g_remotes[2].used && g_remotes[3].used);
    s2a_coop_net_stop();
}

// 房主已有 1 号。只丢发给新访客的前几份分配，sendto 仍成功，按真实帧调度重发。
static void check_lost_assignment(int lost) {
    start_host(1);
    struct sockaddr_in from = g_peer;
    from.sin_port = htons(11001);
    s2a_coop_state st = {.session = 301, .seq = 1, .pos = {4, 5, 6}};
    st.cookie = request_cookie(from, &st);
    test_datagram proof = outgoing[0], assignment = {0};
    st.seq++;
    deliver(from, s2a_coop_build_state(&g_key, &st, incoming.data));
    const s2a_coop_host_peer *p = &g_host_sm.peers[1];
    REQUIRE(p->pending_id == 2 && !p->id && !p->echo);
    uint64_t reserved = p->last_ns;
    g_init = 1;
    g_fd = 123;
    for (int i = 0; i <= lost; i++) {
        sent_count = 0;
        test_ns += S2A_COOP_STATE_INTERVAL_NS;
        s2a_coop_net_frame(st.pos, 0, 0, 0, 0, 0, 0);
        int count = 0;
        for (int j = 0; j < sent_count; j++) {
            if (!same_from(&from, &outgoing[j].addr)) continue;
            s2a_coop_packet pkt;
            REQUIRE(s2a_coop_parse(&g_key, outgoing[j].data, outgoing[j].len, &pkt) == S2A_COOP_KIND_STATE);
            REQUIRE(!pkt.state.origin && pkt.state.your_id == 2 && pkt.state.echo == st.session);
            if (i == lost) assignment = outgoing[j];
            count++;
        }
        REQUIRE(count == 1 && p->echo == g_session);
        if (i == lost) break;
        // 分配未送达。无挑战的重试、迟到的旧回显都不能确认或延长预留。
        s2a_coop_state retry = st;
        retry.seq += i + 1;
        if (!i) retry.cookie = 0;
        else retry.echo = st.session;
        deliver(from, s2a_coop_build_state(&g_key, &retry, incoming.data));
        REQUIRE(p->pending_id == 2 && !p->id && p->last_ns == reserved);
        REQUIRE(host_players_mask() == 3 && !g_remotes[2].used && !g_ev_peer_session[2]);
    }
    // 夹具只有一份网络全局量。保存房主状态机，按同一条时间线重放访客端的收发。
    s2a_coop_host host = g_host_sm;
    g_fd = -1;
    s2a_coop_net_stop();
    g_peer = from;
    g_peer.sin_port = htons(47000);
    g_session = st.session;
    g_my_id = 0;   // SW129 未编号访客。Raynex 的初始编号为 1，见 check_rejoin。
    s2a_coop_state hello = guest_state();
    REQUIRE(!hello.origin && !hello.echo && !hello.cookie);
    incoming = proof;
    deliver(g_peer, incoming.len);
    s2a_coop_state reply = guest_state();
    REQUIRE(!reply.origin && !reply.echo && reply.cookie == st.cookie);
    s2a_coop_state no_id = {.session = host.host_session, .echo = g_session, .seq = 1};
    deliver(g_peer, s2a_coop_build_state(&g_key, &no_id, incoming.data));
    REQUIRE(!peer_confirmed() && guest_state().cookie == st.cookie);
    incoming = assignment;
    deliver(g_peer, incoming.len);
    REQUIRE(peer_confirmed() && g_my_id == 2);
    for (int i = 0; i < 3; i++) {
        if (i == 1) {
            incoming = proof;   // 已确认后迟到的挑战
            deliver(g_peer, incoming.len);
        }
        test_ns += S2A_COOP_STATE_INTERVAL_NS;
        s2a_coop_state ack = guest_state();
        s2a_coop_host_reply r = s2a_coop_host_rx_state(&host, from.sin_addr.s_addr, ntohs(from.sin_port),
            ack.session, ack.echo, ack.cookie, ack.origin, test_ns);
        REQUIRE(r.status == 2 && r.id == 2 && !host.peers[1].pending_id);
        REQUIRE(!ack.cookie && ack.echo == host.host_session && s2a_coop_host_count(&host) == 2);
    }
    printf("SW129 lost=%d confirmed=3/3 id=2\n", lost);
    s2a_coop_net_stop();
}

int main(void) {
    g_session = 200;
    g_peer = (struct sockaddr_in){.sin_family = AF_INET, .sin_port = htons(11000),
                                  .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    host_state(100, 1);
    s2a_coop_enemy_packet ep = {.version = S2A_COOP_VERSION, .session = 100, .echo = 200, .seq = 14,
                                .count = 1, .hour = 9, .names = {{41, "Enemy_Test"}},
                                .e = {{.hash = 41, .flags = 3, .damage = 7, .pos = {16}, .rot = {0, 0, 0, 1}}}};
    deliver_enemy(g_peer, &ep);
    check_view("old", 1, 7, 16);
    host_state(100, 2);
    check_view("same", 1, 7, 16);
    char name[44];
    REQUIRE(s2a_coop_net_remote_spawn_name(41, name, sizeof name) && s2a_coop_net_remote_hour(NULL, NULL));
    test_ns += 400000000;
    ep.hour = 10;
    deliver_enemy(g_peer, &ep);
    float hour;
    int age;
    REQUIRE(s2a_coop_net_remote_hour(&hour, &age) && hour == 9 && age == 400);
    REQUIRE(s2a_coop_net_remote_enemies(NULL, &age) && age == 400);
    host_state(101, 1);
    check_view("changed", 0, 0, 0);
    REQUIRE(!s2a_coop_net_remote_spawn_name(41, name, sizeof name) && !s2a_coop_net_remote_hour(NULL, NULL));
    deliver_enemy(g_peer, &ep);
    check_view("late", 0, 0, 0);
    ep.session = 101;
    ep.seq = 1;
    ep.e[0].damage = 2;
    ep.e[0].pos[0] = 10;
    ep.names[0].id = 0;
    deliver_enemy(g_peer, &ep);
    check_view("first", 1, 2, 10);
    REQUIRE(!s2a_coop_net_remote_spawn_name(41, name, sizeof name));
    ep.generation = 1;
    ep.e[0].damage = 1;
    deliver_enemy(g_peer, &ep);
    check_view("next generation", 1, 1, 10);
    ep.generation = 0;
    ep.seq = 2;
    ep.e[0].damage = 99;
    deliver_enemy(g_peer, &ep);
    check_view("old generation", 1, 1, 10);
    check_rejoin();
    s2a_coop_net_stop();
    check_view("stop", 0, 0, 0);
    REQUIRE(!s2a_coop_net_remote_hour(NULL, NULL));
    check_unassigned_guest();
    check_private_assignments();
    check_lost_assignment(1);
    check_lost_assignment(2);
    puts("✓ t_s2a_coop_net_room（换主、同会话、迟到包、代次、停止和 SW129 预留确认）");
    return 0;
}
