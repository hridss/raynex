// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
// 只有游戏线程在解除暂停后执行。地图请求始终绑定原席位，菜单也只在首次执行时选最近者。
typedef struct {
    int id;
    float pos[3], yaw, horizontal, distance;
    coop_seat seat;
} buddy_target;

typedef struct {
    char section[8], start[32];
    float x, z;
} buddy_waypoint;

enum { BUDDY_IDLE, BUDDY_TRAVEL, BUDDY_SETTLE, BUDDY_STREAM, BUDDY_VERIFY };
static struct {
    int phase, loading, waiting, stepping, feedback_id;
    uint64_t deadline, check_at, cooldown, until, room, owner, finished_at;
    uint32_t area;
    coop_buddy_request locked;
    float landing[3];
    char notice[160], map[48], start[32];
} buddy;

// 读档只丢弃本局操作。按键释放边沿和玩家的个人开关由输入线程保留。
static void buddy_leave_scene(void) {
    memset(&buddy, 0, sizeof buddy);
    coop_buddy_clear();
}

static void buddy_reset(void) {
    memset(&buddy, 0, sizeof buddy);
    coop_buddy_reset();
}

static void buddy_notice(coop_hud *h) {
    if (buddy.until && coop_mono_ns() < buddy.until)
        memcpy(h->notice, buddy.notice, sizeof h->notice);
}

static void buddy_status(const char *message, uint64_t now) {
    snprintf(buddy.notice, sizeof buddy.notice, "%s", message);
    buddy.until = now + 5000000000ull;
}

static void buddy_finish(const char *message, uint64_t now) {
    LOG("coop M4 %s", message);
    buddy_status(message, now);
    buddy.finished_at = now;
    buddy.phase = BUDDY_IDLE;
    buddy.deadline = buddy.check_at = 0;
    buddy.loading = buddy.waiting = buddy.stepping = 0;
    buddy.locked = (coop_buddy_request){0};
    coop_buddy_clear();
}

static int buddy_grounded(int anim) {
    return (anim >= COOP_ANIM_WAIT && anim <= COOP_ANIM_DASH) ||
           (anim >= COOP_ANIM_CUT1 && anim <= COOP_ANIM_BOW) ||
           anim == COOP_ANIM_GUARD_JUST || anim == COOP_ANIM_BOW_SHOOT || anim == COOP_ANIM_LAND ||
           (anim >= COOP_ANIM_IDLE_SLEEPY && anim <= COOP_ANIM_HURT_WAIT) ||
           anim == COOP_ANIM_TURN || anim == COOP_ANIM_TURN_LOCKON;
}

static const char *buddy_pick(const coop_buddy_request *q, const float me[3], buddy_target *target) {
    const s2a_coop_roster *r = s2a_coop_net_roster();
    if (!r || q->room != r->host_session || q->area != g_area_hash)
        return "房间或区域已改变，请重新选择队友";
    float best = INFINITY;
    const char *reason = q->id < 0 ? "同区暂无可传送的队友，请稍后重试" : "队友已离开，请重新选择";
    for (int i = 0; i < S2A_COOP_ROSTER_MAX; ++i) {
        const s2a_coop_roster_player *p = &r->p[i];
        if (!p->used || p->id == s2a_coop_net_my_id() || (q->id >= 0 && q->id != p->id)) continue;
        // 入席和按键均用 CLOCK_MONOTONIC。菜单尚未选人时不能把新加入者当成旧请求的候选。
        if (q->id < 0 && q->at && p->joined_ns > q->at) continue;
        if (q->id >= 0 && (q->seat.session != p->session || q->seat.joined_ns != p->joined_ns)) continue;
        buddy_target t = {.id=p->id, .seat={.session=p->session, .joined_ns=p->joined_ns}};
        int age = -1;
        if (p->area != g_area_hash) {
            if (q->id >= 0) return "队友已换区，请重新选择";
            continue;
        }
        if (!s2a_coop_net_remote_of(p->id, t.pos, &t.yaw, &age) || age >= 2000 || !isfinite(t.yaw) ||
            !s2a_coop_avatar_visible(1, 1, age, p->in_world, t.pos, g_area_hash, p->area)) {
            if (q->id >= 0) {
                LOG("coop M4 位置不可用 玩家=%d 年龄=%d 毫秒", p->id, age);
                return "队友位置暂未更新，请稍后重试";
            }
            continue;
        }
        if (p->downed || !buddy_grounded(p->anim)) {
            if (q->id >= 0) {
                LOG("coop M4 玩家=%d 动作=%d 倒地=%d", p->id, p->anim, p->downed);
                return "请等队友站稳后重试";
            }
            continue;
        }
        t.horizontal = hypotf(t.pos[0]-me[0], t.pos[2]-me[2]);
        t.distance = hypotf(t.horizontal, t.pos[1]-me[1]);
        if (t.distance < best) {
            best = t.distance;
            snprintf(t.seat.name, sizeof t.seat.name, "%s", p->name);
            *target = t;
        }
    }
    return isfinite(best) ? NULL : reason;
}

