// SPDX-License-Identifier: Apache-2.0
// 直接执行适配层的参数组装，不绑定玩家使用的真实端口。
#include <stdint.h>
#include "../sites.h"
// 本机装备采集测试用 main=0 和两个模拟句柄函数，不调用游戏代码。
static uint64_t fixture_equip_get(uint64_t slot, uint64_t buf);
static void fixture_equip_release(uint64_t buf);
#undef A_EQUIP_GET
#undef A_HANDLE_RELEASE
#define A_EQUIP_GET ((uintptr_t)fixture_equip_get)
#define A_HANDLE_RELEASE ((uintptr_t)fixture_equip_release)
static uint64_t fixture_enemy_delete(uint64_t actor, uint64_t reason);
#undef A_DELETE_ACTOR
#define A_DELETE_ACTOR ((uintptr_t)fixture_enemy_delete)
#define s2a_coop_net_remote_enemies fixture_enemies
#define s2a_coop_net_remote_enemy_flags fixture_enemy_flags
#define s2a_coop_net_remote_enemy_damage fixture_enemy_damage
#define s2a_coop_net_remote_enemy_pos fixture_enemy_pos
#define s2a_coop_net_set_enemies fixture_enemy_publish
#define s2a_coop_net_host_mode fixture_host
#define s2a_coop_net_enemy_hp fixture_enemy_hp
#define s2a_coop_net_remote_count fixture_remote_count
#define s2a_coop_duel_entry_open capture_open
#define s2a_coop_net_send_event capture_event
#define s2a_coop_net_host_revive_hi capture_rules
#define s2a_coop_net_roster fixture_roster
#define s2a_coop_net_my_id fixture_self
#define s2a_coop_net_remote_of fixture_remote
#define s2a_coop_net_remote fixture_avatar_peer
#define s2a_coop_net_remote_age_ms fixture_avatar_age
#define s2a_coop_net_remote_area fixture_avatar_area
#define s2a_coop_net_remote_flags fixture_avatar_flags
#include "../adapter.c"
#include "visuals_fixture.inc"
#include "enemy_fixture.inc"
#include "buddy_fixture.inc"
#undef s2a_coop_net_send_event
#undef s2a_coop_net_host_revive_hi
#undef s2a_coop_duel_entry_open

static int calls, failures;
int capture_open(s2a_coop_duel_entry *e, int role, uint32_t ip, uint16_t peer, uint16_t local,
                 uint64_t room, uint32_t match, uint32_t rules) {
    calls++;
    if (local != S2A_DUEL_UDP_PORT || !rules ||
        (role == S2A_DUEL_ENTRY_HOST && (ip || peer || !room || !match)) ||
        (role == S2A_DUEL_ENTRY_GUEST && (ip != htonl(INADDR_LOOPBACK) || peer != S2A_DUEL_UDP_PORT || room || match))) {
        fprintf(stderr, "FAIL 决斗角色 %d 对端端口 %u 房间编号 %llu\n", role, peer, (unsigned long long)room);
        failures++;
    }
    e->local_port = local;
    return 1;
}

static int drops, pickups, story_n;
static uint16_t story_order[4];
static uint8_t rules_hi;
uint8_t capture_rules(void) { return rules_hi; }
int capture_event(uint16_t type, const void *data, int len) {
    if ((type == S2A_COOP_EV_STORY || type == S2A_COOP_EV_STORYREQ) && story_n < 4)
        story_order[story_n++] = type;
    if (type == S2A_COOP_EV_DROP_GONE && len == sizeof(s2a_coop_drop_gone)) {
        s2a_coop_drop_gone e;
        memcpy(&e, data, sizeof e);
        if (e.reason == S2A_COOP_DROP_PICKED) pickups++;
    }
    if (type == S2A_COOP_EV_DROP && len == sizeof(s2a_coop_drop)) drops++;
    return 1;
}

static void put64(uint64_t addr, uint64_t value) { memcpy((void *)(uintptr_t)addr, &value, 8); }

