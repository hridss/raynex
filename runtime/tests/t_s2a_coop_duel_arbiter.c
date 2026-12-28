// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D3 房主姿态裁决单测：POSE 几何扫掠→房主队列、盾正/背面、区域/装备不符、缺失/过期、重复实例、跨窗口。
#include "../src/s2a_coop_duel_arbiter.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)
#define MS(x) ((uint64_t)(x))

static void setup(s2a_coop_duel_host *h, s2a_coop_duel_arbiter *a) {
    s2a_duel_cfg cf;
    s2a_duel_cfg_default(&cf);
    s2a_coop_duel_host_init(h, &cf, 77, 1, 0xa553aa86u, 1, 1, 30, 100, 0);
    s2a_duel_msg m;
    s2a_coop_duel_host_announce_ready(h, &m, 0);
    s2a_coop_duel_host_confirm_ready(h, 1, 0, NULL, NULL);
    s2a_coop_duel_host_commit(h, MS(3000));
    s2a_coop_duel_arbiter_init(a, h);
}

static void pose(s2a_duel_msg *m, uint32_t instance, uint16_t anim, uint16_t flags, const float foot[3],
                 const float root[3], const float tip[3], const float facing[3]) {
    memset(m, 0, sizeof *m);
    m->sample_seq = 1; m->ext_instance = instance; m->area = 0xa553aa86u; m->equip_set = 1; m->anim = anim;
    m->flags = flags;
    memcpy(m->foot, foot, 12), memcpy(m->root, root, 12), memcpy(m->tip, tip, 12), memcpy(m->facing, facing, 12);
}

