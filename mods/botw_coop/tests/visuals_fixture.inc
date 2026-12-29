// SPDX-License-Identifier: Apache-2.0
#include <assert.h>
static coop_hud received;
static s2a_coop_roster players;
static int age_ms, self_id;
void coop_hud_publish(const coop_hud *frame) { received = *frame; }
const s2a_coop_roster *fixture_roster(void) { return &players; }
int fixture_self(void) { return self_id; }
int fixture_remote(uint8_t id, float pos[3], float *yaw, int *age) {
    const s2a_coop_roster_player *peer = s2a_coop_roster_find(&players, id);
    if (!peer || id == self_id) return 0;
    memcpy(pos, peer->pos, sizeof peer->pos);
    if (yaw) *yaw = 90;
    if (age) *age = age_ms;
    return 1;
}

static int material_writes;
static float uniform[4];
static int mat_count(uint64_t unit) { return 2; }
static uint64_t mat_lookup(uint64_t unit, uint64_t i, uint64_t key) {
    assert(i == 0 && !strcmp((char *)(uintptr_t)ld64(key+8), "uk_damage_color"));
    return 17;
}
static void mat_write(uint64_t unit, uint64_t i, uint64_t index, uint64_t color) {
    assert(index == 17 && i == 0);
    memcpy(uniform, (void *)(uintptr_t)color, sizeof uniform);
    material_writes++;
}

static uint64_t fixture_equip_get(uint64_t slot, uint64_t buf) {
    st64(buf + 8, ld64(slot));
    return 1;
}
static void fixture_equip_release(uint64_t buf) { st64(buf + 8, 0); }

static void test_local_armor(void) {
    uint8_t *mem = calloc(1, 0x4000);
    assert(mem);
    uint64_t pa = g_wb = (uintptr_t)mem, equip = pa + 0x2600, item = pa + 0x3000;
    g_ws = 0x4000;
    st64(pa + 0x2500, equip);
    st64(equip + 0x20, item);
    strcpy((char *)(uintptr_t)(item + 0x1c), "Armor_044_Upper");
    g_avatar_show = 1;
    for (int dye = 0; dye < 16; ++dye) {
        *(uint32_t *)(uintptr_t)(item + 0x858) = dye;
        uint8_t before[0x860];
        memcpy(before, (void *)(uintptr_t)item, sizeof before);
        char out[32] = {0};
        assert(equip_slot_name(0, pa, 2, out));
        assert(!strcmp(out, "Armor_044_Upper") && s2a_coop_armor_dye(out) == dye);
        assert(!memcmp(before, (void *)(uintptr_t)item, sizeof before) && !material_writes);
    }
    g_avatar_show = 0;
    free(mem);
    g_wb = g_ws = 0;
    puts("ok   本机上衣原生染色 16/16，采集前后装备对象一致");
}