// 同步世界但未开启共享背包。从背包移除一件物品后，下一次扫描才第一次看见地上的实体。
static void test_drop(void) {
    g_ws = 0x2000000;
    void *mem = calloc(1, g_ws);
    if (!mem) abort();
    uint64_t base = g_wb = g_main_cache = (uintptr_t)mem;
    uint64_t pi = base + 0x1000, pa = base + 0x2000, unit = base + 0x3000, actor = base + 0x4000;
    uint64_t mgr = base + 0x5000, head = mgr + 0x68, item = base + 0x6000;
    put64(base + BOTW_PINFO_OFF, pi);
    put64(pi + 0x60, pa);
    put64(pa + PROC_UNIT, unit);
    put64(unit + UNIT_NODE + 8, unit + UNIT_NODE);
    put64(base + A_POUCH_MGR, mgr);
    put64(head + 8, item + 8);
    put64(item + 16, head);
    put64(item + 0x30, actor + 0x1c);
    strcpy((char *)(uintptr_t)(actor + 0x1c), "Item_Fruit_A");
    g_area_hash = 1;
    s2a_coop_obj_events_set_drop_name_validator(botw_drop_name_ok);
    drop_scan(0);
    put64(head + 8, head);
    put64(unit + UNIT_ACTOR, actor);
    put64(actor + PROC_UNIT, unit);
    drop_scan(1000000000ull);
    drop_scan(3000000000ull);
    if (drops != 1 || g_drop_n != 1) {
        fprintf(stderr, "FAIL 丢弃后发送及登记应各一次，实际 %d / %d\n", drops, g_drop_n);
        failures++;
    }
    // 同名物品增加但原件仍在，不能误删。随后模拟一次真正拾取。
    put64(head + 8, item + 8);
    drop_scan(4000000000ull);
    if (pickups || g_drop_n != 1) failures++;
    put64(head + 8, head);
    drop_scan(5000000000ull);
    put64(unit + UNIT_ACTOR, 0);
    put64(head + 8, item + 8);
    drop_scan(6000000000ull);
    if (pickups != 1 || g_drop_n) failures++;
    // 已在地上的东西不能因为吃掉同名物品而被广播。
    put64(unit + UNIT_ACTOR, actor);
    drop_scan(7000000000ull);
    put64(head + 8, head);
    drop_scan(8000000000ull);
    drop_scan(11000000000ull);
    if (drops != 1) {
        fprintf(stderr, "FAIL 消耗物品导致重复广播同名地面物件\n");
        failures++;
    }
    s2a_coop_host_rules rules = {.liveworld = 1, .lwhits_on = 0};
    if (hit_protected(base, rules)) failures++;
    for (unsigned bit = 2; bit <= 4; bit *= 2) {
        *(uint32_t *)(uintptr_t)(base + A_PAUSE_STATE) = bit;
        rules.lwhits_on = 0;
        if (!hit_protected(base, rules)) failures++;
        rules.lwhits_on = 1;
        if (hit_protected(base, rules)) failures++;
    }
    rules.liveworld = 0;
    if (!hit_protected(base, rules)) failures++;
    *(uint32_t *)(uintptr_t)(base + A_PAUSE_STATE) = 0;
    put64(base + A_EVENT_MGR, mgr);
    put64(mgr + 0x1d2b8, actor);
    if (!hit_protected(base, rules)) failures++;
    float identity[12] = {1,0,0,0, 0,1,0,0, 0,0,1,0};
    float me[3] = {1,2,3};
    memcpy((void *)(uintptr_t)(pa + ACTOR_MTX), identity, sizeof identity);
    strcpy((char *)(uintptr_t)(base + 0x8000), "Demo004_0");
    strcpy((char *)(uintptr_t)(base + 0x8100), "Entry1");
    put64(actor + 0x68, base + 0x8000);
    put64(actor + 0xc0, base + 0x8100);
    rules_hi = S2A_COOP_HOST_OPT2_KNOWN | S2A_COOP_HOST_OPT2_STORY_OFF;
    story_tick(base, pa, me);
    if (story_n) { fprintf(stderr, "FAIL 关闭共享剧情后仍发送\n"); failures++; }
    strcpy((char *)(uintptr_t)(base + 0x8100), "Entry2");
    rules_hi = S2A_COOP_HOST_OPT2_KNOWN;
    story_n = 0;
    story_tick(base, pa, me);
    if (story_n != 2 || story_order[0] != S2A_COOP_EV_STORYREQ || story_order[1] != S2A_COOP_EV_STORY) {
        fprintf(stderr, "FAIL 剧情事件顺序 %d %d\n", story_order[0], story_order[1]);
        failures++;
    }
    story_n = 0;
    strcpy((char *)(uintptr_t)(base + 0x8000), "Demo005_0");
    story_tick(base, pa, me);
    if (story_n) { fprintf(stderr, "FAIL M4 个人传送向队友发送了 %d 个剧情事件\n", story_n); failures++; }
    const char *travel[] = {"Demo005_1", "Demo025_0", "Demo318_0"};
    for (int off = 0; off <= 1; ++off) {
        rules_hi = S2A_COOP_HOST_OPT2_KNOWN | (off ? S2A_COOP_HOST_OPT2_STORY_OFF : 0);
        story_n = 0;
        for (unsigned i = 0; i < 3; ++i) {
            strcpy((char *)(base + 0x8000), travel[i]);
            story_tick(base, pa, me);
            assert(!story_n);
        }
        strcpy((char *)(base + 0x8000), "Demo100_0");
        strcpy((char *)(base + 0x8100), off ? "Off" : "On");
        story_tick(base, pa, me);
        story_tick(base, pa, me);
        assert(story_n == (off ? 0 : 2));
        printf("ok   M4 G3 story=%d 个人过场 3 个发送 0，共享过场重复采样发送 %d 个事件\n", !off, story_n);
    }
    rules_hi = S2A_COOP_HOST_OPT2_KNOWN;
    free(mem);
}

