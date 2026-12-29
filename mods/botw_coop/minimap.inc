// SPDX-License-Identifier: Apache-2.0
// 只借已有图标定位界面（参考 mapicon.inc、mapmark.inc），不放图章，不改存档。
static uint64_t map_ptr(uint64_t address) {
    uint64_t p;
    return in_window(address, 8) && safe64(address, &p) && in_window(p, 8) ? p : 0;
}
static int map_named(uint64_t p, const char *name) {
    char buf[24];
    return in_window(p, 0xd0) && safe_read(p + 0xb8, buf, sizeof buf) && !strncmp(buf, name, sizeof buf);
}
static uint64_t map_player_pane(uint64_t p, int depth, int *left) {
    if (!p || depth > 8 || --*left < 0) return 0;
    if (map_named(p, "N_PlayerRotate_00")) return p;
    uint64_t it = map_ptr(p + 0x28);
    for (int i = 0; i < 64 && it && it != p + 0x20 && *left > 0; i++, it = map_ptr(it + 8)) {
        uint64_t child = map_player_pane(it - 8, depth + 1, left);
        if (child) return child;
    }
    return 0;
}
static uint64_t map_existing_layout(uint64_t mgr) {
    uint64_t pool = map_ptr(mgr + 0x618), objects[128];
    unsigned n = 0;
    if (!pool || !safe_read(mgr + 0x614, &n, 4) || !n) return 0;
    if (n > 128) n = 128;
    if (!in_window(pool, n*8) || !safe_read(pool, objects, n*8)) return 0;
    for (unsigned i = 0; i < n; ++i) {
        if (!in_window(objects[i], 16)) continue;
        uint64_t wrapper = map_ptr(objects[i] + 8);
        if (!wrapper) continue;
        uint64_t batch = map_ptr(wrapper + 0x10);
        if (!map_named(batch, "P_StampIcon_00")) continue;
        uint64_t layout = map_ptr(batch + 0x18);
        if (map_named(layout, "N_MapStampBtn_00")) return layout;
    }
    return 0;
}

// 返回 -1 表示原生小地图已隐藏，0 表示没有可借用的图章，1 表示读到布局。
static int map_layout(uint64_t main, float yaw, coop_hud *hud, float *rotation) {
    static uint64_t last_mgr, layout, player;
    uint64_t mgr = map_ptr(main + A_MAPICON_MGR);
    int found_layout = 0;
    if (mgr != last_mgr || !map_named(layout, "N_MapStampBtn_00")) {
        layout = player = 0;
        if (mgr && (mgr != last_mgr || g_frames % 60 == 0)) layout = map_existing_layout(mgr);
        last_mgr = mgr;
        if (!layout) return 0;
        found_layout = 1;
    }
    // 图章布局与玩家箭头可分帧创建。重找箭头时沿用布局，期间仍用相机方向。
    if (player && !map_named(player, "N_PlayerRotate_00")) player = 0;
    if (!player && (found_layout || g_frames % 60 == 0)) {
        uint64_t root = layout;
        for (int i = 0; root && i < 8 && !map_named(root, "Pa_MapIcon_00"); i++) root = map_ptr(root + 0x18);
        int budget = 400;
        if (map_named(root, "Pa_MapIcon_00")) player = map_player_pane(root, 0, &budget);
    }
    for (uint64_t p = layout, depth = 0; p && depth < 40; p = map_ptr(p + 0x18), depth++) {
        unsigned char flags[2];
        if (!safe_read(p + 0x58, flags, 2) || !(flags[0]&1) || !flags[1]) return -1;
    }
    float m[12];
    if (!safe_read(layout + 0x70, m, sizeof m)) return 0;
    float scale = hypotf(m[0], m[4]);
    if (!(m[3] > 200 && m[3] < 640 && m[7] < -50 && m[7] > -360 && scale > .1f && scale < 3)) return -1;
    hud->cx = m[3]; hud->cy = m[7]; hud->scale = scale / .9f;
    if (player && safe_read(player + 0x70, m, sizeof m) &&
        hypotf(m[4], m[0]) > .01f)
        *rotation = atan2f(m[4], m[0]) * 57.2957795f - yaw + 180;
    return 1;
}

const s2a_coop_roster *s2a_coop_net_roster(void);
static void minimap_tick(uint64_t main, const float me[3], float yaw, float rotation) {
    static int shown;
    coop_hud hud = {.cx = 510, .cy = -240, .scale = 1};
    const s2a_coop_roster *r = s2a_coop_net_roster();
    int live = me && finite3h(me) && fabsf(me[0])+fabsf(me[1])+fabsf(me[2]) > 1;
    int layout = 0;
    for (int i = 0; live && r && i < S2A_COOP_ROSTER_MAX; i++) {
        const s2a_coop_roster_player *p = &r->p[i];
        // 名册按空位插入，网络状态和队色按玩家编号索引。房主的第 0 格通常是首位访客。
        if (!p->used || p->id == s2a_coop_net_my_id()) continue;
        float remote[3], heading;
        int age;
        if (!s2a_coop_net_remote_of(p->id, remote, &heading, &age) ||
            !s2a_coop_avatar_visible(live, 1, age, p->in_world, remote, g_area_hash, p->area)) continue;
        if (!hud.count && (layout = map_layout(main, yaw, &hud, &rotation)) < 0) break;
        if (coop_project(&hud.arrows[hud.count], p->id, remote[0]-me[0], remote[2]-me[2], heading, rotation))
            hud.count++;
    }
    if (!hud.count && !shown) return;
    if (shown != hud.count || g_frames % 900 == 0)
        LOG("coop minimap: arrows=%d layout=%d center=%.1f,%.1f rotation=%.1f", hud.count, layout, hud.cx, hud.cy, rotation);
    shown = hud.count;
    coop_hud_publish(&hud);
}
