// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include <assert.h>
#include <stdint.h>
#include "../sites.h"
#define s2a_coop_net_remote_anim fixture_peer_anim
#define s2a_coop_net_remote_astree fixture_peer_tree
#define s2a_coop_net_remote_equip fixture_peer_equip
#define s2a_coop_net_prepare fixture_prepare
#define s2a_coop_net_stop fixture_net_stop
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
#define s2a_coop_net_remote_aim fixture_peer_aim
#define s2a_coop_net_remote_prev_yaw fixture_prev_yaw
static void fixture_ctor(uint64_t);
static void fixture_bone_name(uint64_t, uint64_t);
static uint64_t fixture_add(uint64_t, uint64_t, uint64_t);
static void fixture_remove(uint64_t, uint64_t);
static uint64_t fixture_bone(uint64_t, uint64_t, uint64_t);
#define A_BMOD_CTOR ((uintptr_t)fixture_ctor)
#define A_BMOD_NAME ((uintptr_t)fixture_bone_name)
#define A_BMOD_ADD ((uintptr_t)fixture_add)
#define A_BMOD_DEL ((uintptr_t)fixture_remove)
#undef A_BONE_MTX
#define A_BONE_MTX ((uintptr_t)fixture_bone)
#include "../adapter.c"

void coop_hud_publish(const coop_hud *frame) { (void)frame; }
void fixture_prepare(void) {}
void fixture_net_stop(void) {}

// 模拟同步创建后可读的 AS 槽表。只有收到播放调用才有实例，层同步本身不能创建实例。
static s2a_coop_as_tree peer_tree;
static s2a_coop_equip peer_equip;
static int tree_age;
static int starts[2][S2A_COOP_ASTREE_N], blends[2][S2A_COOP_ASTREE_N], locks[S2A_COOP_ASTREE_N];
static int move_start_weapon[2];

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
    st64(as + 0xe0, 2);
    st64(as + 0xe8, as + 0x180);
    memset((void *)(uintptr_t)(as + ASIN_MAP), 0xff, ASIN_KINDS);
    *(uint8_t *)(uintptr_t)(as + ASIN_MAP) = 0;
    *(uint8_t *)(uintptr_t)(as + ASIN_MAP + 44) = 1;
    st64(as + 0x188, as + 0x190);
    st64(as + 0x198, as + 0x1b0);
    st64(as + 0x1a0, 48);
    st64(as + 0xb8, S2A_COOP_AS_SLOTS);
    st64(as + 0xc0, slots);
    for (unsigned i = 0; i < S2A_COOP_AS_SLOTS; ++i) {
        st64(slots + 0x50 * i + 0x20, S2A_COOP_AS_LAYERS);
        st64(slots + 0x50 * i + 0x28, as + 0x400 + 0x200 * i);
    }
    *upper_weight(actor) = 1.0f;
}

static void set_instance(uint64_t rec, const char *name) {
    st64(rec, rec + 0x20);
    st64(rec + 0x18, rec + 0x40);
    st64(rec + 0x30, rec + 0x50);
    snprintf((char *)(uintptr_t)(rec + 0x50), 64, "%s", name);
}
static void fixture_play(uint64_t as, uint64_t name, uint64_t slot, uint64_t layer,
                         uint64_t morph, float a, float b) {
    uint64_t actor = as - 0x800, rec = as_layer_rec(actor, slot, layer);
    assert(rec && a == -1 && b == -1);
    int k = actor != g_p2_actor, i = slot * S2A_COOP_AS_LAYERS + layer;
    starts[k][i]++;
    blends[k][i] = (int)morph;
    set_instance(rec, (const char *)(uintptr_t)ld64(name + 8));
    if (i == 4 && !strcmp(as_layer_name(rec), "MoveUpper"))
        move_start_weapon[k] = s2a_coop_astree_index_string(asin_str(asin_slot(as, 44)));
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
    g_pup_gap_ns = coop_mono_ns();   // 只挂测试指定的护甲
    avatar_puppets_tick(0, use_tree ? &tree : NULL, upper);
    ++g_frames;
}

// 合成 1.9.0 的 NPC 输入更新。原函数每次把 Weapon 清空，执行完才读取移动变体。
static unsigned npc_calls;
static uint64_t npc_clear_weapon(uint64_t actor) {
    ++npc_calls;
    asin_set_str(asin_slot(asin_holder(actor), 44), "");
    return actor + 17;
}

