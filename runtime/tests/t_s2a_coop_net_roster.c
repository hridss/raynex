// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_net_fixture.h"
#include "../src/s2a_coop_anim.h"

static void state(uint64_t host, uint8_t src, uint32_t seq, float x, uint8_t me, uint8_t mask) {
    s2a_coop_state st = {.session = host, .echo = g_session, .seq = seq, .origin = src, .your_id = me,
                         .players = mask, .flags = 1, .area = 42, .pos = {x, 20, 30}, .yaw = x, .anim = src + 1};
    deliver(g_peer, s2a_coop_build_state(&g_key, &st, incoming.data));
}

static void names(uint64_t host, uint64_t time, const char *name) {
    s2a_coop_name nm = {.session = host, .echo = g_session, .t_ns = time, .count = 1};
    nm.e[0].pid = 2;
    snprintf(nm.e[0].name, sizeof nm.e[0].name, "%s", name);
    deliver(g_peer, s2a_coop_build_name(&g_key, &nm, incoming.data));
}

static void check(uint8_t id, float x, int age, const char *name) {
    const s2a_coop_roster_player *p = s2a_coop_roster_find(s2a_coop_net_roster(), id);
    float pos[3], yaw;
    int ms;
    REQUIRE(s2a_coop_net_remote_of(id, pos, &yaw, &ms));
    printf("player=%u x=%.0f age=%d want=%.0f/%d\n", id, pos[0], ms, x, age);
    REQUIRE(pos[0] == x && yaw == x && ms == age);
    REQUIRE(p && p->in_world && p->area == 42 && p->pos[0] == x && !strcmp(p->name, name));
    REQUIRE(p->anim == id + 1);
}

static void absent(uint8_t id) {
    s2a_coop_equip equip;
    REQUIRE(!s2a_coop_net_remote_of(id, NULL, NULL, NULL));
    REQUIRE(!s2a_coop_net_remote_equip_of(id, &equip));
    REQUIRE(!s2a_coop_roster_find(s2a_coop_net_roster(), id));
}

