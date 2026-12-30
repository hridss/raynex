// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
static int ray_calls, ray_block;
static float terrain_y = 10.25f, shore_x = -INFINITY, slope;
static int fixture_ray(uint64_t main, uint64_t pa, const float from[3], const float to[3], float *hit) {
    ++ray_calls;
    if (!hit) return ray_calls == ray_block;
    float y = terrain_y + (from[2]-30)*slope;
    if (from[0] < shore_x || y > from[1] || y < to[1]) return 0;
    hit[0] = from[0];
    hit[1] = y;
    hit[2] = from[2];
    return ray_block != -1;
}

// 走实际按键入口。地图锁 7 号，暂停页不传玩家号，解除暂停后才从两名候选中选择。
static void buddy_press(uint64_t pi, uint64_t now, int menu) {
    coop_hud h = {.room=players.host_session, .area=42, .owner=pi, .full_map=!menu, .count=2, .choice=2,
                  .arrows={{.id=0, .seat={100,50,"Host"}}, {.id=7, .seat={107,51,"Guest"}}}};
    coop_buddy_buttons(0, now-4);
    coop_buddy_sync(&h, menu);
    coop_buddy_drawn(&h);
    if (menu) {
        assert(!coop_buddy_buttons(768, now-3));
        coop_buddy_buttons(0, now-2);
        coop_buddy_sync(&h, 1);
        coop_buddy_drawn(&h);
    }
    assert(coop_buddy_buttons(1, now) == 2);
    coop_buddy_request q;
    assert(coop_buddy_pending(&q, 1) && q.id == (menu ? -1 : 7));
}

static int warp_calls;
static uint64_t fixture_warp(uint64_t map, uint64_t start, uint64_t actor) {
    assert(!strcmp((char *)map, "MainField/E-6") && !strcmp((char *)start, "TestTower"));
    assert(actor == g_wb+0x2000);
    ++warp_calls;
    return 0;
}

static uint64_t cursor_pane;
static uint64_t fixture_cursor(uint64_t map, uint64_t name, uint64_t arg) {
    assert(!strcmp((char *)name, "Pa_Cursor_00") && !arg);
    return cursor_pane;
}

static void buddy_age_map(uint64_t b, uint64_t pi, uint64_t pa, float *me, float *actual, uint64_t list) {
    uint64_t map = b+0x38000, slate = b+0x3c000, model = b+0x3d000, data = b+0x3e000;
    st64(list+8*0x2a, map);
    st64(list+8*0x2c, slate);
    st64(map, b+A_APP_MAP_VT);
    st64(map+0x3628, model);
    st64(model+0x8d8, data);
    *(uint8_t *)(map+0xfe) = *(uint8_t *)(slate+0xfe) = 2;
    *(uint8_t *)(data+0x38c8) = 1;
    memcpy((void *)(data+0x870), (float[]){-110,30,1}, 12);
    memcpy((void *)(data+0x8b0), (float[]){1,1}, 8);
    map_find_pane = fixture_cursor;
    *(float *)(cursor_pane+0x7c) = *(float *)(cursor_pane+0x8c) = 0;
    uint32_t *pause = (uint32_t *)(b+A_PAUSE_STATE);
    int ages[] = {1999, 2000, 2999, 3000};
    for (int i = 0; i < 4; ++i) {
        uint64_t now = 10000000000ull + i*100000000ull;
        age_ms = ages[i];
        *pause = 2;
        coop_buddy_buttons(0, now-1);
        minimap_tick(b, me, 0, 0);
        coop_buddy_drawn(&received);
        assert(received.count == (i < 3 ? 2 : 0) && received.choice == (i < 3 ? 2 : 0));
        if (i < 3) assert(!strcmp(received.arrows[received.choice-1].seat.name, "Guest"));
        assert(coop_buddy_buttons(1, now) == (i < 3 ? 2 : 1));
        *pause = 0;
        buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+1);
        if (!i) assert(buddy.locked.id == 7 && fabsf(actual[0]-108.7f)<.001f);
        else assert(!memcmp(me, actual, 12) && buddy.phase == BUDDY_IDLE);
        printf("ok   M4 age=%d ms arrows=%d choice=%d moved=%d\n", age_ms, received.count, received.choice,
               memcmp(me, actual, 12) != 0);
        memcpy(actual, me, 12);
        buddy_reset();
    }
    age_ms = 0;
    map_find_pane = NULL;
}

