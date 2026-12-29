// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W 线事件桥单测：发送侧校验/编码/去重/代次清空/失败计数，落地侧增量读取 GONE、W6 键、共享背包。
#include "../src/s2a_coop_w_bridge.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

typedef struct {
    uint16_t type;
    int len;
    uint8_t data[128];
} frame;
static frame g_frames[64];
static int g_n;
static int g_reject;

static int cap_send(uint16_t type, const uint8_t *data, int len) {
    if (g_reject || g_n >= 64 || len <= 0 || len > (int)sizeof g_frames[0].data) return 0;
    g_frames[g_n].type = type;
    g_frames[g_n].len = len;
    memcpy(g_frames[g_n].data, data, (size_t)len);
    g_n++;
    return 1;
}

int main(void) {
    s2a_coop_w_sender s;
    s2a_coop_w_sender_init(&s, 100);
    g_n = 0;
    g_reject = 0;

    // SWITCH：首次发送、同状态抑制、状态变化再发、换代次重发
    CHECK(s2a_coop_w_send_switch(&s, cap_send, 0x1111, 7, 1) == 1 && g_n == 1 && g_frames[0].type == S2A_COOP_EV_SWITCH &&
              g_frames[0].len == 12, "SWITCH 首次发送");
    s2a_coop_switch sw;
    CHECK(s2a_coop_switch_decode(g_frames[0].data, 12, &sw) && sw.hash == 0x1111 && sw.area == 7 && sw.on == 1, "SWITCH 线格式往返");
    CHECK(s2a_coop_w_send_switch(&s, cap_send, 0x1111, 7, 1) == 0 && s.suppressed == 1 && g_n == 1, "同状态抑制");
    CHECK(s2a_coop_w_send_switch(&s, cap_send, 0x1111, 7, 0) == 1 && g_n == 2, "状态变化再发");
    s2a_coop_w_sender_generation(&s, 101);
    CHECK(s.sent == 2, "换代次保留计数");
    CHECK(s2a_coop_w_send_switch(&s, cap_send, 0x1111, 7, 0) == 1 && g_n == 3, "换代次清去重表");

    // SWITCH_HIT
    CHECK(s2a_coop_w_send_switch_hit(&s, cap_send, 0x2222, 7, 1) == 1 && g_n == 4 && g_frames[3].type == S2A_COOP_EV_SWITCH_HIT,
          "SWITCH_HIT 发送");
    CHECK(s2a_coop_w_send_switch_hit(&s, cap_send, 0x2222, 7, 1) == 0, "SWITCH_HIT 去重");
    CHECK(s2a_coop_w_send_switch(&s, cap_send, 0, 7, 1) == 0, "非法 hash 拒绝");

    // STORY：去重 + 编码长度
    float pos[3] = {1, 2, 3};
    CHECK(s2a_coop_w_send_story(&s, cap_send, "Demo004_0", "Entry1", pos, 7) == 1 && g_n == 5 &&
              g_frames[4].type == S2A_COOP_EV_STORY && g_frames[4].len == 112, "STORY 发送");
    s2a_coop_story st;
    CHECK(s2a_coop_story_decode(g_frames[4].data, 112, &st) && !strcmp(st.flow, "Demo004_0") && st.area == 7, "STORY 往返");
    CHECK(s2a_coop_w_send_story(&s, cap_send, "Demo004_0", "Entry1", pos, 7) == 0, "STORY 去重");
    CHECK(s2a_coop_w_send_story(&s, cap_send, "Demo004_0", "Entry2", pos, 7) == 1, "STORY 另一入口可发");

    // CHEST_SHUT
    CHECK(s2a_coop_w_send_chest_shut(&s, cap_send, 0x3333, 7, pos, 0) == 1 && g_frames[g_n - 1].type == S2A_COOP_EV_CHEST_SHUT &&
              g_frames[g_n - 1].len == 24, "CHEST_SHUT 发送");
    CHECK(s2a_coop_w_send_chest_shut(&s, cap_send, 0x3333, 7, pos, 0) == 0, "CHEST_SHUT 去重");

    // GATE_RIDE / GATE_LEAVE
    CHECK(s2a_coop_w_send_gate_ride(&s, cap_send, pos, "Demo004_0") == 1 && g_frames[g_n - 1].type == S2A_COOP_EV_GATE_RIDE &&
              g_frames[g_n - 1].len == 44, "GATE_RIDE 发送");
    CHECK(s2a_coop_w_send_gate_leave(&s, cap_send, 7, "MainField") == 1 && g_frames[g_n - 1].type == S2A_COOP_EV_GATE_LEAVE &&
              g_frames[g_n - 1].len == 68, "GATE_LEAVE 发送");
    CHECK(s2a_coop_w_send_gate_leave(&s, cap_send, 0, "MainField") == 0, "GATE_LEAVE 缺 area 拒绝");

    // TREE / TREE_HIT / FIRE / DROP / DROP_GONE / SHAREDINV
    float dir[3] = {0, 1, 0}, from[2] = {4, 5};
    CHECK(s2a_coop_w_send_tree(&s, cap_send, 0x4444, 7, dir, 1) == 1 && g_frames[g_n - 1].type == S2A_COOP_EV_TREE &&
              g_frames[g_n - 1].len == 24, "TREE 发送");
    CHECK(s2a_coop_w_send_tree(&s, cap_send, 0x4444, 7, dir, 1) == 0, "TREE 同 hash 去重");
    CHECK(s2a_coop_w_send_tree_hit(&s, cap_send, 0x4444, 7, 500, from) == 1 && g_frames[g_n - 1].len == 20 &&
              g_frames[g_n - 1].type == S2A_COOP_EV_TREE_HIT, "TREE_HIT 发送");
    CHECK(s2a_coop_w_send_fire(&s, cap_send, 0x5555, 7, pos, 1, S2A_COOP_FIRE_BLUE) == 1 &&
              g_frames[g_n - 1].type == S2A_COOP_EV_FIRE && g_frames[g_n - 1].len == 24, "FIRE 发送");
    CHECK(s2a_coop_w_send_fire(&s, cap_send, 0x5555, 7, pos, 1, S2A_COOP_FIRE_BLUE) == 0, "FIRE 同状态去重");
    CHECK(s2a_coop_w_send_fire(&s, cap_send, 0x5555, 7, pos, 0, 0) == 1, "FIRE 熄灭再发");
    s2a_coop_drop d;
    memset(&d, 0, sizeof d);
    d.id = 0x80000010u; d.area = 7; d.life = 300; strcpy(d.name, "Item_Fruit_A");
    CHECK(s2a_coop_w_send_drop(&s, cap_send, &d) == 1 && g_frames[g_n - 1].type == S2A_COOP_EV_DROP &&
              g_frames[g_n - 1].len == 112, "DROP 发送");
    CHECK(s2a_coop_w_send_drop(&s, cap_send, &d) == 0, "DROP 同 id 去重");
    d.id = 0x80000011u;
    g_reject = 1;
    CHECK(!s2a_coop_w_send_drop(&s, cap_send, &d), "队列满时 DROP 未提交");
    g_reject = 0;
    CHECK(s2a_coop_w_send_drop(&s, cap_send, &d), "入队失败后同一 DROP 可重发");
    d.id = 0x1;
    CHECK(s2a_coop_w_send_drop(&s, cap_send, &d) == 0, "DROP 非法 id 拒绝");
    CHECK(s2a_coop_w_send_drop_gone(&s, cap_send, 0x80000010u, S2A_COOP_DROP_PICKED) == 1 &&
              g_frames[g_n - 1].type == S2A_COOP_EV_DROP_GONE && g_frames[g_n - 1].len == 8, "DROP_GONE 发送");
    s2a_coop_sharedinv si;
    memset(&si, 0, sizeof si);
    si.kind = S2A_COOP_SINV_ITEM; si.delta = 1; strcpy(si.name, "Item_Fruit_A");
    CHECK(s2a_coop_w_send_sharedinv(&s, cap_send, &si) == 1 && g_frames[g_n - 1].type == S2A_COOP_EV_SHAREDINV &&
              g_frames[g_n - 1].len == (int)S2A_COOP_SHAREDINV_SIZE, "SHAREDINV 发送");

    // 回调拒绝：不算成功、记 failed
    uint32_t failed_before = s.failed;
    g_reject = 1;
    CHECK(s2a_coop_w_send_gate_ride(&s, cap_send, pos, "Demo004_0") == 0 && s.failed == failed_before + 1, "回调拒绝计失败");
    g_reject = 0;

    // 落地侧：增量取 GONE / 进度键 / 共享背包，代次变化从头
    s2a_coop_events_apply a;
    s2a_coop_events_apply_init(&a, 4, 9);
    s2a_coop_w_land l;
    s2a_coop_w_land_init(&l, 9);
    s2a_coop_gone g;
    memset(&g, 0, sizeof g);
    strcpy(g.flag, "MainField_Enemy_Chuchu_01");
    uint8_t gb[S2A_COOP_GONE_SIZE];
    s2a_coop_gone_encode(&g, gb);
    uint64_t now = 1000;
    CHECK(s2a_coop_events_apply_event(&a, S2A_COOP_EV_GONE, gb, sizeof gb, 0, now) == 1, "apply 记入 GONE");
    s2a_coop_gone outg[2];
    CHECK(s2a_coop_w_land_take_gone(&l, &a, outg, 2) == 1 && !strcmp(outg[0].flag, g.flag), "落地取到 GONE");
    CHECK(s2a_coop_w_land_take_gone(&l, &a, outg, 2) == 0, "已取的 GONE 不重复");

    // 进度键：经 STORY 事件记入
    s2a_coop_story st2;
    memset(&st2, 0, sizeof st2);
    strcpy(st2.flow, "Demo004_0"); strcpy(st2.entry, "Entry1"); st2.area = 9;
    uint8_t sb[112];
    s2a_coop_story_encode(&st2, sb);
    CHECK(s2a_coop_events_apply_event(&a, S2A_COOP_EV_STORY, sb, sizeof sb, 0, now) == 1, "apply 记入 STORY");
    char keys[4][S2A_COOP_PROG_KEY];
    int kn = s2a_coop_w_land_take_prog(&l, &a, keys, 4);
    CHECK(kn >= 1 && strstr(keys[0], "story:Demo004_0/Entry1"), "落地取到 W6 进度键");
    CHECK(s2a_coop_w_land_take_prog(&l, &a, keys, 4) == 0, "已取的进度键不重复");

    // 共享背包变化检测
    s2a_coop_sharedinv si2;
    memset(&si2, 0, sizeof si2);
    si2.kind = S2A_COOP_SINV_ITEM; si2.delta = 2; strcpy(si2.name, "Item_Fruit_A");
    uint8_t sib[S2A_COOP_SHAREDINV_SIZE];
    s2a_coop_sharedinv_encode(&si2, sib);
    CHECK(s2a_coop_events_apply_event(&a, S2A_COOP_EV_SHAREDINV, sib, sizeof sib, 0, now) == 1, "apply 记入 SHAREDINV");
    s2a_coop_inv_slot slots[8];
    int sn = -1;
    CHECK(s2a_coop_w_land_sync_inv(&l, &a, slots, 8, &sn) == 1 && sn >= 1 && slots[0].count == 2, "落地同步共享背包");
    CHECK(s2a_coop_w_land_sync_inv(&l, &a, slots, 8, &sn) == 0, "无变化不重复同步");

    // 换代次：apply 与 land 同步后从头计
    s2a_coop_events_apply_generation(&a, 10);
    memset(&g, 0, sizeof g);
    strcpy(g.flag, "MainField_Enemy_Chuchu_02");
    s2a_coop_gone_encode(&g, gb);
    CHECK(s2a_coop_events_apply_event(&a, S2A_COOP_EV_GONE, gb, sizeof gb, 0, now) == 1, "新代记入 GONE");
    CHECK(s2a_coop_w_land_take_gone(&l, &a, outg, 2) == 1 && !strcmp(outg[0].flag, g.flag), "换代后取新 GONE");

    // B4 共享过场：STARTREQ 带起始矩阵、ACK 带 started；非法矩阵/空名不发
    {
        s2a_coop_w_sender s4;
        s2a_coop_w_sender_init(&s4, 200);
        g_n = 0;
        float mtx[12];
        for (int i = 0; i < 12; i++) mtx[i] = 0;
        mtx[0] = mtx[5] = mtx[10] = 1;
        mtx[3] = 12.0f; mtx[11] = -4.0f;
        CHECK(s2a_coop_w_send_story_req(&s4, cap_send, "Demo001_0", mtx) == 1 && g_n == 1 &&
                  g_frames[0].type == S2A_COOP_EV_STORYREQ && g_frames[0].len == 96,
              "STORYREQ 96 字节");
        s2a_coop_story_req rq;
        CHECK(s2a_coop_story_req_decode(g_frames[0].data, (size_t)g_frames[0].len, &rq) == 1 &&
                  !strcmp(rq.flow, "Demo001_0") && rq.m[3] == 12.0f && rq.m[11] == -4.0f,
              "STORYREQ 往返");
        CHECK(s2a_coop_w_send_story_req(&s4, cap_send, "", mtx) == 0, "空过场名不发 STORYREQ");
        float bad[12];
        memcpy(bad, mtx, sizeof bad);
        bad[3] = 1.0f / 0.0f;
        CHECK(s2a_coop_w_send_story_req(&s4, cap_send, "Demo001_0", bad) == 0, "非法矩阵不发 STORYREQ");

        g_n = 0;
        CHECK(s2a_coop_w_send_story_ack(&s4, cap_send, "Demo001_0", "Demo001_0_0", 1) == 1 && g_n == 1 &&
                  g_frames[0].type == S2A_COOP_EV_STORY_ACK && g_frames[0].len == 100,
              "STORY_ACK 100 字节");
        s2a_coop_story_ack ak;
        CHECK(s2a_coop_story_ack_decode(g_frames[0].data, (size_t)g_frames[0].len, &ak) == 1 && ak.started == 1 &&
                  !strcmp(ak.entry, "Demo001_0_0"),
              "STORY_ACK 往返（started=1）");
        CHECK(s2a_coop_w_send_story_ack(&s4, cap_send, "Demo001_0", "Demo001_0_0", 0) == 1 &&
                  s2a_coop_story_ack_decode(g_frames[1].data, (size_t)g_frames[1].len, &ak) == 1 && ak.started == 0,
              "STORY_ACK 未启动");
        g_reject = 1;
        CHECK(s2a_coop_w_send_story_ack(&s4, cap_send, "Demo001_0", "Demo001_0_0", 1) == 0, "发送队列满计入失败");
        g_reject = 0;
    }

    if (fails) { printf("✗ t_s2a_coop_w_bridge：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_w_bridge\n");
    return 0;
}