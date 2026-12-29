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

int main(void) {
    int fails = 0;
    const int players[] = {2, 3, 4, 8};
    for (int i = 0; i < 4; i++)
        for (int enabled = 0; enabled <= 1; enabled++) fails += measure(players[i], enabled);
    if (fails) return 1;
    puts("✓ t_s2a_coop_net_astree（2、3、4、8 人逐包核对来源与收件人）");
    return 0;
}
