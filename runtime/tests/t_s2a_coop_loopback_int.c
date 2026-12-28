// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// 集成回环：房主 + 访客真实 UDP，访客经 W 线桥把 12 类 W 事件 + GONE + F4 AREAFX 送上线；
// 房主收包排入 s2a_coop_events_apply 汇聚，再由 s2a_coop_w_land 增量读取，验证「发送 → 线格式 → 接收 → apply → 读取」全链路；
// 同时验幂等（重复 GONE/STORY 只落地一次）、F4 AREAFX 路由、代次切换后旧代清空且新事件可读。
#include <arpa/inet.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../src/s2a_coop_w_bridge.h"
#include "../src/s2a_coop_pvp.h"

void s2a_coop_net_prepare(void);
void s2a_coop_net_frame(const float pos[3], float yaw, float speed, int anim, int anim_seq, int anim_upper,
                        int anim_upper_seq);
int s2a_coop_net_remote(float out[3], float *yaw);
int s2a_coop_net_remote_age_ms(void);
int s2a_coop_net_send_event(uint16_t type, const void *data, int len);
int s2a_coop_net_take_gone(s2a_coop_gone *out);
int s2a_coop_net_take_enemy_weapon(s2a_coop_enemy_weapon *out);
int s2a_coop_net_take_enemy_weapon_rest(s2a_coop_enemy_weapon_rest *out);
int s2a_coop_net_take_misc_event(uint16_t *type, uint8_t *out, size_t cap, int *len);
int s2a_coop_net_take_progev(uint16_t *type, uint8_t *out, size_t cap, int *len);
int s2a_coop_net_take_obj_event(uint16_t *type, uint8_t *out, size_t cap, int *len);
int s2a_coop_net_take_sharedinv(s2a_coop_sharedinv *out);
int s2a_coop_net_take_areafx(s2a_coop_area_fx *out);

static int test_gone_flag(const char *n, size_t cap) { (void)cap; return !strncmp(n, "MainField_", 10) && strlen(n) > 10; }
static int test_weapon_name(const char *n, size_t cap) { (void)cap; return !strncmp(n, "Weapon_", 7) && strlen(n) > 7; }

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}
static void sleep_ms(int ms) {
    struct timespec ts = {ms / 1000, (long)(ms % 1000) * 1000000L};
    nanosleep(&ts, NULL);
}

static int bridge_send(uint16_t type, const uint8_t *data, int len) {
    return s2a_coop_net_send_event(type, data, len);
}