static void as_guest(void) {
    s2a_coop_net_stop();
    g_session = 200;
    g_peer = (struct sockaddr_in){.sin_family = AF_INET, .sin_port = htons(11000),
                                  .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    state(100, 0, 21, 10, 1, 15);
    state(100, 2, 50, 20, 1, 15);
    state(100, 3, UINT32_MAX, 30, 1, 15);
    names(100, 10, "First");
    REQUIRE(s2a_coop_net_remote_count() == 3);
    check(2, 20, 0, "First");
    uint64_t first_join = s2a_coop_roster_find(s2a_coop_net_roster(), 2)->joined_ns;

    // 每名玩家的包序独立。迟到、重复和发给另一席的中继都不能让位置重新变新。
    test_ns += 200000000;
    state(100, 2, 49, 19, 1, 15);
    check(2, 20, 200, "First");
    state(100, 2, 50, 20, 1, 15);
    state(100, 2, 51, 99, 3, 15);
    state(100, 1, 51, 99, 1, 15);
    absent(1);
    state(100, 3, 0, 31, 1, 15);
    state(100, 0, 20, 11, 2, 3);
    REQUIRE(s2a_coop_net_my_id() == 1);
    check(0, 10, 200, "");
    check(2, 20, 200, "First");
    check(3, 31, 0, "");

    // 房主的名单移除 2。旧中继不能补回，复用编号后从新位置和空名字开始。
    state(100, 0, 22, 12, 1, 11);
    state(100, 2, 51, 99, 1, 15);
    absent(2);
    state(100, 0, 23, 13, 1, 15);
    state(100, 2, 1, 42, 1, 15);
    names(100, 10, "First");
    check(2, 42, 0, "");
    REQUIRE(s2a_coop_roster_find(s2a_coop_net_roster(), 2)->joined_ns > first_join);
    names(100, 15, "Next");
    names(100, 11, "First");
    check(2, 42, 0, "Next");
    check(3, 31, 0, "");
    state(100, 0, 24, 14, 2, 15);
    absent(2);
    REQUIRE(s2a_coop_net_my_id() == 2 && s2a_coop_net_remote_count() == 2);

    // 换主后，只认本房间中继。老房主状态不得把整张表切回上一局。
    state(101, 0, 1, 51, 1, 7);
    state(101, 2, 1, 52, 1, 7);
    names(101, 1, "New");
    state(100, 2, 99, 90, 1, 15);
    check(2, 52, 0, "New");
    state(100, 0, 100, 91, 2, 15);
    REQUIRE(s2a_coop_net_my_id() == 1 && s2a_coop_net_roster()->host_session == 101);
    check(2, 52, 0, "New");
    absent(3);
    state(102, 0, 1, 55, 1, 3);
    state(100, 0, 101, 91, 2, 15);
    state(101, 0, 2, 51, 1, 7);
    check(0, 55, 0, "");
    REQUIRE(s2a_coop_net_roster()->host_session == 102);
    s2a_coop_net_stop();
    g_session = 201;
    state(100, 0, 1, 60, 1, 0);
    state(100, 2, 1, 61, 0, 0);   // 早期中继未填收件人和在线位图
    check(2, 61, 0, "");

    // 只有中继仍在到达。房主超时后清空画面，等到房主有更新才恢复。
    g_init = 1;
    g_fd = 123;   // 夹具接管收发，收局前还原
    const float pos[] = {10, 20, 30};
    test_ns += S2A_COOP_ROSTER_TIMEOUT_NS;
    state(100, 2, 2, 62, 0, 0);
    s2a_coop_net_frame(pos, 0, 0, 0, 0, 0, 0);
    check(2, 62, 0, "");
    test_ns++;
    s2a_coop_net_frame(pos, 0, 0, 0, 0, 0, 0);
    absent(0);
    absent(2);
    state(100, 0, 1, 60, 1, 0);
    state(100, 2, 3, 63, 0, 0);
    absent(0);
    absent(2);
    state(100, 0, 2, 64, 1, 7);
    state(100, 2, 4, 65, 1, 7);
    check(0, 64, 0, "");
    check(2, 65, 0, "");
    g_fd = -1;
}

static void as_host(void) {
    start_host(2);
    s2a_coop_host_peer *a = &g_host_sm.peers[0];
    a->cookie = 71;
    s2a_coop_state st = {.session = a->session, .echo = g_session, .cookie = a->cookie,
                         .origin = 1, .flags = 1, .seq = 7, .area = 42, .pos = {70, 20, 30}, .yaw = 70,
                         .anim = COOP_ANIM_RUN};
    deliver(g_peer, s2a_coop_build_state(&g_key, &st, incoming.data));
    s2a_coop_packet pkt;
    REQUIRE(sent_count == 1 && ntohs(outgoing[0].addr.sin_port) == 11001);
    REQUIRE(s2a_coop_parse(&g_key, outgoing[0].data, outgoing[0].len, &pkt) == S2A_COOP_KIND_STATE);
    REQUIRE(pkt.state.origin == 1 && pkt.state.your_id == 2 && pkt.state.players == 7);
    REQUIRE(pkt.state.session == 100 && pkt.state.echo == 201 && !pkt.state.cookie);
    REQUIRE(pkt.state.anim == COOP_ANIM_RUN);
    uint64_t first_join = s2a_coop_roster_find(s2a_coop_net_roster(), 1)->joined_ns;
    test_ns += 100000000;
    st.seq = 6;
    st.anim = COOP_ANIM_HORSE_RUN;
    st.pos[0] = 69;
    deliver(g_peer, s2a_coop_build_state(&g_key, &st, incoming.data));
    check(1, 70, 100, "");
    REQUIRE(s2a_coop_roster_find(s2a_coop_net_roster(), 1)->joined_ns == first_join);
    REQUIRE(sent_count == 1 && a->last_ns == test_ns - 100000000);
    // 新访客沿用 1 号席，序号重新起步。
    st.session = a->session = 300;
    st.anim = COOP_ANIM_RUN;
    st.seq = 1;
    st.pos[0] = st.yaw = 71;
    deliver(g_peer, s2a_coop_build_state(&g_key, &st, incoming.data));
    check(1, 71, 0, "");
    REQUIRE(s2a_coop_roster_find(s2a_coop_net_roster(), 1)->joined_ns > first_join);
    REQUIRE(sent_count == 2);
    // 收包先于每帧的超时清理。刚超过边界的重复包也不能续期。
    test_ns += S2A_COOP_HOST_TIMEOUT_NS + 1;
    deliver(g_peer, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(sent_count == 2 && test_ns - a->last_ns > S2A_COOP_HOST_TIMEOUT_NS);
}

int main(void) {
    as_guest();
    as_host();
    s2a_coop_net_stop();
    puts("✓ t_s2a_coop_net_roster（逐人乱序、换主、席位复用和中继）");
    return 0;
}
