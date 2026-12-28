// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// N4/N5 多访客：房主开房，两个访客经本机 UDP 各自确认并收到房主 state（房主状态/名册广播）；
// N5 再验可靠事件中继：先到的访客发一条 SHAREDINV，后到的访客经房主收到，发送方自己收不到回流。
#include "../src/s2a_coop_enemy.h"
#include "../src/s2a_coop_inv.h"
#include "../src/s2a_coop_status.h"

#include <arpa/inet.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

void s2a_coop_net_prepare(void);
void s2a_coop_net_frame(const float pos[3], float yaw, float speed, int anim, int anim_seq, int anim_upper,
                        int anim_upper_seq);
int s2a_coop_net_remote(float out[3], float *yaw);
int s2a_coop_net_remote_age_ms(void);
int s2a_coop_net_my_id(void);
int s2a_coop_net_status(s2a_coop_status *out);
int s2a_coop_net_send_event(uint16_t type, const void *data, int len);
int s2a_coop_net_take_sharedinv(s2a_coop_sharedinv *out);
void s2a_coop_net_set_enemies(const s2a_coop_enemy_entry *e, int n);
int s2a_coop_net_remote_enemy_pos(uint32_t hash, float pos[3], float rot[4], int *age_ms, char *as, size_t cap);
void s2a_mod_set_remote(const float pos[3]);
void s2a_mod_set_remote(const float pos[3]) { (void)pos; }

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void sleep_ms(int ms) {
    struct timespec ts = {ms / 1000, (long)(ms % 1000) * 1000000L};
    nanosleep(&ts, NULL);
}

static int run_guest(int local_port, int peer_port, const float mypos[3], const float want[3], int is_sender) {
    char path[128];
    snprintf(path, sizeof path, "/tmp/s2a-multi-%d-g%d.ini", (int)getpid(), local_port);
    FILE *f = fopen(path, "w");
    if (!f) return 2;
    fprintf(f, "enabled=1\npeer=127.0.0.1:%d\ncode=abc123\nname=Guest\n", peer_port);
    fclose(f);
    char ps[32];
    snprintf(ps, sizeof ps, "%d", local_port);
    unsetenv("S2A_COOP_PEER"); unsetenv("S2A_COOP_CODE"); unsetenv("S2A_COOP_NAME");
    setenv("S2A_COOP_CONFIG", path, 1);
    setenv("S2A_COOP_PORT", ps, 1);
    double start = now_ms();
    double deadline = start + 5000;
    double hold = start + 2000;   // 保证两个访客同时在线的窗口，覆盖广播到非主访客与事件中继
    int matched = 0, arrivals = 0, fresh = 0;
    int sent = 0, got_relay = 0, self_back = 0, got_enemy = 0, enemy_miss = 0;
    const uint32_t enemy_hash = 0x5A5A1234u;
    const float enemy_pos[3] = {10.0f, 11.0f, 12.0f};
    s2a_coop_net_prepare();
    while (now_ms() < deadline) {
        s2a_coop_net_frame(mypos, 0, 0, 0, 0, 0, 0);
        float rem[3];
        int age = s2a_coop_net_remote_age_ms();
        int have = s2a_coop_net_remote(rem, NULL);
        if (have && age >= 0 && age < 100 && rem[0] == want[0] && rem[1] == want[1] && rem[2] == want[2])
            matched = 1;
        if (have && age >= 0) {
            if (age < 15 && !fresh) fresh = 1, arrivals++;
            else if (age > 25) fresh = 0;
        }
        if (is_sender && matched && !sent && now_ms() > start + 600) {
            s2a_coop_sharedinv si;
            memset(&si, 0, sizeof si);
            si.kind = S2A_COOP_SINV_ITEM;
            si.delta = 7;
            snprintf(si.name, sizeof si.name, "Item_Fruit_A");
            uint8_t body[S2A_COOP_SHAREDINV_SIZE];
            s2a_coop_sharedinv_encode(&si, body);
            sent = s2a_coop_net_send_event(S2A_COOP_EV_SHAREDINV, body, (int)sizeof body);
        }
        if (!is_sender && matched) {
            s2a_coop_enemy_entry ee;
            memset(&ee, 0, sizeof ee);
            ee.hash = enemy_hash;
            ee.flags = S2A_COOP_ENEMY_POS | S2A_COOP_ENEMY_LOADED;
            memcpy(ee.pos, enemy_pos, sizeof ee.pos);
            snprintf(ee.as, sizeof ee.as, "Wait");
            s2a_coop_net_set_enemies(&ee, 1);
        } else if (is_sender) {
            float ep[3];
            int seen = s2a_coop_net_remote_enemy_pos(enemy_hash, ep, NULL, NULL, NULL, 0) && ep[0] == enemy_pos[0] &&
                       ep[1] == enemy_pos[1] && ep[2] == enemy_pos[2];
            if (seen) got_enemy = 1;
            else if (got_enemy) enemy_miss++;   // 合并后不应因房主/其他来源的空包丢失已见条目
        }
        s2a_coop_sharedinv got;
        while (s2a_coop_net_take_sharedinv(&got)) {
            if (got.delta == 7 && !strcmp(got.name, "Item_Fruit_A")) {
                if (is_sender) self_back = 1;
                else got_relay = 1;
            }
        }
        if (matched && now_ms() >= hold) break;
        sleep_ms(10);
    }
    unlink(path);
    s2a_coop_status st;
    memset(&st, 0, sizeof st);
    int ok = s2a_coop_net_status(&st) && st.connected && st.players == 2 && matched && arrivals >= 12;
    if (is_sender) ok = ok && sent && !self_back && got_enemy && enemy_miss == 0;
    else ok = ok && got_relay;
    if (!ok) {
        fprintf(stderr, "multi guest %d: connected=%d players=%d matched=%d arrivals=%d sent=%d relay=%d self=%d enemy=%d\n",
                local_port, st.connected, st.players, matched, arrivals, sent, got_relay, self_back, got_enemy);
        return 1;
    }
    return 0;
}