static int run_guest(int local_port, int peer_port, const float mypos[3], const float want[3]) {
    char path[128];
    snprintf(path, sizeof path, "/tmp/s2a-int-%d-g.ini", (int)getpid());
    FILE *f = fopen(path, "w");
    if (!f) return 2;
    fprintf(f, "enabled=1\npeer=127.0.0.1:%d\ncode=abc123\nname=Guest\n", peer_port);
    fclose(f);
    char ps[32];
    snprintf(ps, sizeof ps, "%d", local_port);
    unsetenv("S2A_COOP_PEER"); unsetenv("S2A_COOP_CODE"); unsetenv("S2A_COOP_NAME");
    setenv("S2A_COOP_CONFIG", path, 1);
    setenv("S2A_COOP_PORT", ps, 1);
    double t0 = now_ms(), deadline = t0 + 5000;
    int sent = 0;
    s2a_coop_w_sender w;
    s2a_coop_w_sender_init(&w, 5);
    s2a_coop_net_prepare();
    while (now_ms() < deadline) {
        s2a_coop_net_frame(mypos, 0, 0, 0, 0, 0, 0);
        float rem[3];
        if (!sent && s2a_coop_net_remote(rem, NULL) && s2a_coop_net_remote_age_ms() >= 0 &&
            s2a_coop_net_remote_age_ms() < 500) {
            float pos[3] = {1, 2, 3}, dir[3] = {0, 1, 0}, from[2] = {4, 5};
            s2a_coop_w_send_switch(&w, bridge_send, 0x1234, 7, 1);
            s2a_coop_w_send_switch(&w, bridge_send, 0x1234, 7, 1);   // 桥去重
            s2a_coop_w_send_switch_hit(&w, bridge_send, 0x2222, 7, 1);
            s2a_coop_w_send_story(&w, bridge_send, "Demo004_0", "Entry1", pos, 7);
            s2a_coop_w_send_story(&w, bridge_send, "Demo004_0", "Entry1", pos, 7);   // 桥去重
            s2a_coop_w_send_chest_shut(&w, bridge_send, 0x3333, 7, pos, 0);
            s2a_coop_w_send_gate_ride(&w, bridge_send, pos, "Demo004_0");
            s2a_coop_w_send_gate_leave(&w, bridge_send, 7, "MainField");
            s2a_coop_w_send_tree(&w, bridge_send, 0x4444, 7, dir, 1);
            s2a_coop_w_send_tree_hit(&w, bridge_send, 0x4444, 7, 500, from);
            s2a_coop_w_send_fire(&w, bridge_send, 0x5555, 7, pos, 1, 0);
            s2a_coop_drop d;
            memset(&d, 0, sizeof d);
            d.id = 0x80000010u; d.area = 7; d.life = 300; strcpy(d.name, "Item_Fruit_A");
            s2a_coop_w_send_drop(&w, bridge_send, &d);
            s2a_coop_w_send_drop_gone(&w, bridge_send, 0x80000010u, S2A_COOP_DROP_PICKED);
            s2a_coop_sharedinv si;
            memset(&si, 0, sizeof si);
            si.kind = S2A_COOP_SINV_ITEM; si.delta = 1; strcpy(si.name, "Item_Fruit_A");
            s2a_coop_w_send_sharedinv(&w, bridge_send, &si);
            // GONE（重复发两次，测接收侧幂等）+ F4 AREAFX 路由
            s2a_coop_gone g;
            memset(&g, 0, sizeof g);
            strcpy(g.flag, "MainField_Test_01");
            uint8_t gb[S2A_COOP_GONE_SIZE];
            s2a_coop_gone_encode(&g, gb);
            s2a_coop_net_send_event(S2A_COOP_EV_GONE, gb, (int)sizeof gb);
            s2a_coop_net_send_event(S2A_COOP_EV_GONE, gb, (int)sizeof gb);
            // 再直接重发一条 STORY 测 apply 幂等
            s2a_coop_story st;
            memset(&st, 0, sizeof st);
            strcpy(st.flow, "Demo004_0"); strcpy(st.entry, "Entry1"); st.area = 7;
            uint8_t sb[112];
            s2a_coop_story_encode(&st, sb);
            s2a_coop_net_send_event(S2A_COOP_EV_STORY, sb, (int)sizeof sb);
            // 非法长度 STORY（应被线路校验拒绝、不落地）
            s2a_coop_net_send_event(S2A_COOP_EV_STORY, sb, 10);
            s2a_coop_area_fx fx;
            memset(&fx, 0, sizeof fx);
            fx.kind = S2A_COOP_AREAFX_ARROW; fx.flags = S2A_COOP_ARROW_NORMAL; fx.damage = 4;
            fx.pos[1] = 1; fx.dir[2] = -1;
            s2a_coop_net_send_event(9, &fx, (int)sizeof fx);
            sent = 1;
        }
        if (sent && now_ms() > t0 + 1600) break;
        sleep_ms(10);
    }
    unlink(path);
    return sent ? 0 : 1;
}