static void buddy_stream_cases(uint64_t b, uint64_t pi, uint64_t pa, float *me, float *actual) {
    coop_buddy_request q;
    for (int i = 0; i < 5; i++) {
        uint64_t now = 50000000000ull + i*130000000000ull;
        memcpy(me, (float[]){10,10,30}, 12);
        memcpy(actual, me, 12);
        players.p[1].pos[0] = 310;
        ray_block = -1;
        buddy_press(pi, now, 0);
        buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+1);
        assert(!memcmp(me, actual, 12) && buddy.phase == BUDDY_STREAM);
        if (i == 0) {
            buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+120000000001ull);
            assert(strstr(buddy.notice, "超时") && !memcmp(me, actual, 12));
        } else {
            ray_block = 0;
            buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+710000000);
            assert(buddy.phase == BUDDY_STREAM && actual[0] > 10 && actual[0] < 300 && !buddy.cooldown);
            float step = actual[0];
            if (i == 1) {
                buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+5000000000ull);
                assert(!buddy.cooldown && actual[0] == step && strstr(buddy.notice, "中途"));
            } else {
                memcpy(me, actual, 12);
                players.p[1].pos[0] = 314;
                terrain_y = 11.0f;
                buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+1409999999);
                assert(actual[0] == step);
                if (i == 2) age_ms = 2000;
                if (i == 3) coop_buddy_buttons(2, now+1409999999);
                buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+1410000000);
                if (i == 4) {
                    assert(fabsf(actual[0]-312.7f)<.001f && fabsf(actual[1]-11.35f)<.001f);
                    memcpy(me, actual, 12);
                    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+1800000000);
                    assert(buddy.cooldown == now+11800000000ull);
                    players.p[1].joined_ns = now+1800000001;
                    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+1800000002);
                    assert(!buddy.notice[0] && !buddy.until);
                    players.p[1].joined_ns = 51;
                } else assert(actual[0] == step && !buddy.cooldown);
            }
        }
        assert(buddy.phase == BUDDY_IDLE && !coop_buddy_pending(&q, 0));
        age_ms = ray_block = 0;
        terrain_y = 10.25f;
        buddy_reset();
    }
    puts("ok   M4 远距直达 5 例，加载超时、中途未落地、目标过期、B 取消、移动后复查及重连清理");
}