int main(void) {
    int hp = 45000 + (int)(getpid() % 8000) * 2;
    int g1 = hp + 1, g2 = hp + 2;
    const float host_pos[3] = {1, 2, 3}, p1[3] = {-4, 5, 6}, p2[3] = {7, 8, 9};
    pid_t c1 = fork();
    if (c1 == 0) { sleep_ms(150); _exit(run_guest(g1, hp, p1, host_pos, 1)); }
    pid_t c2 = fork();
    if (c2 == 0) { sleep_ms(300); _exit(run_guest(g2, hp, p2, host_pos, 0)); }

    char path[128];
    snprintf(path, sizeof path, "/tmp/s2a-multi-%d-host.ini", (int)getpid());
    FILE *f = fopen(path, "w");
    if (!f) return 2;
    fputs("enabled=1\ncode=abc123\nname=Host\n", f);
    fclose(f);
    char ps[32];
    snprintf(ps, sizeof ps, "%d", hp);
    unsetenv("S2A_COOP_PEER"); unsetenv("S2A_COOP_CODE"); unsetenv("S2A_COOP_NAME");
    setenv("S2A_COOP_CONFIG", path, 1);
    setenv("S2A_COOP_PORT", ps, 1);
    s2a_coop_net_prepare();
    double deadline = now_ms() + 5200;
    int host_seen = 0, host_bad = 0;
    while (now_ms() < deadline) {
        s2a_coop_net_frame(host_pos, 0, 0, 0, 0, 0, 0);
        float rem[3];
        if (s2a_coop_net_remote(rem, NULL)) {
            host_seen = 1;
            if (rem[0] != p1[0] || rem[1] != p1[1] || rem[2] != p1[2]) host_bad++;
        }
        sleep_ms(20);
    }
    if (!host_seen || host_bad) fprintf(stderr, "multi host: seen=%d bad=%d（主访客单人替身只跟主访客）\n", host_seen, host_bad);
    s2a_coop_status st;
    memset(&st, 0, sizeof st);
    int ok = s2a_coop_net_status(&st) && st.connected && st.peer_count == 2 && st.players == 3 && host_seen && host_bad == 0;
    if (!ok) fprintf(stderr, "multi host: connected=%d peers=%d players=%d\n", st.connected, st.peer_count, st.players);
    int r1 = 0, r2 = 0, d1 = 0, d2 = 0;
    for (int i = 0; i < 300; i++) {
        if (!d1 && waitpid(c1, &r1, WNOHANG) == c1) d1 = 1;
        if (!d2 && waitpid(c2, &r2, WNOHANG) == c2) d2 = 1;
        if (d1 && d2) break;
        if (i == 299) { kill(c1, SIGTERM); kill(c2, SIGTERM); }
        sleep_ms(20);
    }
    unlink(path);
    int e1 = WIFEXITED(r1) ? WEXITSTATUS(r1) : -1, e2 = WIFEXITED(r2) ? WEXITSTATUS(r2) : -1;
    if (!ok || e1 || e2) {
        printf("✗ t_s2a_coop_net_multi：host=%d g1=%d g2=%d\n", ok ? 0 : 1, e1, e2);
        return 1;
    }
    printf("✓ t_s2a_coop_net_multi（房主 + 2 访客状态广播 + 事件中继 + 世界包中继）\n");
    return 0;
}