static int contains(const s2a_mod_mem *m, uint64_t p, size_t n) {
    return p >= m->win_base && p + n > p && p + n <= m->win_base + m->win_size;
}
static int read_mem(const s2a_mod_mem *m, uint64_t p, void *out, size_t n) {
    assert(contains(m, p, n));
    memcpy(out, (void *)p, n);
    return 1;
}
static int write_mem(const s2a_mod_mem *m, uint64_t p, const void *data, size_t n) {
    assert(contains(m, p, n));
    memcpy((void *)p, data, n);
    return 1;
}

typedef uint64_t (*npc_update)(uint64_t);
static int post_weapon(npc_update update, uint64_t actor) {
    unsigned before = npc_calls;
    assert(update(actor) == actor + 17 && npc_calls == before + 1);
    const char *name = asin_str(asin_slot(asin_holder(actor), 44));
    int index = s2a_coop_astree_index_string(name);
    assert(index || !*name);
    return index;
}

// 1.9.0 通用修饰器在动画后右乘骨骼局部矩阵。替身朝世界 +X，骨骼另绕局部 Z 转 90°。
// 固定轴、直接拿目标角作节点角、忘记撤上帧旋转都会改变测得的单位向量。
static const float actor_basis[12] = {0,0,1,4, 0,1,0,5, -1,0,0,6};
static const float spine_basis[12] = {0,-1,0,1, 1,0,0,2, 0,0,1,3};
static int wire_pitch, wire_yaw, wire_flags, aim_received;
static int have_spine = 1, linked;
static uint64_t modifier[4], owners[4];

int fixture_peer_aim(int *pitch, int *yaw, int *flags) {
    *pitch = wire_pitch;
    *yaw = wire_yaw;
    *flags = wire_flags;
    return aim_received;
}

static int previous_yaw, have_previous;

int fixture_prev_yaw(int *yaw) {
    *yaw = have_previous ? previous_yaw : 0;
    return have_previous;
}

static void fixture_ctor(uint64_t node) {
    assert(in_window(node, 0x140) && !ld64(node));
    st64(node, 1);
}

static void fixture_bone_name(uint64_t node, uint64_t name) {
    assert(ld64(node) == 1 && !strcmp((const char *)ld64(name + 8), "Spine_1"));
    st64(node, name);
}

static uint64_t fixture_add(uint64_t actor, uint64_t node, uint64_t flags) {
    int i = 0;
    while (i < 4 && owners[i] != actor) i++;
    assert(i < 4 && !modifier[i] && !flags && ld64(node) > 1);
    for (int k = 0; k < 4; k++) assert(modifier[k] != node);
    modifier[i] = node;
    *(uint8_t *)(node + 8) = 1;
    ++linked;
    return 0;
}

static void fixture_remove(uint64_t node, uint64_t list) {
    int i = 0;
    while (i < 4 && modifier[i] != node) i++;
    assert(i < 4 && list == owners[i] + 0x4d8 && *(uint8_t *)(node + 8));
    *(uint8_t *)(node + 8) = 0;
    modifier[i] = 0;
    --linked;
}

static uint64_t fixture_bone(uint64_t actor, uint64_t mat, uint64_t name) {
    assert(actor == owners[0] && !strcmp((const char *)ld64(name + 8), "Spine_1"));
    if (!have_spine) return 0;
    float m[12];
    mtx_mul(actor_basis, spine_basis, m);
    if (modifier[0]) mtx_mul(m, (float *)(modifier[0] + 0x68), (float *)mat);
    else memcpy((void *)mat, m, sizeof m);
    return 1;
}

static void expect_aim(float pitch, float yaw) {
    assert(linked == 4);
    for (int i = 0; i < 4; i++) {
        float actual[12];
        mtx_mul(spine_basis, (float *)(modifier[i] + 0x68), actual);
        float p = asinf(actual[6]) * 57.29578f, y = atan2f(actual[2], actual[10]) * 57.29578f;
        assert(fabsf(p - pitch) < 0.1f && fabsf(y - yaw) < 0.1f);
        assert(actual[3] == 1 && actual[7] == 2 && actual[11] == 3);
        for (int j = 0; j < 3; j++) {
            float *r = actual + 4 * j;
            assert(fabsf(r[0]*r[0] + r[1]*r[1] + r[2]*r[2] - 1) < 1e-5f);
        }
    }
}

