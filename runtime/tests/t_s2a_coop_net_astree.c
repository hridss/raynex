// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_net_fixture.h"

static int measure(int players, int enabled) {
    start_host(players - 1);
    g_astree_seq = 0;
    int total = 0, errors = 0;
    for (unsigned tick = 1; tick <= 20; tick++) {
        sent_count = 0;
        int seen[8][8] = {{0}};
        for (int src = 1; src < players && enabled; src++) {
            const s2a_coop_host_peer *p = &g_host_sm.peers[src - 1];
            s2a_coop_as_tree_packet a = {.origin = src, .session = p->session, .echo = g_session, .seq = tick,
                                         .t = {.flags = S2A_COOP_ASTREE_VALID, .as = {src + 1}, .seq = {tick}}};
            deliver(peer_addr_of(p), s2a_coop_astree_build(&g_key, &a, incoming.data));
        }
        s2a_coop_as_tree local = {.flags = S2A_COOP_ASTREE_VALID, .as = {1}, .seq = {tick}};
        s2a_coop_net_set_astree(enabled ? &local : NULL);
        send_frame();
        s2a_coop_as_tree remote;
        REQUIRE(s2a_coop_net_remote_astree(&remote, NULL) == enabled);
        if (enabled) REQUIRE(remote.as[0] == 2 && remote.seq[0] == tick);
        for (int j = 0; j < sent_count; j++) {
            const test_datagram *out = &outgoing[j];
            if (out->len != S2A_COOP_ASTREE_WIRE) continue;
            s2a_coop_as_tree_packet a;
            REQUIRE(s2a_coop_astree_parse(&g_key, out->data, out->len, &a));
            int dst = ntohs(out->addr.sin_port) - 11000 + 1;
            REQUIRE(dst > 0 && dst < players && out->addr.sin_addr.s_addr == htonl(INADDR_LOOPBACK));
            REQUIRE(a.origin < players && a.origin != dst && a.seq == tick);
            REQUIRE(a.session == 100 && a.echo == (uint64_t)(199 + dst));
            REQUIRE(a.t.as[0] == a.origin + 1 && a.t.seq[0] == tick);
            seen[a.origin][dst]++;
            total++;
        }
        for (int src = 0; src < players; src++)
            for (int dst = 1; dst < players; dst++)
                if (seen[src][dst] != (enabled && src != dst)) errors++;
    }
    int expected = enabled * 20 * (players - 1) * (players - 1);
    printf("players=%d AS=%d SWCA=%d expected=%d route_errors=%d\n", players, enabled, total, expected, errors);
    return errors || total != expected;
}

