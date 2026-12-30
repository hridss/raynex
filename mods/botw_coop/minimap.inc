// SPDX-License-Identifier: Apache-2.0
// 只读原生地图视图与已有图标布局，不放图章，不改存档。
#include "buddy_input.h"

static fn3_t map_find_pane;
static void buddy_notice(coop_hud *h);
static uint64_t map_ptr(uint64_t address) {
    uint64_t p;
    return in_window(address, 8) && safe64(address, &p) && in_window(p, 8) ? p : 0;
}
static int map_read(uint64_t address, void *out, size_t size) {
    return in_window(address, size) && safe_read(address, out, size);
}

static int map_screen_active(uint64_t screen) {
    uint8_t state;
    return screen && map_read(screen + 0xfe, &state, 1) && state == 2;
}

// 1.9.0 的 AppMap 与小地图共用屏幕 0x2a。暂停页还要核对平板页、背包和遮挡窗口。
// 直接读当前视图（参考 SavageWind collectibles_map_view），没有图章的存档也能定位。
static uint64_t full_map_transform(uint64_t main, float matrix[12], int *inventory) {
    enum { APP_MAP = 0x2a, SLATE = 0x2c, INVENTORY = 0x2f, DIALOG = 0x39, EDIT_STAMP = 0x3e };
    uint64_t mgr = map_ptr(main + A_SCREEN_MGR);
    uint32_t count;
    if (!mgr || !map_read(mgr + 0x28, &count, sizeof count) || count <= EDIT_STAMP) return 0;
    uint64_t list = map_ptr(mgr + 0x30), screens[EDIT_STAMP + 1];
    if (!list || !map_read(list, screens, sizeof screens)) return 0;
    if (map_screen_active(screens[DIALOG]) || map_screen_active(screens[EDIT_STAMP])) return 0;
    *inventory = map_screen_active(screens[INVENTORY]);
    uint64_t map = screens[APP_MAP];
    if (screens[INVENTORY] || !map_screen_active(map) || map_ptr(map) != main + A_APP_MAP_VT ||
        !map_screen_active(screens[SLATE])) return 0;

    uint64_t model = map_ptr(map + 0x3628);
    uint64_t data = model ? map_ptr(model + 0x8d8) : 0;
    uint8_t normal;
    float view[3], scale[2];
    // 足迹模式下隐藏队友。
    if (!data || !map_read(data + 0x38c8, &normal, 1) || !normal ||
        !map_read(data + 0x870, view, sizeof view) || !map_read(data + 0x8b0, scale, sizeof scale) ||
        !(view[2] > 0 && scale[0] > 0 && scale[1] > 0)) return 0;
    // 平移量已经包含缩放。面板原点在屏幕中心，世界 +Z 朝南，面板 +Y 朝北。
    memset(matrix, 0, 12 * sizeof *matrix);
    matrix[0] = scale[0] * view[2];
    matrix[3] = view[0];
    matrix[6] = -scale[1] * view[2];
    matrix[7] = view[1];
    return map;
}

static int map_choice(uint64_t map, const coop_hud *hud) {
    if (!map_find_pane) return 0;
    uint64_t pane = map_find_pane(map, (uintptr_t)"Pa_Cursor_00", 0);
    float m[12];
    if (!pane || !map_read(pane + 0x70, m, sizeof m) ||
        !(fabsf(m[3]) < 700 && fabsf(m[7]) < 400)) return 0;
    int choice = coop_map_hit(hud, m[3], m[7]);
    if (g_frames % 60 == 0 && getenv("S2A_COOP_MAP_PROBE"))
        LOG("coop M4 光标=(%.2f,%.2f) 命中=%d", m[3], m[7], choice ? hud->arrows[choice-1].id : -1);
    return choice;
}

static int full_map_arrow(coop_arrow *a, int id, const float matrix[12], const float pos[3], float yaw) {
    float xy[2];
    if (!isfinite(yaw) || !s2a_coop_map_project(matrix, pos, xy) ||
        fabsf(xy[0]) > 640 || fabsf(xy[1]) > 340) return 0;
    *a = (coop_arrow){.id = id, .x = xy[0], .y = xy[1], .angle = (yaw - 180) * .01745329252f};
    return 1;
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
    static int shown, was_full, had_ui;
    coop_hud hud = {.cx = 510, .cy = -240, .scale = 1};
    const s2a_coop_roster *r = s2a_coop_net_roster();
    int live = me && finite3h(me) && fabsf(me[0])+fabsf(me[1])+fabsf(me[2]) > 1;
    int layout = 0, ready = 0, inventory = 0;
    float matrix[12];
    uint64_t map = 0;
    if (live && r) {
        hud.room = r->host_session;
        hud.area = g_area_hash;
        hud.owner = map_ptr(main + BOTW_PINFO_OFF);
        if (in_window(main + A_PAUSE_STATE, 4) && ld32(main + A_PAUSE_STATE) == 2) {
            map = full_map_transform(main, matrix, &inventory);
            if (map) hud.full_map = 1, hud.cx = hud.cy = 0;
            else live = 0;
        }
    }
    for (int i = 0; live && r && i < S2A_COOP_ROSTER_MAX; i++) {
        const s2a_coop_roster_player *p = &r->p[i];
        // 名册按空位插入，网络状态和队色按玩家编号索引。房主的第 0 格通常是首位访客。
        if (!p->used || p->id == s2a_coop_net_my_id()) continue;
        float remote[3], heading;
        int age;
        if (!s2a_coop_net_remote_of(p->id, remote, &heading, &age) ||
            !s2a_coop_avatar_visible(live, 1, age, p->in_world, remote, g_area_hash, p->area)) continue;
        if (!ready) {
            if (!map && (layout = map_layout(main, yaw, &hud, &rotation)) < 0) break;
            ready = 1;
        }
        coop_arrow *a = &hud.arrows[hud.count];
        if (map) {
            if (!full_map_arrow(a, p->id, matrix, remote, heading)) continue;
            a->seat = (coop_seat){.session=p->session, .joined_ns=p->joined_ns};
            snprintf(a->seat.name, sizeof a->seat.name, "%s", p->name);
        } else if (!coop_project(a, p->id, remote[0]-me[0], remote[2]-me[2], heading, rotation)) continue;
        hud.count++;
    }
    if (map && hud.count) hud.choice = map_choice(map, &hud);
    coop_buddy_sync(&hud, inventory);
    buddy_notice(&hud);
    int has_ui = hud.menu || hud.notice[0];
    if (!hud.count && !shown && !has_ui && !had_ui) return;
    had_ui = has_ui;
    if (hud.full_map && hud.count && (!was_full || g_frames % 60 == 0) && getenv("S2A_COOP_MAP_PROBE")) {
        const coop_arrow *a = &hud.arrows[0];
        LOG("coop 地图探针：大地图 玩家=%d 面板=(%.2f,%.2f) 比例=(%.3f,%.3f) 平移=(%.2f,%.2f)",
            a->id, a->x, a->y, matrix[0], matrix[6], matrix[3], matrix[7]);
    }
    if (shown != hud.count || was_full != hud.full_map || g_frames % 900 == 0) {
        if (hud.full_map)
            LOG("coop map: arrows=%d", hud.count);
        else
            LOG("coop minimap: arrows=%d layout=%d center=%.1f,%.1f rotation=%.1f", hud.count, layout, hud.cx, hud.cy, rotation);
    }
    shown = hud.count;
    was_full = hud.full_map;
    coop_hud_publish(&hud);
}