static void check_bow_aim(uint64_t body, uint64_t head, uint64_t coat, uint64_t legs) {
    owners[0] = body;
    owners[1] = head;
    owners[2] = coat;
    owners[3] = legs;
    memcpy((void *)(body + ACTOR_MTX), actor_basis, sizeof actor_basis);
    st64(body + 0x4e0, body);
    aim_received = 1;
    wire_flags = 7;
    wire_pitch = -9;
    wire_yaw = -2;
    pose_tick();
    expect_aim(-6.76f, 2);
    // 整度量化边界。−1 和 0 对应的两个区间在 −0.5° 接壤。
    // 同一包被读两帧，不能用已插值的输出作新输入。下一包稳定后回到整度。
    have_previous = 1;
    previous_yaw = -1;
    wire_yaw = 0;
    for (int i = 0; i < 2; i++) {
        pose_tick();
        expect_aim(-6.76f, 0.5f);
    }
    previous_yaw = 0;
    pose_tick();
    expect_aim(-6.76f, 0);
    wire_yaw = 1;
    pose_tick();
    expect_aim(-6.76f, -0.5f);
    wire_yaw = -3;   // 非相邻档的转向整步生效
    pose_tick();
    expect_aim(-6.76f, 3);
    have_previous = 0;
    wire_yaw = -1;
    pose_tick();
    expect_aim(-6.76f, 1);
    wire_pitch = 0;
    wire_yaw = 3;
    for (int i = 0; i < 8; i++) {
        pose_tick();
        expect_aim(0.90f, -3);
    }
    wire_flags = 5;   // pitch 禁用
    pose_tick();
    expect_aim(0, -3);
    wire_flags = 3;   // yaw 禁用，不能误用方位
    pose_tick();
    expect_aim(0.90f, 0);
    wire_flags = 6;
    pose_tick();
    assert(!linked);
    wire_flags = 7;
    pose_tick();
    guest_frame(g_generation - 1);
    expect_aim(0.90f, -3);
    aim_received = 0;   // 过期或非主替身。即使输出非零也必须撤销。
    pose_tick();
    assert(!linked);
    aim_received = 1;
    ++g_generation;
    pose_tick();
    assert(!linked);
    --g_generation;
    *(uint32_t *)(coat + PROC_ID) = 17;
    pose_tick();
    assert(linked == 3 && !modifier[2]);
    *(uint32_t *)(coat + PROC_ID) = 0;
    pose_tick();
    expect_aim(0.90f, -3);
    have_spine = 0;
    pose_tick();
    assert(!linked);
    have_spine = 1;
    pose_tick();
    expect_aim(0.90f, -3);
    peer_equip.gear[2].bone = 5;
    pose_tick();
    assert(!linked);
    peer_equip.gear[2].bone = 2;
    aim_received = wire_flags = 0;
    pose_tick();
    fprintf(stderr, "Spine_1 body + 3 armor, axes, age, generation, release ok\n");
}