// 走真实编解码和 recv_state。只有当前主替身的 SWCO 和 SWCA 同时新鲜才能驱动瞄准。
static void check_aim(void) {
    int pitch = 0, yaw = 0, flags = 0;
    start_host(2);
    struct sockaddr_in first = g_peer, second = peer_addr_of(&g_host_sm.peers[1]);
    s2a_coop_state st = {.session=200, .echo=100, .origin=1, .seq=1, .flags=S2A_COOP_FLAG_IN_WORLD,
                         .aim_pitch=-17, .aim_yaw=13, .aim_flags=7};
    s2a_coop_as_tree_packet tree = {.session=200, .echo=100, .origin=1, .seq=1,
                                    .t={.flags=S2A_COOP_ASTREE_VALID, .as={1}}};
    deliver(first, s2a_coop_astree_build(&g_key, &tree, incoming.data));
    REQUIRE(!s2a_coop_net_remote_aim(&pitch, &yaw, &flags));
    deliver(first, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(s2a_coop_net_remote_aim(&pitch, &yaw, &flags) && pitch == -17 && yaw == 13 && flags == 7);
    // 另一已确认玩家、迟到帧均不得抢占主替身或续期。
    s2a_coop_state other = st;
    other.session = 201;
    other.origin = 2;
    other.aim_pitch = 42;
    deliver(second, s2a_coop_build_state(&g_key, &other, incoming.data));
    test_ns += 149999999;
    st.aim_pitch = 31;
    deliver(first, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(s2a_coop_net_remote_aim(&pitch, &yaw, &flags) && pitch == -17);
    ++tree.seq;
    deliver(first, s2a_coop_astree_build(&g_key, &tree, incoming.data));
    ++test_ns;
    REQUIRE(!s2a_coop_net_remote_aim(&pitch, &yaw, &flags) && !pitch && !yaw && !flags);
    ++st.seq;
    st.aim_flags = 3;
    deliver(first, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(s2a_coop_net_remote_aim(&pitch, &yaw, &flags) && pitch == 31 && flags == 3);
    ++st.seq;
    st.aim_flags = 6;
    deliver(first, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(!s2a_coop_net_remote_aim(&pitch, &yaw, &flags) && !pitch && !yaw && !flags);
    s2a_coop_net_stop();
    REQUIRE(!s2a_coop_net_remote_aim(&pitch, &yaw, &flags));

    // 访客侧，房主中继的 SWCA 也带房主 session。不能把另一人的树与房主角度配对。
    g_peer = first;
    g_session = 100;
    st.origin = 0;
    st.your_id = 1;
    st.aim_flags = 7;
    deliver(second, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(!g_have_host && !s2a_coop_net_remote_aim(&pitch, &yaw, &flags));
    deliver(first, s2a_coop_build_state(&g_key, &st, incoming.data));
    tree.origin = 2;
    deliver(first, s2a_coop_astree_build(&g_key, &tree, incoming.data));
    REQUIRE(!s2a_coop_net_remote_aim(&pitch, &yaw, &flags));
    ++tree.seq;
    tree.origin = 0;
    deliver(first, s2a_coop_astree_build(&g_key, &tree, incoming.data));
    REQUIRE(s2a_coop_net_remote_aim(&pitch, &yaw, &flags) && pitch == 31);
    test_ns += 150000000;
    ++st.seq;
    deliver(first, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(!s2a_coop_net_remote_aim(&pitch, &yaw, &flags));
    ++tree.seq;
    deliver(first, s2a_coop_astree_build(&g_key, &tree, incoming.data));
    REQUIRE(s2a_coop_net_remote_aim(&pitch, &yaw, &flags));
    other = st;
    other.session = 202;
    other.aim_flags = 0;
    deliver(first, s2a_coop_build_state(&g_key, &other, incoming.data));
    ++st.seq;
    deliver(first, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(!s2a_coop_net_remote_aim(&pitch, &yaw, &flags) && !pitch && !yaw && !flags);
    s2a_coop_net_stop();
}

// 前一包必须是同席、同段动作、相邻序号。重复读取同一包不会把当前值变成前一包。
static void check_aim_history(void) {
    int previous = 99;
    start_host(2);
    struct sockaddr_in first = g_peer, second = peer_addr_of(&g_host_sm.peers[1]);
    s2a_coop_state st = {.session=200, .echo=100, .origin=1, .seq=1, .flags=S2A_COOP_FLAG_IN_WORLD,
                         .aim_pitch=0, .aim_yaw=-1, .aim_flags=7};
    s2a_coop_as_tree_packet tree = {.session=200, .echo=100, .origin=1, .seq=1,
                                    .t={.flags=S2A_COOP_ASTREE_VALID, .as={1}}};
    deliver(first, s2a_coop_astree_build(&g_key, &tree, incoming.data));
    deliver(first, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(!s2a_coop_net_remote_prev_yaw(&previous) && previous == 0);
    test_ns += 50000000;
    ++st.seq;
    st.aim_yaw = 0;
    deliver(first, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(s2a_coop_net_remote_prev_yaw(&previous) && previous == -1);
    s2a_coop_state other = st;
    other.session = 201;
    other.origin = 2;
    other.aim_yaw = 9;
    deliver(second, s2a_coop_build_state(&g_key, &other, incoming.data));
    test_ns += 99999999;
    ++tree.seq;
    deliver(first, s2a_coop_astree_build(&g_key, &tree, incoming.data));
    REQUIRE(s2a_coop_net_remote_prev_yaw(&previous) && previous == -1);
    ++test_ns;
    REQUIRE(!s2a_coop_net_remote_prev_yaw(&previous) && previous == 0);
    st.seq += 2;
    st.aim_yaw = 2;
    deliver(first, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(!s2a_coop_net_remote_prev_yaw(&previous));
    ++st.seq;
    ++st.anim_upper_seq;
    deliver(first, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(!s2a_coop_net_remote_prev_yaw(&previous));
    ++st.seq;
    st.aim_flags = 3;
    deliver(first, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(!s2a_coop_net_remote_prev_yaw(&previous));
    ++st.seq;
    st.aim_flags = 7;
    deliver(first, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(!s2a_coop_net_remote_prev_yaw(&previous));
    ++st.seq;
    st.aim_yaw = 1;
    deliver(first, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(s2a_coop_net_remote_prev_yaw(&previous) && previous == 2);
    s2a_coop_net_stop();
    REQUIRE(!s2a_coop_net_remote_prev_yaw(&previous) && previous == 0);
}

int main(void) {
    check_aim_history();
    check_aim();
    int fails = 0;
    const int players[] = {2, 3, 4, 8};
    for (int i = 0; i < 4; i++)
        for (int enabled = 0; enabled <= 1; enabled++) fails += measure(players[i], enabled);
    if (fails) return 1;
    puts("✓ t_s2a_coop_net_astree（2、3、4、8 人逐包核对来源与收件人）");
    return 0;
}