static void test_visuals(void) {
    test_local_armor();
    uint8_t *mem = calloc(1, 0x2000);
    assert(mem);
    uint64_t b = (uintptr_t)mem;
    g_wb = b; g_ws = 0x2000;
    uint64_t main = b + 0x100 - A_SAFESTRING_VT_SLOT;
    // 用测试程序数据段内的槽模拟 SafeString 虚表入口，让回调落在模拟代码段内。
    uint64_t unit = b + 0x200, vt = b + 0x400, mats = b + 0x600;
    st64(unit, vt); st64(unit+0x128, mats);
    st64(vt+0xb8, (uintptr_t)mat_count);
    st64(vt+0xd0, (uintptr_t)mat_lookup);
    st64(vt+0x158, (uintptr_t)mat_write);
    for (int i = 0; i < 2; i++) {
        uint64_t res = b + 0x800 + i*0x80;
        st64(mats+i*0x80, res); st64(res+0x10, res+0x20);
        const char *name = i ? "Mt_Skin" : "Mt_Upper";
        *(uint16_t *)(uintptr_t)(res+0x20) = strlen(name);
        strcpy((char *)(uintptr_t)(res+0x22), name);
    }
    static uint64_t string_vt;
    string_vt = vt;
    uint64_t code = (uintptr_t)&string_vt - A_SAFESTRING_VT_SLOT;
    uint64_t actor = b + 0x900, model = b + 0xe00, units = b + 0xf00;
    st64(actor+0x4e0, model);
    st64(model+0x38, 1); st64(model+0x40, units);
    st64(units, units+8); st64(units+8, unit);
    // 从上衣换到下装，队友的皮肤都不应写入。材质写入回调只接受第 0 项。
    for (int i = 0; i < 2; ++i) {
        if (i) strcpy((char *)(uintptr_t)(b+0x822), "Mt_Lower");
        assert(cloth_peer_actor(code, actor) == 1);
        assert(material_writes == i + 1);
        assert(uniform[0] == .06f && uniform[1] == .48f && uniform[2] == 1 && uniform[3] == .30f);
    }
    st64(vt+0xd0, 0);
    assert(!cloth_peer_actor(code, actor) && material_writes == 2);
    memset(mem + 0x900, 0, 0x700);
    const float me[3] = {20,10,30};
    g_area_hash = 42;
    // 房主不在自己的远端名册里，首位访客占第 0 格。中继、离开与复用后，席位号也不等于格号。
    s2a_coop_roster_init(&players, 100);
    assert(s2a_coop_roster_join(&players, 1, 101, "", 1));
    assert(s2a_coop_roster_update(&players, 1, 101, 42, (float[]){30,10,30}, 1, 0, 2));
    minimap_tick(main, me, 0, 0);
    assert(received.count == 1 && received.arrows[0].id == 1);
    assert(fabsf(received.arrows[0].x - 5.04f) < .01f && fabsf(received.arrows[0].y) < .01f);
    assert(s2a_coop_roster_join(&players, 3, 103, "", 1));
    assert(s2a_coop_roster_update(&players, 3, 103, 43, (float[]){12,10,30}, 1, 0, 2));
    assert(s2a_coop_roster_join(&players, 7, 107, "", 1));
    assert(s2a_coop_roster_update(&players, 7, 107, 42, (float[]){530,10,30}, 1, 0, 2));
    minimap_tick(main, me, 0, 0);
    assert(received.count == 2 && received.arrows[0].id == 1 && received.arrows[1].id == 7);
    assert(received.arrows[1].rim && fabsf(received.arrows[1].x - 76) < .01f);
    minimap_tick(main, me, 0, 90);
    assert(fabsf(received.arrows[0].x) < .01f && fabsf(received.arrows[0].y - 5.04f) < .01f);
    assert(s2a_coop_roster_leave(&players, 1));
    self_id = 1;
    assert(s2a_coop_roster_join(&players, 0, 100, "", 3));
    assert(s2a_coop_roster_update(&players, 0, 100, 42, (float[]){30,10,30}, 1, 0, 4));
    minimap_tick(main, me, 0, 0);
    assert(received.count == 2 && received.arrows[0].id == 0 && received.arrows[1].id == 7);

    // 合成图章、布局、祖先面板。旋转节点比布局晚创建，出现后应从相机方向切换到原生方向。
    main = b + 0x100 - A_MAPICON_MGR;
    uint64_t mgr = b + 0x900, pool = b + 0x1000, obj = b + 0x1100, wrapper = b + 0x1200;
    uint64_t batch = b + 0x1300, layout = b + 0x1400, root = b + 0x1500, player = b + 0x1600;
    st64(main + A_MAPICON_MGR, mgr);
    *(uint32_t *)(uintptr_t)(mgr + 0x614) = 1;
    st64(mgr + 0x618, pool);
    st64(pool, obj);
    st64(obj + 8, wrapper);
    st64(wrapper + 0x10, batch);
    st64(batch + 0x18, layout);
    st64(layout + 0x18, root);
    strcpy((char *)(uintptr_t)(batch + 0xb8), "P_StampIcon_00");
    strcpy((char *)(uintptr_t)(layout + 0xb8), "N_MapStampBtn_00");
    strcpy((char *)(uintptr_t)(root + 0xb8), "Pa_MapIcon_00");
    memset((void *)(uintptr_t)(layout + 0x58), 255, 2);
    memset((void *)(uintptr_t)(root + 0x58), 255, 2);
    float matrix[12] = {1.35f,0,0,480, 0,1.35f,0,-210, 0,0,1,0};
    memcpy((void *)(uintptr_t)(layout + 0x70), matrix, sizeof matrix);
    g_frames = 1;
    minimap_tick(main, me, 180, 0);
    assert(received.cx == 480 && received.cy == -210 && fabsf(received.scale - 1.5f) < .001f);
    assert(fabsf(received.arrows[0].x - 5.04f) < .01f);
    st64(root + 0x28, player + 8);
    strcpy((char *)(uintptr_t)(player + 0xb8), "N_PlayerRotate_00");
    *(float *)(uintptr_t)(player + 0x80) = 1;
    g_frames = 60;
    minimap_tick(main, me, 180, 0);
    assert(received.count == 2 && fabsf(received.arrows[0].y - 5.04f) < .01f);
    assert(fabsf(received.arrows[0].angle) < .01f);
    *(uint8_t *)(uintptr_t)(root + 0x59) = 0;
    minimap_tick(main, me, 180, 0);
    assert(!received.count);
    *(uint8_t *)(uintptr_t)(root + 0x59) = 255;
    minimap_tick(main, me, 180, 0);
    assert(received.count == 2);
    age_ms = 3000;
    minimap_tick(main, me, 0, 0);
    assert(!received.count);
    free(mem);
    g_wb = g_ws = g_area_hash = 0;
    puts("ok   两位同区队友、跨区和超时隐藏、方位与相机旋转、贴边、队友上下装蓝色、皮肤排除、无效虚表");
}