// 同步调用，射线对象和两端点只在本次调用内有效。无论是否命中都释放物理查询。
static int buddy_world_ray(uint64_t main, uint64_t pa, const float from[3], const float to[3], float *hit) {
    _Alignas(16) uint8_t ray[0x100] = {0};
    uint64_t self = (uintptr_t)ray, phys = map_ptr(pa + 0x578);
    uint64_t group = phys ? map_ptr(phys + 0x188) : 0;
    typedef void (*ray_one)(uint64_t);
    typedef void (*ray_three)(uint64_t, uint64_t, uint64_t);
    typedef uint64_t (*ray_cast)(uint64_t, uint64_t);
    ((ray_three)(main+A_RAY_CTOR))(self, group, 15);
    ((ray_one)(main+A_RAY_LAYERS_WORLD))(self);
    ((ray_three)(main+A_RAY_SET_SEG))(self, (uintptr_t)from, (uintptr_t)to);
    int found = ((ray_cast)(main+A_RAY_CAST))(self, 0) & 1;
    if (found && hit) ((fn2_t)(main+A_RAY_HIT_POS))(self, (uintptr_t)hit);
    ((ray_one)(main+A_RAY_DTOR))(self);
    return found;
}
static int (*buddy_ray)(uint64_t, uint64_t, const float *, const float *, float *) = buddy_world_ray;

static int buddy_spot(uint64_t main, uint64_t pa, const buddy_target *t, float out[3]) {
    static const int directions[] = {180,-90,90,-135,135,-45,45,0};
    const float *p = t->pos;
    float eye[3] = {p[0], p[1]+1, p[2]};
    for (int i = 0; i <= 8; ++i) {
        float x = p[0], z = p[2];
        if (i < 8) {
            float a = (t->yaw + directions[i]) * .01745329252f;
            x += 1.3f*sinf(a);
            z += 1.3f*cosf(a);
            if (buddy_ray(main, pa, eye, (float[]){x, eye[1], z}, NULL)) continue;
        }
        float ground[3] = {0};
        if (!buddy_ray(main, pa, (float[]){x,p[1]+2.5f,z}, (float[]){x,p[1]-2,z}, ground) ||
            !finite3h(ground) || fabsf(ground[1]-p[1]) > 1.5f) continue;
        float floor = ground[1] + .35f;
        if (buddy_ray(main, pa, (float[]){x,floor,z}, (float[]){x,ground[1]+2,z}, NULL)) continue;
        out[0] = x;
        out[1] = floor;
        out[2] = z;
        return 1;
    }
    return 0;
}

// 只写本机有效位置链一次。落地后由下一帧 PlayerInfo 回读，不反复覆盖玩家移动。
static int buddy_move(uint64_t pi, uint64_t pa, const float me[3], const float spot[3]) {
    uint64_t cell;
    float h1, h2;
    if (!player_pos_addrs(pi, &cell, 1) || !in_window(cell, 12) ||
        !map_read(pa+0x860, &h1, 4) || !map_read(pa+0x20d0, &h2, 4) ||
        !(h1 >= me[1]-2 && h1 <= me[1]+20000 && h2 >= me[1]-2 && h2 <= me[1]+20000)) return 0;
    memcpy((void *)cell, spot, 12);
    memcpy((void *)(pa+0x860), spot+1, 4);
    memcpy((void *)(pa+0x20d0), spot+1, 4);
    return 1;
}