static int run_host(int local_port, const float mypos[3], const float want[3]) {
    char path[128];
    snprintf(path, sizeof path, "/tmp/s2a-int-%d-h.ini", (int)getpid());
    FILE *f = fopen(path, "w");
    if (!f) return 2;
    fputs("enabled=1\ncode=abc123\nname=Host\n", f);
    fclose(f);
    char ps[32];
    snprintf(ps, sizeof ps, "%d", local_port);
    unsetenv("S2A_COOP_PEER"); unsetenv("S2A_COOP_CODE"); unsetenv("S2A_COOP_NAME");
    setenv("S2A_COOP_CONFIG", path, 1);
    setenv("S2A_COOP_PORT", ps, 1);
    s2a_coop_events_apply a;
    s2a_coop_w_land land;
    s2a_coop_events_apply_init(&a, S2A_COOP_MAX_PLAYERS, 5);
    s2a_coop_w_land_init(&land, 5);
    int seen_types[64], seen_n = 0;
    int gone_count = 0, prog_count = 0, story_key = 0, switch_key = 0, areafx_ok = 0, inv_seen = 0;
    double deadline = now_ms() + 4500;
    s2a_coop_net_prepare();
    while (now_ms() < deadline) {
        s2a_coop_net_frame(mypos, 0, 0, 0, 0, 0, 0);
        uint64_t nowms = (uint64_t)now_ms();
        s2a_coop_gone g;
        while (s2a_coop_net_take_gone(&g)) {
            s2a_coop_events_apply_event(&a, S2A_COOP_EV_GONE, (const uint8_t *)&g, sizeof g, 0, nowms);
            seen_types[seen_n++ % 64] = S2A_COOP_EV_GONE;
        }
        s2a_coop_enemy_weapon w;
        while (s2a_coop_net_take_enemy_weapon(&w)) s2a_coop_events_apply_event(&a, S2A_COOP_EV_ENEMY_WEAPON, (const uint8_t *)&w, sizeof w, 0, nowms);
        s2a_coop_enemy_weapon_rest r;
        while (s2a_coop_net_take_enemy_weapon_rest(&r)) s2a_coop_events_apply_event(&a, S2A_COOP_EV_ENEMY_WEAPON_REST, (const uint8_t *)&r, sizeof r, 0, nowms);
        uint16_t type = 0;
        uint8_t buf[116];
        int len = 0;
        while (s2a_coop_net_take_misc_event(&type, buf, sizeof buf, &len)) {
            if (s2a_coop_events_apply_event(&a, type, buf, (size_t)len, 0, nowms) && seen_n < 64) seen_types[seen_n++] = type;
        }
        while (s2a_coop_net_take_progev(&type, buf, sizeof buf, &len)) {
            if (seen_n < 64) seen_types[seen_n++] = type;
            s2a_coop_events_apply_event(&a, type, buf, (size_t)len, 0, nowms);
        }
        while (s2a_coop_net_take_obj_event(&type, buf, sizeof buf, &len)) {
            if (seen_n < 64) seen_types[seen_n++] = type;
            s2a_coop_events_apply_event(&a, type, buf, (size_t)len, 0, nowms);
        }
        s2a_coop_sharedinv si;
        while (s2a_coop_net_take_sharedinv(&si)) {
            if (s2a_coop_events_apply_event(&a, S2A_COOP_EV_SHAREDINV, (const uint8_t *)&si, sizeof si, 0, nowms)) {
                if (seen_n < 64) seen_types[seen_n++] = S2A_COOP_EV_SHAREDINV;
                if (!strcmp(si.name, "Item_Fruit_A") && si.delta == 1) inv_seen = 1;
            }
        }
        s2a_coop_area_fx fx;
        while (s2a_coop_net_take_areafx(&fx)) {
            if (fx.kind == S2A_COOP_AREAFX_ARROW && fx.damage == 4) areafx_ok = 1;
            if (seen_n < 64) seen_types[seen_n++] = 9;
        }
        s2a_coop_events_apply_frame(&a, nowms);

        s2a_coop_gone gg[4];
        int gn = s2a_coop_w_land_take_gone(&land, &a, gg, 4);
        for (int i = 0; i < gn; i++)
            if (!strcmp(gg[i].flag, "MainField_Test_01")) gone_count++;
        char keys[4][S2A_COOP_PROG_KEY];
        int kn = s2a_coop_w_land_take_prog(&land, &a, keys, 4);
        for (int i = 0; i < kn; i++) {
            prog_count++;
            if (!strcmp(keys[i], "story:Demo004_0/Entry1")) story_key++;
            if (!strcmp(keys[i], "switch:00001234:1")) switch_key++;
        }
        s2a_coop_inv_slot slots[8];
        int sn = 0;
        s2a_coop_w_land_sync_inv(&land, &a, slots, 8, &sn);
        // 等齐：GONE、STORY、F4 AREAFX、共享背包、开关
        if (gone_count && story_key && switch_key && areafx_ok && inv_seen) break;
        sleep_ms(10);
    }
    // 收尾再排空一小段时间（防重复落地延迟到达）
    for (int i = 0; i < 20; i++) {
        s2a_coop_net_frame(mypos, 0, 0, 0, 0, 0, 0);
        s2a_coop_gone gg[4];
        int gn = s2a_coop_w_land_take_gone(&land, &a, gg, 4);
        gone_count += gn;
        char keys[4][S2A_COOP_PROG_KEY];
        int kn = s2a_coop_w_land_take_prog(&land, &a, keys, 4);
        prog_count += kn;
        sleep_ms(10);
    }
    // 检查各类事件类型都经过线路到达
    int need[] = {S2A_COOP_EV_SWITCH, S2A_COOP_EV_SWITCH_HIT, S2A_COOP_EV_STORY, S2A_COOP_EV_CHEST_SHUT,
                  S2A_COOP_EV_GATE_RIDE, S2A_COOP_EV_GATE_LEAVE, S2A_COOP_EV_TREE, S2A_COOP_EV_TREE_HIT,
                  S2A_COOP_EV_FIRE, S2A_COOP_EV_DROP, S2A_COOP_EV_DROP_GONE, S2A_COOP_EV_SHAREDINV, S2A_COOP_EV_GONE, 9};
    int missing = 0;
    for (unsigned i = 0; i < sizeof need / sizeof need[0]; i++) {
        int had = 0;
        for (int k = 0; k < seen_n && k < 64; k++)
            if (seen_types[k] == need[i]) had = 1;
        if (!had) missing |= 1 << i;
    }
    int tree_ok = a.tree_hit_events >= 1 && a.tree_n >= 1 && a.trees[0].life == 500;
    int drop_ok = a.drop_events >= 1 && a.drop_n == 0;
    // 代次切换：清空旧表，新代本地事件可落地读取
    s2a_coop_events_apply_generation(&a, 6);
    s2a_coop_gone ng;
    memset(&ng, 0, sizeof ng);
    strcpy(ng.flag, "MainField_NewGen");
    s2a_coop_events_apply_event(&a, S2A_COOP_EV_GONE, (const uint8_t *)&ng, sizeof ng, 0, 100);
    s2a_coop_gone outg[2];
    int newgen_ok = s2a_coop_w_land_take_gone(&land, &a, outg, 2) == 1 && !strcmp(outg[0].flag, "MainField_NewGen");

    unlink(path);
    int ok = seen_n > 0 && gone_count == 1 && prog_count >= 8 && story_key == 1 && switch_key == 1 && areafx_ok &&
             inv_seen && missing == 0 && newgen_ok && tree_ok && drop_ok;
    if (!ok) {
        fprintf(stderr,
                "int host: frames=%d gone=%d prog=%d story=%d switch=%d areafx=%d inv=%d missing=%#x newgen=%d tree=%u tn=%d life=%d drop=%u dn=%d\n",
                seen_n, gone_count, prog_count, story_key, switch_key, areafx_ok, inv_seen, missing, newgen_ok,
                a.tree_hit_events, a.tree_n, a.tree_n ? a.trees[0].life : -1, a.drop_events, a.drop_n);
    }
    return ok ? 0 : 1;
}

int main(void) {
    s2a_coop_worldev_set_name_validators(test_gone_flag, test_weapon_name);
    int hp = 34000 + (int)(getpid() % 8000) * 2;
    int gp = hp + 1;
    const float host_pos[3] = {1, 2, 3}, guest_pos[3] = {-4, 5, 6};
    pid_t pid = fork();
    if (pid < 0) { perror("fork"); return 2; }
    if (pid == 0) {
        sleep_ms(150);
        _exit(run_guest(gp, hp, guest_pos, host_pos));
    }
    int hr = run_host(hp, host_pos, guest_pos);
    int st = 0;
    for (int i = 0; i < 200; i++) {
        if (waitpid(pid, &st, WNOHANG) == pid) break;
        sleep_ms(20);
    }
    int gr = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    if (hr || gr) {
        printf("✗ t_s2a_coop_loopback_int：host=%d guest=%d\n", hr, gr);
        return 1;
    }
    printf("✓ t_s2a_coop_loopback_int（W 事件发送→线格式→接收→apply→落地读取 + F4 路由/幂等/代次）\n");
    return 0;
}
