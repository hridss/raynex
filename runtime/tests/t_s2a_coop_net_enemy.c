// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_net_fixture.h"

static s2a_coop_enemy_packet sample(int id, uint32_t seq, uint32_t damage, float x) {
    return (s2a_coop_enemy_packet){.version = S2A_COOP_VERSION, .seq = seq, .session = 199 + id, .echo = 100,
        .hour = -1, .count = 1, .e = {{.hash = 41, .damage = damage, .flags = x ? 3 : 2,
                                        .pos = {x}, .rot = {0, 0, 0, 1}}}};
}

static void receive(int id, const s2a_coop_enemy_packet *ep) {
    deliver_enemy(peer_addr_of(&g_host_sm.peers[id - 1]), ep);
}

static int check_view(const char *step, uint32_t damage, float x, int age) {
    uint32_t d = 0;
    float pos[3] = {0};
    int ms = -1;
    int found = s2a_coop_net_remote_enemy_damage(41, &d);
    int seen = s2a_coop_net_remote_enemy_pos(41, pos, NULL, &ms, NULL, 0);
    printf("%s damage=%u pos=%.0f age=%d\n", step, d, pos[0], ms);
    return found && d == damage && seen == (x != 0) && pos[0] == x && ms == age;
}

static void test_receive(void) {
    s2a_coop_enemy_packet a = sample(1, 14, 7, 16), b = sample(2, 14, 3, 0), old = sample(1, 13, 2, 10);
    start_host(2);
    receive(1, &a);
    receive(2, &b);
    int ok = check_view("AB", 10, 16, 0);
    start_host(2);
    receive(2, &b);
    receive(1, &a);
    ok &= check_view("BA", 10, 16, 0);
    test_ns += 500000000;
    receive(1, &a);
    old.count = 2;
    old.e[1] = (s2a_coop_enemy_entry){.hash = 42, .damage = 19};
    receive(1, &old);
    ok &= check_view("14/14/13", 10, 16, 500);
    REQUIRE(ok);
    uint32_t damage;
    REQUIRE(s2a_coop_net_remote_enemy_damage(42, &damage) && damage == 19);
    b.seq++;
    test_ns += 500000000;
    receive(2, &b);
    REQUIRE(check_view("expired", 10, 0, -1));
    a.seq++;
    receive(1, &a);
    REQUIRE(check_view("fresh", 10, 16, 0));
    // 同席换会话，走生产的 SWCO 确认路径。旧会话不能重新发布位置。
    s2a_coop_host_peer *p = &g_host_sm.peers[0];
    p->session = 300;
    s2a_coop_state st = {.session = 300, .echo = 100, .origin = 1, .seq = 1, .flags = 1, .pos = {10, 20, 30}};
    deliver(peer_addr_of(p), s2a_coop_build_state(&g_key, &st, incoming.data));
    a.seq++;
    receive(1, &a);
    REQUIRE(check_view("retired", 10, 0, -1));
    a = sample(1, 1, 4, 12);
    a.session = 300;
    receive(1, &a);
    REQUIRE(check_view("reused", 14, 12, 0));
    s2a_coop_net_set_area(22);
    REQUIRE(!s2a_coop_net_remote_enemy_damage(41, NULL));
    s2a_coop_net_set_area(0);
}

static const test_datagram *downlink(int id) {
    const test_datagram *packet = NULL;
    for (int i = 0; i < sent_count; i++) {
        const test_datagram *out = &outgoing[i];
        if (out->len != S2A_COOP_ENEMY_WIRE || !same_peer_addr(&out->addr, &g_host_sm.peers[id - 1])) continue;
        REQUIRE(!packet);
        packet = out;
    }
    REQUIRE(packet);
    return packet;
}

static s2a_coop_enemy_packet sent_to(int id) {
    s2a_coop_enemy_packet ep = {0};
    const test_datagram *out = downlink(id);
    REQUIRE(s2a_coop_tag_check(&g_key, out->data, out->len));
    REQUIRE(s2a_coop_enemy_parse(out->data, S2A_COOP_ENEMY_BODY_SIZE, 129, &ep));
    REQUIRE(ep.session == 100 && ep.echo == (uint64_t)(199 + id));
    return ep;
}