// 只在远行开始时读玩家本地覆盖层，文件里没有合适的点时仍可尝试直接探地。
static int buddy_waypoint_read(FILE *file, const buddy_target *t, buddy_waypoint *out) {
    float best = 1200;
    char line[160];
    while (fgets(line, sizeof line, file)) {
        buddy_waypoint p = {0};
        float y;
        if (sscanf(line, "%7s %31s %f %f %f", p.section, p.start, &p.x, &y, &p.z) != 5 ||
            strlen(p.section) != 3 || p.section[0] < 'A' || p.section[0] > 'J' || p.section[1] != '-' ||
            p.section[2] < '1' || p.section[2] > '8' || !strncmp(p.start, "Goddess", 7) ||
            !isfinite(y) || fabsf(p.x) > 6000 || fabsf(p.z) > 5000) continue;
        float d = hypotf(p.x-t->pos[0], p.z-t->pos[2]);
        if (d < best) best = d, *out = p;
    }
    return best < 1200 && best + 200 < t->horizontal;
}

static fn3_t buddy_warp_event;
static int buddy_travel(uint64_t pa, const buddy_target *t) {
    if (!buddy_warp_event) return 0;
    const char *dir = getenv("S2A_ROMFS_OVERLAY"), *game = getenv("S2A_GAME_DATA");
    char path[1200];
    FILE *file = NULL;
    if (dir && *dir && snprintf(path, sizeof path, "%s/coop_warp_points.txt", dir) < (int)sizeof path)
        file = fopen(path, "r");
    if (!file && game && *game && snprintf(path, sizeof path, "%s/ui_overlay/romfs/coop_warp_points.txt", game) < (int)sizeof path)
        file = fopen(path, "r");
    if (!file) return 0;
    buddy_waypoint p;
    int found = buddy_waypoint_read(file, t, &p);
    fclose(file);
    if (!found) return 0;
    snprintf(buddy.map, sizeof buddy.map, "MainField/%s", p.section);
    snprintf(buddy.start, sizeof buddy.start, "%s", p.start);
    buddy_warp_event((uintptr_t)buddy.map, (uintptr_t)buddy.start, pa);
    return 1;
}

static int buddy_personal_flow(const char *flow) {
    return !strncmp(flow, "Demo005_", 8) || !strncmp(flow, "Demo025_", 8) || !strncmp(flow, "Demo318_", 8);
}

static int buddy_warp_active(uint64_t main) {
    uint64_t mgr = map_ptr(main + A_EVENT_MGR);
    uint64_t ev = mgr ? map_ptr(mgr + 0x1d2b8) : 0;
    char flow[48] = "";
    if (ev) read_guest_cstr(map_ptr(ev + 0x68), flow, sizeof flow);
    return buddy_personal_flow(flow);
}

// 无原生中转点时，沿途只移动到已经加载、射线能命中且头顶无障碍的地面。
// 每段短于近距上限，回读确认并给地图留出加载时间后才重新选择下一段。
static int buddy_stream_step(uint64_t main, uint64_t pa, const float me[3], const buddy_target *t, float out[3]) {
    for (float step = fminf(200, t->horizontal * .5f); step >= 15; step *= .5f) {
        float from[3], to[3], floor[3];
        for (int i = 0; i < 3; ++i)
            from[i] = to[i] = me[i] + (t->pos[i]-me[i]) * (step / t->horizontal);
        from[1] += step;
        to[1] -= step;
        if (!buddy_ray(main, pa, from, to, floor) || !finite3h(floor)) continue;
        float top[3] = {floor[0], floor[1]+2, floor[2]};
        floor[1] += .35f;
        if (buddy_ray(main, pa, floor, top, NULL)) continue;
        memcpy(out, floor, sizeof floor);
        return 1;
    }
    return 0;
}

static float buddy_landing_error(const float me[3]) {
    return hypotf(hypotf(me[0]-buddy.landing[0], me[2]-buddy.landing[2]), me[1]-buddy.landing[1]);
}

