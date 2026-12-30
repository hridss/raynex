// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include <assert.h>
#include <stdint.h>
#include "../sites.h"
#define s2a_coop_net_remote_anim fixture_peer_anim
#define s2a_coop_net_remote_astree fixture_peer_tree
#define s2a_coop_net_remote_equip fixture_peer_equip
static uint64_t fixture_string_vt;
static void fixture_play(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, float, float);
static uint64_t fixture_stop(uint64_t, uint64_t, uint64_t, uint64_t);
static uint64_t fixture_sync(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
#undef A_SAFESTRING_VT_SLOT
#undef A_PLAY_AS
#undef A_STOP_AS
#undef A_AS_SYNC_LAYER
#define A_SAFESTRING_VT_SLOT ((uintptr_t)&fixture_string_vt)
#define A_PLAY_AS ((uintptr_t)fixture_play)
#define A_STOP_AS ((uintptr_t)fixture_stop)
#define A_AS_SYNC_LAYER ((uintptr_t)fixture_sync)
#include "../adapter.c"

void coop_hud_publish(const coop_hud *frame) { (void)frame; }

// 模拟同步创建后可读的 AS 槽表。只有收到播放调用才有实例，层同步本身不能创建实例。
static s2a_coop_as_tree peer_tree;
static s2a_coop_equip peer_equip;
static int tree_age;
static int starts[2][S2A_COOP_ASTREE_N], blends[2][S2A_COOP_ASTREE_N], locks[S2A_COOP_ASTREE_N];

int fixture_peer_anim(int *anim, int *seq, int *upper, int *useq, int *face) {
    *anim = COOP_ANIM_WAIT;
    *seq = *upper = *useq = *face = 0;
    return 1;
}
int fixture_peer_tree(s2a_coop_as_tree *out, int *age) {
    *out = peer_tree;
    *age = tree_age;
    return 1;
}
int fixture_peer_equip(s2a_coop_equip *out) {
    *out = peer_equip;
    return 1;
}

static float *upper_weight(uint64_t actor) {
    return (float *)(uintptr_t)(as_layer_rec(actor, 1, 0) + 0x10);
}

static void pose_controller(uint64_t actor) {
    uint64_t as = actor + 0x800, slots = as + 0x200;
    memset((void *)(uintptr_t)actor, 0, 0x2000);
    *(uint8_t *)(uintptr_t)(actor + PROC_STATE) = 1;
    st64(actor + ACTOR_AS, as);
    st64(as + 0xe0, 1);
    st64(as + 0xe8, as + 0x180);
    memset((void *)(uintptr_t)(as + ASIN_MAP), 0xff, ASIN_KINDS);
    *(uint8_t *)(uintptr_t)(as + ASIN_MAP) = 0;
    st64(as + 0xb8, S2A_COOP_AS_SLOTS);
    st64(as + 0xc0, slots);
    for (unsigned i = 0; i < S2A_COOP_AS_SLOTS; ++i) {
        st64(slots + 0x50 * i + 0x20, S2A_COOP_AS_LAYERS);
        st64(slots + 0x50 * i + 0x28, as + 0x400 + 0x200 * i);
    }
    *upper_weight(actor) = 1.0f;
}

static void fixture_play(uint64_t as, uint64_t name, uint64_t slot, uint64_t layer,
                         uint64_t morph, float a, float b) {
    uint64_t actor = as - 0x800, rec = as_layer_rec(actor, slot, layer);
    assert(rec && a == -1 && b == -1);
    int k = actor != g_p2_actor, i = slot * S2A_COOP_AS_LAYERS + layer;
    starts[k][i]++;
    blends[k][i] = (int)morph;
    st64(rec, rec + 0x20);
    st64(rec + 0x18, rec + 0x40);
    st64(rec + 0x30, rec + 0x50);
    snprintf((char *)(uintptr_t)(rec + 0x50), 64, "%s", (char *)(uintptr_t)ld64(name + 8));
}
static uint64_t fixture_stop(uint64_t as, uint64_t slot, uint64_t layer, uint64_t fade) {
    assert(fade == 1);
    st64(as_layer_rec(as - 0x800, slot, layer) + 0x18, 0);
    return 1;
}
static uint64_t fixture_sync(uint64_t dst, uint64_t src, uint64_t sd, uint64_t ss, uint64_t ld, uint64_t ls) {
    assert(src == ld64(g_p2_actor + ACTOR_AS));
    if (dst != src) {
        assert(sd == ss && ld == ls);
        assert(!strcmp(as_layer_name(as_layer_rec(dst - 0x800, sd, ld)),
                       as_layer_name(as_layer_rec(src - 0x800, ss, ls))));
        locks[sd * S2A_COOP_AS_LAYERS + ld]++;
    }
    return 1;
}

static void pose_tick(void) {
    s2a_coop_as_tree tree;
    const char *upper;
    bool use_tree = avatar_anim_tick(0, &tree, &upper);
    g_pup_gap_ns = coop_mono_ns();   // 只挂测试指定的上衣
    avatar_puppets_tick(0, use_tree ? &tree : NULL, upper);
    ++g_frames;
}

int main(void) {
    static char names[1024] = "SWASTREE1\n\nIdle\nTop\nWaitUpper\nMoveUpper\nBowCharge\nSquatWaitUpper\n";
    size_t n = strlen(names);
    for (unsigned i = 7; i < S2A_COOP_AS_NAME_COUNT + S2A_COOP_AS_STRING_COUNT; i++) names[n++] = '\n';
    assert(s2a_coop_astree_load_text(names, n, 0));
    s2a_coop_anim_set_policy(&g_botw_anim_policy);
    g_ws = 0x5000;
    g_wb = (uintptr_t)calloc(1, g_ws);
    assert(g_wb);
    g_p2_mem = g_wb + 0x4000;
    uint64_t body = g_wb, coat = body + 0x2000;
    peer_tree = (s2a_coop_as_tree){.flags=S2A_COOP_ASTREE_VALID, .as={[0]=1, [3]=2, [4]=3}, .f={2.5f}};
    peer_equip.gear[0] = (s2a_coop_gear){.name="Weapon_Lsword_Test", .bone=7};
    g_p2_actor = body;
    pose_controller(body);
    // 1.9.0 在状态 0 已分配槽表，进入状态 1 时清槽。创建阶段的播放不会保留。
    *(uint8_t *)(uintptr_t)(body + PROC_STATE) = 0;
    g_p2_frame = g_frames = 1;
    for (int i = 0; i < 8; i++) pose_tick();
    assert(!starts[0][0]);
    pose_controller(body);
    pose_tick();
    assert(starts[0][0] == 1 && starts[0][3] == 1 && starts[0][4] == 1);
    assert(*upper_weight(body) == 0);
    assert(!strcmp(as_layer_name(as_layer_rec(body, 1, 1)), "CoopArmLsword"));

    // 上衣在动作树进入稳定态后才出现，控制器又晚一帧。无需对端再次走动。
    g_armor_pup[1] = (av_pup){.actor=coat, .name="Dm_CoopA_Armor_Default_Upper"};
    pose_tick();
    assert(!starts[1][0]);
    pose_controller(coat);
    *(uint8_t *)(uintptr_t)(coat + PROC_STATE) = 0;
    pose_tick();
    pose_tick();
    assert(!starts[1][0]);
    pose_controller(coat);
    pose_tick();
    assert(starts[1][0] == 1 && starts[1][3] == 1 && starts[1][4] == 1);
    assert(!strcmp(as_layer_name(as_layer_rec(coat, 1, 1)), "CoopArmLsword"));
    assert(*upper_weight(coat) == 0);
    assert(locks[0] && locks[3] && locks[4]);
    assert(*(float *)(uintptr_t)asin_slot(asin_holder(coat), 0) == 2.5f);
    assert(!blends[0][0] && !blends[1][0]);
    for (int i = 0; i < 125; i++) pose_tick();
    assert(starts[0][0] == 1 && starts[1][0] == 1);
    ++peer_tree.seq[0];
    pose_tick();
    assert(starts[0][0] == 2 && starts[1][0] == 2 && blends[0][0] && blends[1][0]);
    assert(starts[0][3] == 1 && starts[1][3] == 1);

    // 不改变网络动作序号。收剑、换单手剑和换枪只更新持握层。
    peer_equip.gear[0].bone = 5;
    pose_tick();
    assert(*upper_weight(body) == 1 && *upper_weight(coat) == 1);
    assert(!strcmp(as_layer_name(as_layer_rec(body, 1, 1)), "WaitUpper"));
    peer_equip.gear[0] = (s2a_coop_gear){.name="Weapon_Sword_Test", .bone=1};
    pose_tick();
    assert(*upper_weight(body) == 0 && *upper_weight(coat) == 0);
    assert(!strcmp(as_layer_name(as_layer_rec(body, 1, 1)), "CoopArmSword"));
    strcpy(peer_equip.gear[0].name, "Weapon_Spear_Test");
    pose_tick();
    pose_tick();
    assert(!strcmp(as_layer_name(as_layer_rec(coat, 1, 1)), "CoopArmSpear"));
    assert(starts[0][4] == 4 && starts[1][4] == 4 && starts[0][3] == 1 && starts[1][3] == 1);
    // 上衣未能取得实例时保留基础层，仍在播的本体不受影响。
    uint64_t upper = as_layer_rec(coat, 1, 1);
    st64(upper + 0x18, 0);
    pose_tick();
    assert(*upper_weight(body) == 0 && *upper_weight(coat) == 1);
    ++peer_tree.seq[4];
    pose_tick();
    assert(*upper_weight(coat) == 0 && starts[1][4] == 5);
    peer_tree.as[4] = 0;
    pose_tick();
    assert(*upper_weight(body) == 1 && *upper_weight(coat) == 1);
    peer_tree.as[4] = 4;
    peer_equip.gear[0] = (s2a_coop_gear){0};
    peer_equip.gear[2] = (s2a_coop_gear){.name="Weapon_Bow_Test", .bone=2};
    pose_tick();
    assert(*upper_weight(body) == 0 && *upper_weight(coat) == 0);
    peer_tree.as[4] = 6;
    pose_tick();
    assert(*upper_weight(body) == 1 && *upper_weight(coat) == 1);
    // 拉弓动作可先于装备更新到达。结束时保留游戏自己设定的混合权重。
    peer_equip.gear[2].bone = 5;
    peer_tree.as[4] = 5;
    *upper_weight(body) = 0.75f;
    pose_tick();
    assert(*upper_weight(body) == 0 && *upper_weight(coat) == 0);
    *upper_weight(coat) = 0.5f;
    peer_tree.as[4] = 3;
    pose_tick();
    assert(*upper_weight(body) == 0.75f && *upper_weight(coat) == 0.5f);
    peer_equip.gear[2].bone = 2;
    pose_tick();

    // 换装只让新件从当前姿势开始，旧件已被游戏回收，新件复用其地址。
    *(uint8_t *)(uintptr_t)(coat + PROC_STATE) = 3;
    av_pup_drop(0, &g_armor_pup[1]);
    pose_controller(coat);
    g_armor_pup[1].actor = coat;
    strcpy(g_armor_pup[1].name, "Dm_CoopA_Armor_Default_Upper");
    pose_tick();
    assert(starts[0][0] == 2 && starts[1][0] == 3 && !blends[1][0]);
    assert(*upper_weight(body) == 0 && *upper_weight(coat) == 0);
    assert(!strcmp(as_layer_name(as_layer_rec(coat, 1, 1)), "CoopArmBow"));

    // 同一地址在读档后复用，收到的动作和序号都不变。
    avatar_forget(0, "复用", 0);
    g_p2_actor = body;
    g_p2_frame = g_frames;
    pose_controller(body);
    pose_tick();
    assert(starts[0][0] == 3 && !blends[0][0]);
    assert(*upper_weight(body) == 0);
    tree_age = 1000;
    pose_tick();
    assert(*upper_weight(body) == 1);
    assert(!strcmp(as_layer_name(as_layer_rec(body, 0, 0)), "CoopWait"));
    assert(!*as_layer_name(as_layer_rec(body, 1, 1)));
    assert(!strcmp(as_layer_name(as_layer_rec(body, 1, 0)), "CoopArmBow"));
    pose_controller(coat);
    g_armor_pup[1] = (av_pup){.actor=coat, .name="Dm_CoopA_Armor_Default_Upper"};
    pose_tick();
    assert(!strcmp(as_layer_name(as_layer_rec(coat, 1, 0)), "CoopArmBow"));
    assert(starts[0][0] == 4 && starts[1][0] == 4);
    peer_equip.gear[2].bone = 5;
    pose_tick();
    assert(!strcmp(as_layer_name(as_layer_rec(body, 1, 0)), "CoopWait"));
    assert(!strcmp(as_layer_name(as_layer_rec(coat, 1, 0)), "CoopWait"));
    avatar_forget(0, "结束", 0);
    free((void *)(uintptr_t)g_wb);
    g_wb = g_ws = g_p2_mem = g_pup_gap_ns = 0;
    g_frames = g_p2_frame = 0;
    puts("ok   替身和护甲首帧动作、持握层与权重恢复、同招重启、同址复用和分类回退");
    return 0;
}