static int peer_age = -1;
int fixture_avatar_age(void) { return peer_age; }
uint32_t fixture_avatar_area(void) { return 42; }
uint32_t fixture_avatar_flags(void) { return 1; }
int fixture_avatar_peer(float pos[3], float *yaw) {
    if (peer_age < 0) return 0;
    if (pos) memcpy(pos, (float[3]){10, 5, 20}, 3 * sizeof(float));
    if (yaw) *yaw = 0;
    return 1;
}

static void test_avatar_reload(void) {
    const float me[3] = {10, 8, 10};
    uint8_t *mem = calloc(1, 0x4000);
    assert(mem);
    uint64_t b = (uintptr_t)mem, main = b + 0x100 - A_SCREEN_MGR;
    uint64_t mgr = b + 0x200, screens = b + 0x400, black = b + 0x900, load = b + 0xb00;
    g_wb = b;
    g_ws = 0x4000;
    g_area_hash = 42;
    g_ctx = (coop_ctx){.main = main, .prev_life = 12};
    peer_age = 30;
    put64(main + A_SCREEN_MGR, mgr);
    *(uint32_t *)(uintptr_t)(mgr + 0x28) = 99;
    put64(mgr + 0x30, screens);
    put64(screens + 8 * 0x4e, black);
    uint8_t *fade = (uint8_t *)(uintptr_t)(black + 0xfe);
    avatar_lifecycle_tick(main, me);
    assert(g_avatar_show);

    // 主动读档时两人位置、区域和生命均有效。先黑屏并回收旧替身，之后才创建加载页。
    g_ctx.av_track_actor = g_p2_actor = b + 0x1000;
    g_p2_state = 1;
    g_p2_area = 42;
    g_p2_spawn_ns = 1;
    mem[0x1000 + PROC_STATE] = 3;
    *fade = 2;
    avatar_lifecycle_tick(main, me);
    assert(!g_p2_actor && !g_avatar_show && !g_avatar_drops);
    assert(!g_ctx.av_track_actor);
    g_avatar_drops = 6;
    g_avatar_paused = 1;
    g_avatar_alive_ms = 16;
    avatar_lifecycle_tick(main, me);
    assert(!g_avatar_show && g_avatar_paused && g_avatar_drops == 6);
    *fade = 0;
    avatar_lifecycle_tick(main, me);
    assert(!avatar_recreate_allowed(60000000000ull));   // 仅有普通黑屏不能解除连续失败保护
    for (int i = 0; i < 2; ++i) {
        put64(screens + 8 * 0x55, load);
        mem[load - b + 0xfe] = 1;
        avatar_lifecycle_tick(main, me);
        assert(!g_avatar_show && !g_avatar_paused && !g_avatar_drops && !g_p2_state);
        put64(screens + 8 * 0x55, 0);
        *fade = 3;
        avatar_lifecycle_tick(main, me);
        assert(!g_avatar_show);
        *fade = 0;
        avatar_lifecycle_tick(main, me);
        assert(g_avatar_show && avatar_recreate_allowed(60000000000ull));
        g_p2_state = 2;   // 创建失败不能跨过下一次真实加载
    }
    g_p2_state = 0;
    g_ctx.prev_life = 0;
    avatar_lifecycle_tick(main, me);
    assert(!g_avatar_show);
    g_ctx.sent_downed = 1;
    avatar_lifecycle_tick(main, me);
    assert(g_avatar_show);   // 房规的倒地等待不等于 Game Over
    g_ctx.sent_downed = 0;
    g_ctx.prev_life = 12;
    put64(screens + 8 * 0x30, load);
    mem[load - b + 0xfe] = 2;
    avatar_lifecycle_tick(main, me);
    assert(!g_avatar_show);   // 选重试后生命先恢复，Game Over 页还在
    put64(screens + 8 * 0x30, 0);
    put64(screens + 8 * 0x2f, load);   // 普通背包页
    avatar_lifecycle_tick(main, me);
    assert(g_avatar_show);
    peer_age = 3000;
    avatar_lifecycle_tick(main, me);
    assert(!g_avatar_show);
    peer_age = -1;
    g_wb = g_ws = g_area_hash = 0;
    g_ctx = (coop_ctx){0};
    free(mem);
    puts("ok   同区读档、Game Over、连续加载和持续回收保护");
}