static void buddy_tick(uint64_t main, uint64_t pi, uint64_t pa, const float me[3], int anim, uint64_t now) {
    coop_buddy_request q;
    int paused = pi && ld32(main+A_PAUSE_STATE);
    int pending = coop_buddy_pending(&q, paused);
    if (!pending && !buddy.room && buddy.phase == BUDDY_IDLE) return;
    const s2a_coop_roster *r = s2a_coop_net_roster();
    if (!pending) {
        const s2a_coop_roster_player *last = r && buddy.room && buddy.feedback_id >= 0 ?
            s2a_coop_roster_find(r, buddy.feedback_id) : NULL;
        if (buddy.waiting || buddy.phase != BUDDY_IDLE ||
            (last && last->joined_ns > buddy.finished_at) ||
            (buddy.room && (!r || r->host_session != buddy.room || g_area_hash != buddy.area ||
                            pi != buddy.owner || avatar_wait_for_scene(main)))) buddy_leave_scene();
        if (now >= buddy.until) buddy.until = 0, buddy.notice[0] = 0;
        if (now >= buddy.cooldown) buddy.cooldown = 0;
        if (!buddy.until && !buddy.cooldown) buddy.room = 0;
        return;
    }
    if (buddy.phase != BUDDY_IDLE) q = buddy.locked;
    if (!r || r->host_session != q.room || !g_area_hash || q.area != g_area_hash || !now || now < q.at ||
        (q.owner != pi && !(buddy.phase == BUDDY_TRAVEL && buddy.loading))) return buddy_leave_scene();
    buddy.room = q.room;
    buddy.owner = pi;
    buddy.area = q.area;
    buddy.feedback_id = q.id;
    const s2a_coop_roster_player *peer = q.id >= 0 ? s2a_coop_roster_find(r, q.id) : NULL;
    if (q.id >= 0 && (!peer || peer->session != q.seat.session || peer->joined_ns != q.seat.joined_ns))
        return buddy_finish("队友已离开，请重新选择", now);
    if (peer && peer->area != q.area) return buddy_finish("队友已换区，请重新选择", now);

    if (buddy.phase == BUDDY_TRAVEL) {
        if (now >= buddy.deadline) return buddy_finish("旅行超时，请稍后重试", now);
        // 只有已观察到旅行事件的请求可跨越 PlayerInfo 重建。首次恢复后再次读档即清除。
        if (in_cutscene(main)) {
            if (!buddy_warp_active(main)) return buddy_finish("其他剧情已开始，请稍后重试", now);
            buddy.loading = 1;
        }
        if (buddy.loading && (!pi || !pa || !me || !finite3h(me) || in_cutscene(main) ||
                              avatar_wait_for_scene(main))) {
            return;
        }
        if (!buddy.loading) {
            if (avatar_wait_for_scene(main)) return buddy_leave_scene();
            if (now >= buddy.check_at) buddy_finish("旅行未启动，请重新选择队友", now);
            return;
        }
        buddy.locked.owner = pi;
        buddy.phase = BUDDY_SETTLE;
        buddy.check_at = now + 700000000ull;
        return;
    } else if (!pi || !pa || !me || !finite3h(me) || avatar_wait_for_scene(main)) {
        return buddy_leave_scene();
    }
    if (buddy.phase == BUDDY_IDLE) {
        if (now-q.at >= 3000000000ull) return buddy_finish("请退出菜单后重新选择队友", now);
        if (paused) {
            buddy.waiting = 1;
            buddy_status("正在等待关闭地图或菜单", now);
            return;
        }
        buddy.waiting = 0;
    }
    if (paused || g_warp_left || g_leave.on || g_ctx.sent_downed ||
        in_cutscene(main) || !in_window(pa+0x848, 4) || (int)ld32(pa+0x848) <= 0)
        return buddy_finish("当前无法移动，请恢复操作后再试", now);
    if ((buddy.phase == BUDDY_VERIFY || buddy.phase == BUDDY_SETTLE) && now < buddy.check_at) return;
    if (buddy.phase == BUDDY_STREAM && now >= buddy.deadline)
        return buddy_finish("目的地加载超时，请稍后重试", now);
    buddy_target t;
    const char *why = buddy_pick(&q, me, &t);
    if (why) return buddy_finish(why, now);
    if (buddy.phase == BUDDY_VERIFY) {
        if (buddy_landing_error(me) < 3 && t.distance < 10 && buddy_grounded(anim)) {
            buddy.cooldown = now + 10000000000ull;
            LOG("coop M4 到达 玩家=%d 距离=%.2f 米", t.id, t.distance);
            buddy_finish("已到达队友附近", now);
        } else if (now >= buddy.deadline) buddy_finish("未能确认落地，请重新选择队友", now);
        return;
    }
    if (now < buddy.cooldown) return buddy_finish("传送冷却中，请稍后重试", now);
    if (!buddy_grounded(anim) && !(anim >= COOP_ANIM_JUMP && anim <= COOP_ANIM_CLIMB) &&
        !(anim >= COOP_ANIM_CLIMB_DOWN && anim <= COOP_ANIM_CLIMB_RIGHT))
        return buddy_finish("请结束当前动作或下马后重试", now);
    if (buddy.phase == BUDDY_IDLE) {
        if (t.distance <= 10) return buddy_finish("已在队友附近", now);
        buddy.locked = q;
        buddy.locked.id = t.id;
        buddy.feedback_id = t.id;
        buddy.locked.seat = t.seat;
        char message[160];
        snprintf(message, sizeof message, "正在前往 %s 附近", t.seat.name[0] ? t.seat.name : "队友");
        buddy_status(message, now);
        LOG("coop M4 目标 玩家=%d 水平距离=%.2f 米", t.id, t.horizontal);
        if (!strcmp(g_area_txt, "MainField") && t.horizontal >= 300 && buddy_travel(pa, &t)) {
            buddy.phase = BUDDY_TRAVEL;
            buddy.check_at = now + 8000000000ull;
            buddy.deadline = now + 90000000000ull;
            buddy.until = buddy.deadline;
            return;
        }
    }
    buddy.locked.owner = pi;
    if (buddy.phase == BUDDY_SETTLE || (buddy.phase == BUDDY_IDLE && t.horizontal >= 300 &&
                                        !strcmp(g_area_txt, "MainField"))) {
        buddy.phase = BUDDY_STREAM;
        buddy.deadline = now + 120000000000ull;
        buddy.until = buddy.deadline;
        snprintf(buddy.notice, sizeof buddy.notice, "正在加载 %s 附近的地面    B 取消", t.seat.name[0] ? t.seat.name : "队友");
        coop_buddy_allow_cancel(1);
    }
    if (buddy.phase == BUDDY_STREAM) {
        if (now < buddy.check_at) return;
        if (buddy.stepping && (buddy_landing_error(me) >= 3 || !buddy_grounded(anim))) {
            if (now - buddy.check_at >= 3000000000ull) buddy_finish("未能确认中途落地，请重新选择队友", now);
            return;
        }
        buddy.stepping = 0;
        if (t.horizontal >= 300 || !buddy_spot(main, pa, &t, buddy.landing)) {
            buddy.check_at = now + 700000000ull;
            if (!buddy_stream_step(main, pa, me, &t, buddy.landing)) return;
            if (!coop_buddy_pending(&q, 0)) return buddy_leave_scene();
            if (!buddy_move(pi, pa, me, buddy.landing)) return buddy_finish("暂时无法移动，请站稳后重试", now);
            buddy.stepping = 1;
            return;
        }
    } else if (!buddy_spot(main, pa, &t, buddy.landing))
        return buddy_finish("目的地还没有可用落点，请靠近后重试", now);
    coop_buddy_allow_cancel(0);
    if (!coop_buddy_pending(&q, 0)) return buddy_leave_scene();
    if (!buddy_move(pi, pa, me, buddy.landing))
        return buddy_finish("暂时无法移动，请站稳后重试", now);
    buddy_status("正在确认落地", now);
    buddy.phase = BUDDY_VERIFY;
    buddy.check_at = now + 300000000ull;
    buddy.deadline = now + 3000000000ull;
}