static void guest_view(int id, const test_datagram *packet, uint32_t own, float x) {
    s2a_coop_net_stop();
    g_session = 199 + id;
    g_peer = (struct sockaddr_in){.sin_family = AF_INET, .sin_port = htons(12000),
                                  .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    s2a_coop_state st = {.session = 100, .echo = g_session, .your_id = id, .seq = 1, .pos = {10, 20, 30}};
    deliver(g_peer, s2a_coop_build_state(&g_key, &st, incoming.data));
    REQUIRE(g_my_id == id && g_have_host);
    for (int i = 0; i < 2; i++) {
        memcpy(incoming.data, packet->data, packet->len);
        deliver(g_peer, packet->len);
        REQUIRE(check_view(id == 1 ? "guest A" : "guest B", 12 - own, x, x ? 0 : -1));
    }
}

static void test_downlink(void) {
    start_host(2);
    s2a_coop_enemy_packet a = sample(1, 14, 7, 16), b = sample(2, 14, 3, 0);
    s2a_coop_enemy_entry local = {.hash = 41, .damage = 2, .flags = S2A_COOP_ENEMY_LOADED};
    s2a_coop_net_set_enemies(&local, 1);
    receive(1, &a);
    receive(2, &b);
    REQUIRE(sent_count == 0);  // 收包时原样转发会和汇总结果争用同一个房主会话。
    send_frame();
    REQUIRE(check_view("host", 10, 16, 0));
    test_datagram first_a = *downlink(1), first_b = *downlink(2);
    s2a_coop_enemy_packet pa = sent_to(1), pb = sent_to(2);
    REQUIRE(pa.count == 1 && pb.count == 1 && pa.seq == pb.seq);
    REQUIRE(pa.e[0].hash == 41 && pa.e[0].damage == 5 && (pa.e[0].flags & S2A_COOP_ENEMY_GUEST_RUNS));
    REQUIRE(!(pa.e[0].flags & S2A_COOP_ENEMY_POS));
    REQUIRE(pb.e[0].hash == 41 && pb.e[0].damage == 9 && (pb.e[0].flags & S2A_COOP_ENEMY_POS));
    REQUIRE(pb.e[0].pos[0] == 16);
    printf("remote damage host/A/B = 10/%u/%u\n", pa.e[0].damage, pb.e[0].damage);
    test_ns += 1000000000;
    sent_count = 0;
    send_frame();
    pb = sent_to(2);
    REQUIRE(pb.count == 1 && pb.e[0].damage == 9 && !(pb.e[0].flags & S2A_COOP_ENEMY_POS));

    // 只有甲还在报告时，乙离开前的伤害仍需交付给甲，不能续用乙的旧位置。
    start_host(2);
    receive(2, &b);
    host_ev_reset(2);
    g_host_sm.peers[1].used = 0;
    receive(1, &a);
    send_frame();
    pa = sent_to(1);
    REQUIRE(pa.count == 1 && pa.e[0].damage == 3 && !(pa.e[0].flags & S2A_COOP_ENEMY_POS));

    // 双人沿用 SW129，切房后没有上个房间的样本。
    start_host(1);
    send_frame();
    REQUIRE(sent_to(1).count == 0);
    sent_count = 0;
    local.flags |= S2A_COOP_ENEMY_POS;
    local.pos[0] = 20;
    s2a_coop_net_set_enemies(&local, 1);
    send_frame();
    pa = sent_to(1);
    REQUIRE(pa.count == 1 && pa.e[0].damage == 2 && pa.e[0].pos[0] == 20);
    // 将首次实际发出的两份报文分别交给访客收包路径，再各重放一次。
    guest_view(1, &first_a, 7, 0);
    guest_view(2, &first_b, 3, 16);
}

static void test_pages(void) {
    start_host(2);
    s2a_coop_enemy_packet a = sample(1, 1, 1, 16);
    s2a_coop_enemy_entry local[16] = {0};
    for (int i = 0; i < 16; i++) {
        local[i].hash = i + 1;
        local[i].damage = i + 1;
        a.e[i] = (s2a_coop_enemy_entry){.hash = 0x84000001u + i, .damage = i + 17, .flags = 11};
    }
    a.count = 16;
    s2a_coop_net_set_enemies(local, 16);
    for (int i = 0; i < 2; i++) {
        a.seq++;
        a.names[0] = (s2a_coop_spawn_name){.id = a.e[2*i].hash, .name = "Enemy_A"};
        a.names[1] = (s2a_coop_spawn_name){.id = a.e[2*i+1].hash, .name = "Enemy_B"};
        receive(1, &a);
    }
    uint32_t seen = 0, names = 0;
    for (int i = 0; i < 2; i++) {
        sent_count = 0;
        send_frame();
        s2a_coop_enemy_packet pa = sent_to(1), pb = sent_to(2);
        REQUIRE(!pa.names[0].id && !pa.names[1].id);
        REQUIRE(pa.count == 16 && pb.count == 16);
        for (int j = 0; j < 16; j++) {
            REQUIRE(pa.e[j].hash >= 1 && pa.e[j].hash <= 16);
            uint32_t value = pb.e[j].damage;
            REQUIRE(value >= 1 && value <= 32);
            REQUIRE(pb.e[j].hash == (value <= 16 ? value : 0x84000000u + value - 16));
            seen |= 1u << (value - 1);
        }
        for (int j = 0; j < 2; j++) {
            uint32_t index = pb.names[j].id - 0x84000001u;
            REQUIRE(index < 4 && !strcmp(pb.names[j].name, index % 2 ? "Enemy_B" : "Enemy_A"));
            names |= 1u << index;
        }
    }
    REQUIRE(seen == UINT32_MAX && names == 15);
    puts("SWCE pages 32/32 entries, 4/4 names");
}

int main(void) {
    test_receive();
    test_downlink();
    test_pages();
    puts("✓ t_s2a_coop_net_enemy（来源、乱序、席位复用、分端伤害和轮换）");
    return 0;
}