static void test_avatar_recreate(void) {
    // 与游戏帧顺序一致：每帧先看上一帧建的替身有没有被回收，再判断本帧能否创建。实测就是建完下一帧就被删。
    const uint64_t ms = 1000000ull;
    int created = 0;
    for (int frame = 1; frame <= 300; ++frame) {
        uint64_t now = frame * 16 * ms;
        if (g_p2_spawn_ns) avatar_recreate_drop(now);
        if (avatar_recreate_allowed(now)) {
            g_p2_spawn_ns = now;
            ++created;
            assert(now == created * 16 * ms);
            g_avatar_alive_ms = 0;   // 实测：建完下一帧就被游戏删（活了不到一帧）
        }
    }
    assert(created == 6);   // 4.8 秒里每帧被回收：最多建 6 次（原先每帧 1 次、约 300 次）
    assert(!avatar_recreate_allowed(300 * 16 * ms + 1000 * ms));   // 到上限的这一窗口里先不建
    // 建完立刻又被删（活了不到 1 s）时，到 6 次就不再按时间窗口放行：过了很久也还是先不建，直到对端不可见清计数
    assert(!avatar_recreate_allowed(300 * 16 * ms + 60000 * ms));
    // 建出来活了一秒以上才被回收（建得住）：过了窗口照常重建
    g_avatar_drops = 3; g_avatar_drops_ns = 100 * ms; g_avatar_alive_ms = 2000;
    assert(avatar_recreate_allowed(4200 * ms) && !g_avatar_drops);
    puts("ok   替身每帧被回收时 4.8 秒最多建 6 次（原先每帧一次）");
}

int main(void) {
    setenv("S2A_COOP_CONFIG", "/dev/null", 1);
    test_drop();
    test_visuals();
    test_buddy();
    test_avatar_reload();
    test_avatar_recreate();
    test_enemies();
    s2a_coop_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.duel = 1;
    botw_duel_open(&cfg);
    static const char *const peers[] = {"127.0.0.1", "127.0.0.1:47000", "127.0.0.1:47001"};
    // 启动设置地址框缺省带 :47000；决斗必须仍连 47001（RXD1），否则帧会发进 SW129 房间，对端决斗 socket 收不到。
    for (unsigned i = 0; i < sizeof peers / sizeof peers[0]; i++) {
        memset(&cfg, 0, sizeof cfg);
        cfg.duel = 1;
        snprintf(cfg.peer, sizeof cfg.peer, "%s", peers[i]);
        botw_duel_open(&cfg);
    }
    if (calls != 4 || failures) return 1;
    puts("ok   丢弃与拾取、同名物品消耗、菜单与过场保护、共享剧情开关和事件顺序");
    puts("ok   决斗房主等待访客，访客等待房主分配编号，合作地址带任何端口都连决斗 47001");
    return 0;
}