static void moving_grip(void) {
    const size_t size = 0x1800000;
    void *map = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
    assert(map != MAP_FAILED);
    uint64_t base = (uintptr_t)map, main = base + 0x20000;
    s2a_mod_mem mem = {.main_base=main, .main_size=size-0x20000, .win_base=base, .win_size=size,
                       .workspace=base, .workspace_size=0x8000, .text_size=BOTW_VFR_OFF+8,
                       .in_window=contains, .read=read_mem, .write=write_mem};
    *(uint32_t *)(main + BOTW_VFR_OFF) = BOTW_VFR_ORIG;
    // sub sp,sp,#80 / add sp,sp,#80 / ldr x16, .+8 / br x16
    uint32_t code[] = {0xd10143ff, 0x910143ff, 0x58000050, 0xd61f0200};
    uint64_t entry = main + 0x585a3c;
    memcpy((void *)entry, code, sizeof code);
    uint64_t fn = (uintptr_t)npc_clear_weapon;
    memcpy((void *)(entry + sizeof code), &fn, sizeof fn);
    setenv("S2A_COOP_CONFIG", "/dev/null", 1);
    setenv("S2A_COOP_PEER", "127.0.0.1:47000", 1);
    setenv("S2A_COOP_CODE", "fixture", 1);
    char why[160];
    assert(!botw_install(&mem, why, sizeof why));
    assert(!mprotect((void *)main, mem.main_size, PROT_READ | PROT_EXEC));
    npc_update update = (void *)entry;
    uint64_t body = base + 0x8000, coat = base + 0xa000, player = base + 0xc000;
    g_p2_actor = body;
    g_armor_pup[1] = (av_pup){.actor=coat, .name="Dm_CoopA_Armor_Default_Upper"};
    pose_controller(body);
    pose_controller(coat);
    pose_controller(player);
    set_instance(as_layer_rec(player, 0, 0), "Move");
    set_instance(as_layer_rec(player, 1, 0), "Move");
    set_instance(as_layer_rec(player, 1, 1), "MoveUpper");
    asin_set_str(asin_slot(asin_holder(player), 44), "WeaponSpear");
    peer_equip = (s2a_coop_equip){.gear={{.name="Weapon_Spear_Test", .bone=1}}};
    tree_age = 0;
    s2a_coop_as_tree_packet tx = {0}, rx;
    s2a_coop_key key = {0};
    uint8_t packet[S2A_COOP_ASTREE_WIRE];
    assert(local_astree_build(0, player, &tx.t));
    assert(tx.t.as[0] == 257 && tx.t.as[3] == 257 && tx.t.as[4] == 261 && tx.t.str[0] == 125);
    assert(s2a_coop_astree_build(&key, &tx, packet) == sizeof packet);
    assert(s2a_coop_astree_parse(&key, packet, sizeof packet, &rx));
    assert(!memcmp(&tx.t, &rx.t, sizeof tx.t));
    peer_tree = rx.t;
    pose_tick();
    assert(move_start_weapon[0] == 125 && move_start_weapon[1] == 125);
    assert(*upper_weight(body) == 0 && *upper_weight(coat) == 0);
    assert(update(body) == body + 17 && update(coat) == coat + 17 && npc_calls == 2);
    const char *bw = asin_str(asin_slot(asin_holder(body), 44)), *cw = asin_str(asin_slot(asin_holder(coat), 44));
    fprintf(stderr, "Move/Move/MoveUpper kind44 tx=%u rx=%u play=%d/%d w10=%.0f/%.0f postNPC=%d/%d\n",
            tx.t.str[0], rx.t.str[0], move_start_weapon[0], move_start_weapon[1],
            *upper_weight(body), *upper_weight(coat), s2a_coop_astree_index_string(bw), s2a_coop_astree_index_string(cw));
    assert(!strcmp(bw, "WeaponSpear") && !strcmp(cw, "WeaponSpear"));

    // 本机同样在播 MoveUpper。非目标、VFR 在途、控制器更换均不能补写。
    assert(!post_weapon(update, player));
    g_in_frame = 1;
    assert(!post_weapon(update, body));
    g_in_frame = 0;
    assert(post_weapon(update, body) == 125);
    uint64_t holder = asin_holder(body);
    st64(body + ACTOR_AS, asin_holder(player));
    assert(!post_weapon(update, body));
    st64(body + ACTOR_AS, holder);
    uint64_t upper = as_layer_rec(coat, 1, 1);
    st64(upper + 0x18, 0);
    assert(!post_weapon(update, coat));
    set_instance(upper, "MoveUpper");

    // 动作不重启，头、下装晚到一帧，每件分别恢复进入前的权重。
    uint64_t head = base + 0xe000, legs = base + 0x10000;
    pose_controller(head);
    pose_controller(legs);
    *upper_weight(head) = 0.5f;
    *upper_weight(legs) = 0.75f;
    g_armor_pup[0] = (av_pup){.actor=head, .name="Dm_CoopA_Armor_Default_Head"};
    g_armor_pup[2] = (av_pup){.actor=legs, .name="Dm_CoopA_Armor_Default_Lower"};
    int body_starts = starts[0][4], armor_starts = starts[1][4];
    static const struct { const char *name, *gear; int bone, index; } variants[] = {
        {"WeaponSmallSword", "Weapon_Sword_Test", 1, 124},
        {"WeaponLargeSword", "Weapon_Lsword_Test", 7, 122},
        {"WeaponSpear", "Weapon_Spear_Test", 1, 125},
    };
    for (size_t i = 0; i < sizeof variants / sizeof variants[0]; i++) {
        strcpy(peer_equip.gear[0].name, variants[i].gear);
        peer_equip.gear[0].bone = variants[i].bone;
        asin_set_str(asin_slot(asin_holder(player), 44), variants[i].name);
        assert(local_astree_build(0, player, &tx.t));
        assert(s2a_coop_astree_build(&key, &tx, packet) == sizeof packet);
        assert(s2a_coop_astree_parse(&key, packet, sizeof packet, &rx));
        assert(rx.t.str[0] == variants[i].index && rx.t.seq[4] == peer_tree.seq[4]);
        peer_tree = rx.t;
        pose_tick();
        int b = post_weapon(update, body), h = post_weapon(update, head);
        int c = post_weapon(update, coat), l = post_weapon(update, legs);
        fprintf(stderr, "MoveUpper seq=%u rx=%u postNPC body/head/coat/legs=%d/%d/%d/%d\n",
                rx.t.seq[4], rx.t.str[0], b, h, c, l);
        assert(b == variants[i].index && h == b && c == b && l == b);
        assert(starts[0][4] == body_starts && starts[1][4] == armor_starts + 2);
        assert(!*upper_weight(body) && !*upper_weight(head) && !*upper_weight(coat) && !*upper_weight(legs));
    }
    // 保持手持挂点，SWCA 为空时不能猜武器。收刀后也不沿用滞后的 SWCA。
    peer_tree.str[0] = 0;
    pose_tick();
    assert(!post_weapon(update, body) && !post_weapon(update, coat));
    peer_tree.str[0] = 125;
    peer_equip.gear[0].bone = 5;
    pose_tick();
    assert(!post_weapon(update, body) && !post_weapon(update, head));
    assert(*upper_weight(body) == 1 && *upper_weight(coat) == 1);
    assert(*upper_weight(head) == 0.5f && *upper_weight(legs) == 0.75f);
    peer_equip.gear[2] = (s2a_coop_gear){.name="Weapon_Bow_Test", .bone=2};
    peer_tree.str[0] = 118;
    pose_tick();
    assert(!post_weapon(update, body) && !*upper_weight(body));

    // 按 1.9.0 满弓的实际动作树切入。移动持弓、挂回背上、实例不符或换招均不能沿用回写。
    s2a_coop_as_tree walking = peer_tree;
    s2a_coop_as_tree draw = {.flags=S2A_COOP_ASTREE_VALID,
        .as={[0]=377, [1]=345, [3]=377, [4]=10}, .str={118}};
    peer_tree = draw;
    pose_tick();
    assert(!strcmp(as_layer_name(as_layer_rec(body, 1, 1)), "BowCharge"));
    assert(!strcmp(as_layer_name(as_layer_rec(coat, 0, 1)), "TurnAttention"));
    assert(post_weapon(update, body) == 118 && post_weapon(update, coat) == 118);
    assert(post_weapon(update, head) == 118 && post_weapon(update, legs) == 118);
    assert(!post_weapon(update, player));
    check_bow_aim(body, head, coat, legs);
    body_starts = starts[0][4];
    pose_tick();
    assert(starts[0][4] == body_starts && post_weapon(update, body) == 118);
    ++peer_tree.seq[4];
    pose_tick();
    assert(starts[0][4] == body_starts + 1 && post_weapon(update, body) == 118);
    set_instance(as_layer_rec(coat, 0, 1), "WaitAttention");
    assert(!post_weapon(update, coat) && post_weapon(update, body) == 118);
    set_instance(as_layer_rec(coat, 0, 1), "TurnAttention");
    set_instance(as_layer_rec(head, 1, 1), "MoveUpper");
    assert(!post_weapon(update, head));
    *(uint32_t *)(coat + PROC_ID) = 17;
    assert(!post_weapon(update, coat));
    *(uint32_t *)(coat + PROC_ID) = 0;
    peer_equip.gear[2].bone = 5;
    pose_tick();
    assert(!post_weapon(update, body));
    peer_equip.gear[2].bone = 2;
    peer_tree.str[0] = 0;
    pose_tick();
    assert(!post_weapon(update, body));
    // 满弓转身跨周期时玩家会短暂回到单层 WaitAttention。0.0 恢复，但 Weapon 不清空。
    peer_tree = draw;
    float *lower = (float *)(uintptr_t)(as_layer_rec(body, 0, 0) + 0x10);
    *lower = 1;
    pose_tick();
    assert(!*lower && post_weapon(update, body) == 118);
    peer_tree.as[1] = 0;
    pose_tick();
    assert(*lower == 1 && !*as_layer_name(as_layer_rec(body, 0, 1)));
    assert(post_weapon(update, body) == 118 && post_weapon(update, coat) == 118);
    pose_tick();
    assert(*lower == 1 && post_weapon(update, body) == 118);
    peer_tree.as[1] = 345;
    pose_tick();
    assert(!*lower && post_weapon(update, body) == 118);
    peer_tree.as[1] = 257;
    pose_tick();
    assert(*lower == 1 && !post_weapon(update, body));
    peer_tree.as[1] = 0;
    peer_tree.as[0] = 257;
    pose_tick();
    assert(!post_weapon(update, body));
    peer_tree = draw;
    peer_tree.as[4] = 12;
    pose_tick();
    assert(!post_weapon(update, body));
    peer_tree = draw;
    pose_tick();
    assert(post_weapon(update, body) == 118);
    tree_age = 1000;
    pose_tick();
    assert(!post_weapon(update, body) && *upper_weight(body) == 1);
    tree_age = 0;
    peer_tree = walking;
    pose_tick();
    assert(!post_weapon(update, body) && !post_weapon(update, coat));
    peer_equip.gear[2] = (s2a_coop_gear){0};
    peer_equip.gear[0].bone = 1;
    peer_tree.str[0] = 125;
    pose_tick();
    assert(post_weapon(update, coat) == 125);
    // 旧护甲删除到同址新件起姿之间，即便 AS 名和地址都相同也不能写。
    *(uint8_t *)(coat + PROC_STATE) = 3;
    assert(!post_weapon(update, coat));
    *(uint8_t *)(coat + PROC_STATE) = 1;
    *(uint32_t *)(coat + PROC_ID) = 23;
    assert(!post_weapon(update, coat));
    *(uint8_t *)(coat + PROC_STATE) = 3;
    av_pup_drop(0, &g_armor_pup[1]);
    *(uint8_t *)(coat + PROC_STATE) = 1;
    assert(!post_weapon(update, coat));
    g_armor_pup[1] = (av_pup){.actor=coat, .name="Dm_CoopA_Armor_Default_Upper"};
    pose_tick();
    assert(post_weapon(update, coat) == 125);
    tree_age = 1000;
    pose_tick();
    assert(!post_weapon(update, body) && !post_weapon(update, coat));
    assert(*upper_weight(body) == 1 && *upper_weight(legs) == 0.75f);
    tree_age = 0;
    pose_tick();
    assert(post_weapon(update, body) == 125);
    avatar_forget(0, "移动持握结束", 0);
    assert(!post_weapon(update, body) && !post_weapon(update, coat));
    botw_uninstall();

    // 第二局使用新的代码页，保留上一局的入口。NPC 首字冲突不能覆盖，
    // 旧入口即使收到本局同址的持枪替身，也只能调用原函数。
    mem.workspace = base + 0x14000;
    mem.main_base += 0x4000;
    mem.main_size -= 0x4000;
    assert(!mprotect((void *)mem.main_base, mem.main_size, PROT_READ | PROT_WRITE));
    *(uint32_t *)(mem.main_base + BOTW_VFR_OFF) = BOTW_VFR_ORIG;
    uint32_t *other = (void *)(mem.main_base + 0x585a3c);
    *other = 0xd65f03c0;   // ret
    assert(!botw_install(&mem, why, sizeof why));
    assert(*other == 0xd65f03c0);
    assert(!mprotect((void *)mem.main_base, mem.main_size, PROT_READ | PROT_EXEC));
    g_p2_actor = body;
    pose_controller(body);
    pose_tick();
    assert(!strcmp(asin_str(asin_slot(asin_holder(body), 44)), "WeaponSpear"));
    assert(!post_weapon(update, body));
    peer_equip.gear[2] = (s2a_coop_gear){.name="Weapon_Bow_Test", .bone=2};
    peer_tree = draw;
    pose_tick();
    assert(!post_weapon(update, body));
    fprintf(stderr, "NPC original calls=%u, conflicting entry unchanged, old generation ignored\n", npc_calls);
    botw_uninstall();
    assert(!munmap(map, size));
}

