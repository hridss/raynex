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
    s2a_coop_net_stop();
    check_view("stop", 0, 0, 0);
    REQUIRE(!s2a_coop_net_remote_hour(NULL, NULL));
    puts("✓ t_s2a_coop_net_room（换主、同会话、迟到包、代次和停止）");
    return 0;
}