static void buddy_boundaries(uint64_t b, uint64_t pi, uint64_t pa, float *me, float *actual) {
    uint64_t now = 20000000000ull;
    uint64_t mgr = b+0x11000, list = b+0x12000, event = b+0x13000;
    uint32_t *pause = (uint32_t *)(b+A_PAUSE_STATE);
    st64(b+A_SCREEN_MGR, mgr);
    *(uint32_t *)(mgr+0x28) = 99;
    st64(mgr+0x30, list);
    st64(b+A_EVENT_MGR, event);
    strcpy(g_area_txt, "MainField");
    buddy_age_map(b, pi, pa, me, actual, list);
    char dir[1024];
    snprintf(dir, sizeof dir, "%s/buddy-points-XXXXXX", getenv("TMPDIR") ?: "/tmp");
    assert(mkdtemp(dir));
    setenv("S2A_ROMFS_OVERLAY", dir, 1);
    unsetenv("S2A_GAME_DATA");
    coop_buddy_request q;
    int errors = 0;
#define BUDDY_EXPECT(cond) do { if (!(cond)) { fprintf(stderr,"FAIL M4 %s\n", #cond); ++errors; } } while (0)
    // 一次改一个条件。失败不留位移、冷却或排队，下一次仍可立即请求。
    for (int i = 0; i < 10; ++i) {
        now += 100000000ull;
        buddy_press(pi, now, 0);
        if (i == 0) players.p[1].pos[0] = 16, players.p[1].pos[1] = 18;  // 6-8-10
        if (i == 1) g_ctx.sent_downed = 1;
        if (i == 2) st64(event+0x1d2b8, b+0x34000);
        if (i == 4) players.p[1].downed = 1;
        if (i == 5) players.p[1].joined_ns++;
        if (i == 6) players.p[1].area = 41;
        if (i == 7) age_ms = 2000;
        if (i == 8) players.p[1].used = 0;
        if (i == 9) terrain_y = 11.51f;
        buddy_tick(b, pi, pa, me, i == 3 ? COOP_ANIM_HORSE_RUN : COOP_ANIM_WAIT, now+1);
        assert(!coop_buddy_pending(&q, 0) && !buddy.cooldown && !memcmp(me, actual, 12) && buddy.notice[0]);
        g_ctx.sent_downed = age_ms = players.p[1].downed = 0;
        players.p[1].pos[0] = 110;
        players.p[1].pos[1] = 10;
        players.p[1].used = 1;
        players.p[1].joined_ns = 51;
        players.p[1].area = 42;
        terrain_y = 10.25f;
        st64(event+0x1d2b8, 0);
    }
    // 水岸一侧无地面。选择坡地上有支撑的一侧并从读回开始计时。
    now += 100000000;
    shore_x = 110;
    terrain_y = 10.85f;
    slope = .5f;
    buddy_press(pi, now, 0);
    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+1);
    assert(actual[0] == 110 && fabsf(actual[2]-31.3f)<.001f && fabsf(actual[1]-11.85f)<.001f);
    memcpy(me, actual, 12);
    now += 400000000;
    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now);
    assert(buddy.cooldown == now+10000000000ull);
    shore_x = -INFINITY;
    slope = 0;
    terrain_y = 10.25f;
    memcpy(me, (float[]){10,10,30}, 12);
    memcpy(actual, me, 12);
    buddy_press(pi, now+9999999900ull, 1);
    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+9999999999ull);
    assert(!memcmp(actual, me, 12) && !coop_buddy_pending(&q, 0));
    now += 10000000000ull;
    buddy_press(pi, now, 1);
    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now);
    assert(buddy.locked.id == 0 && fabsf(actual[0]-38.7f)<.001f);
    memcpy(me, actual, 12);
    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+400000000);
    assert(buddy.cooldown == now+10400000000ull);
    players.host_session++;
    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+500000000);
    BUDDY_EXPECT(!buddy.until && !buddy.cooldown && !buddy.notice[0]);
    players.host_session--;
    buddy_reset();
    memcpy(me, (float[]){10,10,30}, 12);
    memcpy(actual, me, 12);
    // 同一房间同一 PlayerInfo，暂停期间切入读档画面，下一帧已回到同区。
    now += 12000000000ull;
    buddy_press(pi, now, 0);
    *pause = 2;
    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+1);
    BUDDY_EXPECT(buddy.notice[0] && coop_buddy_pending(&q, 1));
    st64(list+8*0x55, b+0x35000);
    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+2);
    *pause = 0;
    st64(list+8*0x55, 0);
    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+3);
    BUDDY_EXPECT(!coop_buddy_pending(&q, 0) && !memcmp(me, actual, 12) && !buddy.until);
    buddy_reset();
    memcpy(actual, me, 12);
    // 菜单排队后同一房主重连，两个席位都已重新建立。
    now += 100000000;
    buddy_press(pi, now, 1);
    players.p[0].joined_ns = players.p[1].joined_ns = now+1;
    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+2);
    BUDDY_EXPECT(!coop_buddy_pending(&q, 0) && !memcmp(me, actual, 12));
    players.p[0].joined_ns = 50;
    players.p[1].joined_ns = 51;
    buddy_reset();
    memcpy(actual, me, 12);
    // 299.99 米走近距，300 米无中转点且远端地面尚未装入，应留下加载请求。
    now += 100000000;
    players.p[1].pos[0] = 309.99f;
    buddy_press(pi, now, 0);
    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+1);
    assert(buddy.phase == BUDDY_VERIFY && fabsf(actual[0]-308.69f)<.001f);
    buddy_reset();
    memcpy(actual, me, 12);
    now += 100000000;
    ray_block = -1;
    players.p[1].pos[0] = 310;
    buddy_press(pi, now, 0);
    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+1);
    BUDDY_EXPECT(buddy.phase != BUDDY_IDLE && buddy.phase != BUDDY_VERIFY && !memcmp(me, actual, 12));
    ray_block = 0;
    buddy_reset();
    char path[1100];
    snprintf(path, sizeof path, "%s/coop_warp_points.txt", dir);
    FILE *points = fopen(path, "w");
    assert(points);
    fputs("E-6 GoddessTest 310 10 30\nE-6 TestTower 230 10 30\nE-6 Wrong 220 10 30\n", points);
    fclose(points);
    buddy_warp_event = fixture_warp;
    const uint64_t ev = b+0x34000, flow = b+0x36000;
    st64(ev+0x68, flow);
    for (int i = 0; i < 7; ++i) {
        now += 100000000000ull;
        players.p[1].pos[0] = 310;
        memcpy(me, (float[]){10,10,30}, 12);
        memcpy(actual, me, 12);
        ray_calls = 0;
        buddy_press(pi, now, 0);
        buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+1);
        assert(warp_calls == i+1 && buddy.phase == BUDDY_TRAVEL && !ray_calls);
        if (!i) {
            buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+8000000001ull);
            assert(strstr(buddy.notice, "未启动"));
        } else {
            strcpy((char *)flow, i == 1 ? "Demo100_0" : "Demo005_0");
            st64(event+0x1d2b8, ev);
            buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+100000000);
            st64(event+0x1d2b8, 0);
            if (i == 1) {
                // 其他过场结束不能作为原生旅行成功信号。
                buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+1100000000);
                BUDDY_EXPECT(!ray_calls && !memcmp(actual, me, 12));
            } else if (i == 2) {
                st64(list+8*0x55, b+0x35000);
                buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+90000000001ull);
                st64(list+8*0x55, 0);
                assert(strstr(buddy.notice, "超时"));
            } else if (i == 3 || i == 4) {
                if (i == 3) players.p[1].used = 0;
                else players.p[1].joined_ns++;
                buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+200000000);
                players.p[1].used = 1;
                players.p[1].joined_ns = 51;
                buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+1100000000);
                assert(!ray_calls && !memcmp(actual, me, 12));
            } else {
                st64(list+8*0x55, b+0x35000);
                buddy_tick(b, 0, 0, NULL, COOP_ANIM_WAIT, now+200000000);
                BUDDY_EXPECT(buddy.phase == BUDDY_TRAVEL && !ray_calls);
                st64(list+8*0x55, 0);
                // 到达中转点后目标已走了 8 米，原来的落点和高度均失效。
                me[0] = actual[0] = 230;
                players.p[1].pos[0] = 318;
                terrain_y = 11;
                buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+300000000);
                assert(!ray_calls && !buddy.cooldown);
                if (i == 6) {
                    // 中转完成后的稳定期再次读档，不能将第二次读档也当成本次旅行的一部分。
                    st64(list+8*0x55, b+0x35000);
                    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+350000000);
                    st64(list+8*0x55, 0);
                    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+1200000000);
                    assert(!ray_calls && actual[0] == 230 && !buddy.until && !coop_buddy_pending(&q, 0));
                    buddy_reset();
                    continue;
                }
                buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+1100000000);
                BUDDY_EXPECT(ray_calls && fabsf(actual[0]-316.7f)<.001f && fabsf(actual[1]-11.35f)<.001f);
                memcpy(me, actual, 12);
                buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+1500000000);
                BUDDY_EXPECT(buddy.cooldown == now+11500000000ull);
            }
        }
        BUDDY_EXPECT(!coop_buddy_pending(&q, 0) && buddy.phase == BUDDY_IDLE);
        assert(!coop_buddy_buttons(0, now+92000000000ull));
        buddy_reset();
    }
    buddy_warp_event = NULL;
    puts("ok   M4 中转 7 例，未启动、非旅行过场、90s 超时、掉线、复用、PlayerInfo 重建与移动目标、连续加载");
    assert(!unlink(path));
    buddy_stream_cases(b, pi, pa, me, actual);
    assert(!rmdir(dir));
    unsetenv("S2A_ROMFS_OVERLAY");
    g_area_txt[0] = 0;
    assert(!errors);