int main(void) {
    s2a_coop_duel_host h;
    s2a_coop_duel_arbiter a;
    setup(&h, &a);
    // 席位0（主）在 z=-2，面向 +z；席位1（客）在原点，面向 -z
    const float f0[3] = {0, 0, -2}, fac0[3] = {0, 0, 1};
    const float f1[3] = {0, 0, 0}, fac1[3] = {0, 0, -1};
    float seg0r[3] = {0, 2.5f, -2}, seg0t[3] = {0, 3.0f, -2};   // 主先待机（远离）
    s2a_duel_msg m;
    pose(&m, 1, 0, 0, f0, seg0r, seg0t, fac0);
    CHECK(s2a_coop_duel_arbiter_pose(&a, 0, &m, 100, MS(3500)) == 0, "待机姿态不判分");
    pose(&m, 1, 0, 0, f1, seg0r, seg0t, fac1);
    CHECK(s2a_coop_duel_arbiter_pose(&a, 1, &m, 100, MS(3500)) == 0, "客待机姿态收到");

    // 客（seat1）挥砍穿过席位0的胶囊：刀段沿 z 从 -1.0 扫到 -2.0，x=0，y=0.6..1.2
    // 先喂一帧刀在远处，再喂一帧刀穿过目标，检查 4 步扫掠命中
    pose(&m, 10, 1, 1, f1, (float[3]){0, 0.6f, -0.5f}, (float[3]){0, 1.2f, -0.5f}, fac1);
    CHECK(s2a_coop_duel_arbiter_pose(&a, 1, &m, 101, MS(3600)) == 0, "第一帧未接触");
    pose(&m, 10, 1, 1, f1, (float[3]){0, 0.6f, -2.0f}, (float[3]){0, 1.2f, -2.0f}, fac1);
    CHECK(s2a_coop_duel_arbiter_pose(&a, 1, &m, 102, MS(3700)) == 2, "扫掠穿过 → 命中入队");
    CHECK(a.contacts == 1 && h.pend_n == 1, "房主队列有 1 条命中");
    s2a_coop_duel_host_commit(&h, MS(3700));
    CHECK(h.out_n == 1 && h.out[0].verdict == 2 && h.out[0].hp_after == 10, "房主结算命中 12→10");
    // 同一动作实例再喂不重复
    pose(&m, 10, 1, 1, f1, (float[3]){0, 0.6f, -2.0f}, (float[3]){0, 1.2f, -2.0f}, fac1);
    CHECK(s2a_coop_duel_arbiter_pose(&a, 1, &m, 103, MS(3800)) == 0 && a.contacts == 1, "同实例只结算一次");

    // 盾牌正面格挡：席位0 举盾（flags bit1）面向 +z，客在 +z 方向攻击（换位置）
    setup(&h, &a);
    const float fa[3] = {0, 0, 2}, faca[3] = {0, 0, -1};   // 客在 +z，面向 -z
    const float fb[3] = {0, 0, 0}, facb[3] = {0, 0, 1};    // 主在原点，面向 +z（朝客）
    pose(&m, 1, 0, 2, fb, (float[3]){5, 2, 0}, (float[3]){5, 3, 0}, facb);
    CHECK(s2a_coop_duel_arbiter_pose(&a, 0, &m, 100, 3500) == 0, "主举盾待机");
    pose(&m, 5, 1, 1, fa, (float[3]){0, 0.6f, 2.5f}, (float[3]){0, 1.2f, 2.5f}, faca);
    CHECK(s2a_coop_duel_arbiter_pose(&a, 1, &m, 101, 3600) == 0, "客首帧");
    pose(&m, 5, 1, 1, fa, (float[3]){0, 0.6f, 0.0f}, (float[3]){0, 1.2f, 0.0f}, faca);
    CHECK(s2a_coop_duel_arbiter_pose(&a, 1, &m, 102, 3700) == 1 && a.blocks == 1, "正面举盾 → 格挡入队");
    s2a_coop_duel_host_commit(&h, 3700);
    CHECK(h.out_n == 1 && h.out[0].verdict == 1 && h.out[0].hp_after == 12 && h.duel.hp[0] == 12, "格挡 0 点");
    // 背面：主面向 -z（背对客）
    setup(&h, &a);
    pose(&m, 1, 0, 2, fb, (float[3]){5, 2, 0}, (float[3]){5, 3, 0}, (float[3]){0, 0, -1});
    s2a_coop_duel_arbiter_pose(&a, 0, &m, 100, 3500);
    pose(&m, 6, 1, 1, fa, (float[3]){0, 0.6f, 2.5f}, (float[3]){0, 1.2f, 2.5f}, faca);
    s2a_coop_duel_arbiter_pose(&a, 1, &m, 101, 3600);
    pose(&m, 6, 1, 1, fa, (float[3]){0, 0.6f, 0.0f}, (float[3]){0, 1.2f, 0.0f}, faca);
    CHECK(s2a_coop_duel_arbiter_pose(&a, 1, &m, 102, 3700) == 2 && a.blocks == 0, "背后举盾不格挡 → 命中");

    // 区域/装备不符丢弃；过期目标姿态不判；非挥砍不判
    setup(&h, &a);
    pose(&m, 1, 0, 0, fb, seg0r, seg0t, facb);
    s2a_coop_duel_arbiter_pose(&a, 0, &m, 100, 3500);
    pose(&m, 7, 1, 1, fa, (float[3]){0, 0.6f, 2.5f}, (float[3]){0, 1.2f, 2.5f}, faca);
    m.area = 0x12345678u;
    CHECK(s2a_coop_duel_arbiter_pose(&a, 1, &m, 101, 3600) == -1 && a.dropped_invalid == 1, "区域不符丢弃");
    m.area = 0xa553aa86u; m.equip_set = 2;
    CHECK(s2a_coop_duel_arbiter_pose(&a, 1, &m, 101, 3600) == -1, "装备集不符丢弃");
    m.equip_set = 1; m.foot[0] = NAN;
    CHECK(s2a_coop_duel_arbiter_pose(&a, 1, &m, 101, 3600) == -1, "非有限值丢弃");
    // 目标姿态过期：新开一场只喂客姿态，喂很晚 tick
    setup(&h, &a);
    pose(&m, 8, 1, 1, fa, (float[3]){0, 0.6f, 2.5f}, (float[3]){0, 1.2f, 2.5f}, faca);
    CHECK(s2a_coop_duel_arbiter_pose(&a, 1, &m, 100, 3500) == 0 && a.dropped_stale >= 1, "目标姿态缺失不判分");
    // 时间窗外不入队（由 host_queue_contact 拦截）
    setup(&h, &a);
    pose(&m, 1, 0, 0, fb, seg0r, seg0t, facb);
    s2a_coop_duel_arbiter_pose(&a, 0, &m, 100, 3500);
    pose(&m, 9, 1, 1, fa, (float[3]){0, 0.6f, 2.5f}, (float[3]){0, 1.2f, 2.5f}, faca);
    s2a_coop_duel_arbiter_pose(&a, 1, &m, 101, 3600);
    pose(&m, 9, 1, 1, fa, (float[3]){0, 0.6f, 0.0f}, (float[3]){0, 1.2f, 0.0f}, faca);
    CHECK(s2a_coop_duel_arbiter_pose(&a, 1, &m, 2790, 90000) == 0 && h.pend_n == 0, "截止 tick 及之后不判分");

    if (fails) { printf("✗ t_s2a_coop_duel_arbiter：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_duel_arbiter\n");
    return 0;
}