int main(void) {
    static char names[1024] = "SWASTREE1\n\nIdle\nTop\nWaitUpper\n\n\nSquatWaitUpper\n";
    size_t n = strlen(names);
    // 只填本例用到的 1.9.0 SWASTREE1 索引，其余仍为空行。
    static const char *const extra[S2A_COOP_AS_NAME_COUNT + S2A_COOP_AS_STRING_COUNT] = {
        [10]="BowCharge", [12]="BowShoot", [257]="Move", [261]="MoveUpper",
        [345]="TurnAttention", [377]="WaitAttention", [S2A_COOP_AS_NAME_COUNT+118]="WeaponBow",
        [S2A_COOP_AS_NAME_COUNT+122]="WeaponLargeSword", [S2A_COOP_AS_NAME_COUNT+124]="WeaponSmallSword",
        [S2A_COOP_AS_NAME_COUNT+125]="WeaponSpear",
    };
    for (unsigned i = 7; i < sizeof extra / sizeof extra[0]; i++)
        n += snprintf(names + n, sizeof names - n, "%s\n", extra[i] ? extra[i] : "");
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
    peer_tree.as[4] = 261;
    peer_equip.gear[0] = (s2a_coop_gear){0};
    peer_equip.gear[2] = (s2a_coop_gear){.name="Weapon_Bow_Test", .bone=2};
    pose_tick();
    assert(*upper_weight(body) == 0 && *upper_weight(coat) == 0);
    peer_tree.as[4] = 6;
    pose_tick();
    assert(*upper_weight(body) == 1 && *upper_weight(coat) == 1);
    // 拉弓动作可先于装备更新到达。结束时保留游戏自己设定的混合权重。
    peer_equip.gear[2].bone = 5;
    peer_tree.as[4] = 10;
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
    // 1.9.0 站立满弓时 0.1 TurnAttention 和 1.1 BowCharge 同时生效。
    tree_age = 0;
    peer_equip.gear[2].bone = 2;
    peer_tree = (s2a_coop_as_tree){.flags=S2A_COOP_ASTREE_VALID,
        .as={[0]=377, [1]=345, [3]=377, [4]=10}, .str={118}};
    float *lower = (float *)(uintptr_t)(as_layer_rec(body, 0, 0) + 0x10);
    float *armor_lower = (float *)(uintptr_t)(as_layer_rec(coat, 0, 0) + 0x10);
    *lower = 1;
    *armor_lower = 0.75f;
    pose_tick();
    assert(!strcmp(as_layer_name(as_layer_rec(body, 0, 1)), "TurnAttention"));
    assert(!strcmp(as_layer_name(as_layer_rec(body, 1, 1)), "BowCharge"));
    assert(!*upper_weight(body) && !*upper_weight(coat));
    assert(*lower == 0 && *armor_lower == 0);
    int draw_starts = starts[0][4];
    st64(as_layer_rec(coat, 0, 1) + 0x18, 0);
    pose_tick();
    assert(*lower == 0 && *armor_lower == 0.75f);
    ++peer_tree.seq[1];
    pose_tick();
    assert(*lower == 0 && *armor_lower == 0 && starts[0][4] == draw_starts);
    *armor_lower = 0.25f;
    peer_tree.as[4] = 3;
    pose_tick();
    assert(*lower == 1 && *armor_lower == 0.25f);
    peer_tree.as[4] = 10;
    pose_tick();
    assert(*lower == 0 && *armor_lower == 0);
    tree_age = 1000;
    pose_tick();
    assert(*lower == 1 && *armor_lower == 0.25f);
    avatar_forget(0, "结束", 0);
    free((void *)(uintptr_t)g_wb);
    g_wb = g_ws = g_p2_mem = g_pup_gap_ns = 0;
    g_frames = g_p2_frame = 0;
    moving_grip();
    puts("ok   替身和护甲首帧动作、持握层与权重恢复、同招重启、同址复用和分类回退");
    return 0;
}