#undef BUDDY_EXPECT
    puts("ok   M4 10 种不移动、临水缺地和坡地、失败重试、10m/10s、菜单选 0、读档换房重连、299.99/300m");
}
static void test_buddy(void) {
    uint8_t *mem = calloc(1, 0x2000000);
    assert(mem);
    uint64_t b = g_wb = (uintptr_t)mem, pi = b + 0x1000, pa = b + 0x2000;
    g_ws = 0x2000000;
    g_area_hash = 42;
    uint64_t phys = b+0x5000, body = b+0x6000, cell = b+0x7000;
    st64(b+BOTW_PINFO_OFF, pi);
    st64(pi+0x60, pa);
    st64(pa+0x578, phys);
    st64(phys+0x80, body);
    st64(body+0x410, cell);
    float *actual = (float *)(cell+0x1c0), *me = (float *)(pi+0x88);
    memcpy(me, (float[]){10,10,30}, 12);
    memcpy(actual, me, 12);
    *(float *)(pa+0x860) = *(float *)(pa+0x20d0) = 11;
    *(uint32_t *)(pa+0x848) = 12;
    g_ctx.prev_life = 12;
    buddy_ray = fixture_ray;
    cursor_pane = b+0x8000;
    map_find_pane = fixture_cursor;
    coop_hud frame = {.full_map=1, .count=2, .arrows={{.x=20, .y=-40}, {.x=20, .y=40}}};
    *(float *)(cursor_pane+0x7c) = 20;
    *(float *)(cursor_pane+0x8c) = 40;
    assert(map_choice(b, &frame) == 2);
    *(float *)(cursor_pane+0x8c) = NAN;
    assert(!map_choice(b, &frame));
    map_find_pane = NULL;
    self_id = 1;
    age_ms = 0;
    s2a_coop_roster_init(&players, 15);
    assert(s2a_coop_roster_join(&players, 0, 100, "Host", 50));
    assert(s2a_coop_roster_join(&players, 7, 107, "Guest", 51));
    assert(s2a_coop_roster_update(&players, 0, 100, 42, (float[]){40,10,30}, 1, 0, 60));
    assert(s2a_coop_roster_update(&players, 7, 107, 42, (float[]){110,10,30}, 1, 0, 61));
    coop_buddy_request q = {.room=15, .owner=pi, .area=42, .id=-1};
    buddy_target t;
    assert(!buddy_pick(&q, me, &t) && t.id == 0);
    q.id = 7;
    q.seat = (coop_seat){107,51,"Guest"};
    age_ms = 1999;
    assert(!buddy_pick(&q, me, &t) && t.id == 7);
    FILE *points = tmpfile();
    assert(points);
    fputs("A-2 GoddessTest 110 10 30\nB-3 Test 210 10 30\nC-4 Far 400 10 30\n", points);
    buddy_waypoint wp;
    rewind(points);
    t.horizontal = 300;
    assert(!buddy_waypoint_read(points, &t, &wp)); // 只节省了 200 米
    rewind(points);
    t.horizontal = 301;
    assert(buddy_waypoint_read(points, &t, &wp) && !strcmp(wp.section, "B-3"));
    fclose(points);
    points = tmpfile();
    assert(points);
    fputs("D-4 Limit 1310 10 30\n", points);
    t.horizontal = 1500;
    rewind(points);
    assert(!buddy_waypoint_read(points, &t, &wp));
    fputs("D-4 Inside 1309.9 10 30\n", points);
    rewind(points);
    assert(buddy_waypoint_read(points, &t, &wp) && !strcmp(wp.start, "Inside"));
    fclose(points);
    age_ms = 2000;
    assert(buddy_pick(&q, me, &t));
    age_ms = 0;
    players.p[1].joined_ns++;
    assert(buddy_pick(&q, me, &t));
    players.p[1].joined_ns--;
    players.p[1].anim = COOP_ANIM_FALL;
    assert(buddy_pick(&q, me, &t));
    players.p[1].anim = COOP_ANIM_WAIT;
    players.p[1].area = 41;
    assert(buddy_pick(&q, me, &t));
    players.p[1].area = 42;
    assert(!buddy_pick(&q, me, &t));
    float spot[3];
    ray_calls = 0;
    ray_block = 3; // 第一处头顶有障碍，改试左侧
    assert(buddy_spot(b, pa, &t, spot));
    assert(ray_calls == 6 && fabsf(spot[2]-31.3f) < .001f);
    ray_block = -1;
    assert(!buddy_spot(b, pa, &t, spot));
    ray_block = 0;
    uint64_t now = 2000000000ull;
    coop_hud h = {.room=15, .area=42, .owner=pi, .full_map=1, .count=1, .choice=1,
                  .arrows={{.id=7, .seat={107,51,"Guest"}}}};
    coop_buddy_buttons(0, now-1);
    coop_buddy_sync(&h, 0);
    coop_buddy_drawn(&h);
    assert(coop_buddy_buttons(1, now) == 2);
    *(uint32_t *)(b + A_PAUSE_STATE) = 2;
    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+1);
    assert(!memcmp(actual, me, 12));
    *(uint32_t *)(b + A_PAUSE_STATE) = 0;
    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+2);
    assert(fabsf(actual[0]-108.7f)<.001f && fabsf(actual[1]-10.6f)<.001f && actual[2]==30);
    assert(*(float *)(pa+0x860) == actual[1] && *(float *)(pa+0x20d0) == actual[1]);
    assert(!buddy.cooldown && me[0] == 10); // 尚未回读到达
    memcpy(me, actual, 12);
    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+800000000);
    assert(buddy.cooldown == now+10800000000ull && !coop_buddy_pending(&q, 0));
    actual[0] = 120;
    buddy_tick(b, pi, pa, me, COOP_ANIM_WAIT, now+900000000);
    assert(actual[0] == 120);
    buddy_reset();
    memcpy(me, (float[]){10,10,30}, 12);
    memcpy(actual, me, 12);
    buddy_boundaries(b, pi, pa, me, actual);
    free(mem);
    g_wb = g_ws = g_area_hash = 0;
    puts("ok   M4 同区三人、状态年龄、换人、探地与净空、解除暂停、落地回读和停止位移");
}
