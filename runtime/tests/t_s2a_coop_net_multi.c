// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// N4/N5 多访客：房主开房，两个访客经本机 UDP 各自确认并收到房主 state（房主状态/名册广播）；
// N5 再验可靠事件中继：先到的访客发一条 SHAREDINV 和一条 AREAFX，后到的访客经房主收到两者，
// 发送方自己收不到回流。AREAFX 走的是「房主中继、来源写进事件类型高字节」的路径（三人房伤害链）。
#include "../src/s2a_coop_enemy.h"
#include "../src/s2a_coop_misc_events.h"
#include "../src/s2a_coop_roster.h"
#include "../src/s2a_coop_inv.h"
#include "../src/s2a_coop_pvp.h"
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
int s2a_coop_net_pending_event_count(void);
int s2a_coop_net_take_areafx(s2a_coop_area_fx *out);
int s2a_coop_net_remote_count(void);
int s2a_coop_net_remote_ids(uint8_t *ids, int cap);
int s2a_coop_net_remote_of(uint8_t id, float pos[3], float *yaw, int *age_ms);
static const float kGuest1Pos[3] = {-4.0f, 5.0f, 6.0f};   // 与 main 里的 p1 一致：sender 的固定位置
void s2a_coop_net_set_enemies(const s2a_coop_enemy_entry *e, int n);
int s2a_coop_net_remote_enemy_pos(uint32_t hash, float pos[3], float rot[4], int *age_ms, char *as, size_t cap);
void s2a_mod_set_remote(const float pos[3]);
void s2a_mod_set_remote(const float pos[3]) { (void)pos; }

const s2a_coop_roster *s2a_coop_net_roster(void);
int s2a_coop_net_take_misc_event_from(uint8_t *, uint16_t *, uint8_t *, size_t, int *);
static int got_downed_from_one(void) {
    uint8_t from = 255, data[116];
    uint16_t type;
    int len;
    s2a_coop_revive e;
    return s2a_coop_net_take_misc_event_from(&from, &type, data, sizeof data, &len) &&
           from == 1 && type == S2A_COOP_EV_REVIVE && s2a_coop_revive_decode(data, len, &e) &&
           e.what == S2A_COOP_REVIVE_EV_DOWNED && e.seconds == 30;
}

static int names_match(void) {
    const s2a_coop_roster *r = s2a_coop_net_roster();
    if (!r || r->n != 2) return 0;
    for (int i = 0; i < S2A_COOP_ROSTER_MAX; i++) {
        if (!r->p[i].used) continue;
        if (strcmp(r->p[i].name, r->p[i].id == 0 ? "Host" : r->p[i].id == 1 ? "First" : "Second")) return 0;
    }
    return 1;
}

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void sleep_ms(int ms) {
    struct timespec ts = {ms / 1000, (long)(ms % 1000) * 1000000L};
    nanosleep(&ts, NULL);
}

static int run_guest(int local_port, int peer_port, const float mypos[3], const float want[3], int ready_fd) {
    const int is_sender = ready_fd >= 0;
    char path[128];
    snprintf(path, sizeof path, "/tmp/s2a-multi-%d-g%d.ini", (int)getpid(), local_port);
    FILE *f = fopen(path, "w");
    if (!f) return 2;
    fprintf(f, "enabled=1\npeer=127.0.0.1:%d\ncode=abc123\nname=%s\n", peer_port, is_sender ? "First" : "Second");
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
    int sent = 0, posted_extra = 0, received_extra = 0, extra_ordered = 1;
    int got_relay = 0, self_back = 0, got_enemy = 0, enemy_miss = 0;
    int down = 0, sent_fx = 0, got_fx = 0, self_fx = 0, peer_seen = 0;
    const float fx_pos[3] = {20.0f, 21.0f, 22.0f};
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
        if (matched && ready_fd >= 0) {
            if (write(ready_fd, "1", 1) != 1) break;
            close(ready_fd);
            ready_fd = -1;
        }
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
            s2a_coop_revive rv = {.what = S2A_COOP_REVIVE_EV_DOWNED, .seconds = 30};
            s2a_coop_net_send_event(S2A_COOP_EV_REVIVE, &rv, sizeof rv);
            s2a_coop_area_fx fx;
            memset(&fx, 0, sizeof fx);
            fx.kind = S2A_COOP_AREAFX_ARROW;
            fx.flags = S2A_COOP_ARROW_NORMAL;
            fx.damage = 4;
            memcpy(fx.pos, fx_pos, sizeof fx_pos);
            fx.dir[2] = 1.0f;
            sent_fx = s2a_coop_net_send_event(S2A_COOP_EV_AREAFX, &fx, (int)sizeof fx);
            for (int j = 1; j <= 12; j++) {
                si.delta = 10 + j;
                s2a_coop_sharedinv_encode(&si, body);
                posted_extra += s2a_coop_net_send_event(S2A_COOP_EV_SHAREDINV, body, (int)sizeof body);
            }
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
            if (got.delta > 10) {
                received_extra++;
                if (got.delta != 10 + received_extra) extra_ordered = 0;
            }
            if (got.delta == 7 && !strcmp(got.name, "Item_Fruit_A")) {
                if (is_sender) self_back = 1;
                else got_relay = 1;
            }
        }
        down += got_downed_from_one();
        s2a_coop_area_fx fxgot;
        while (s2a_coop_net_take_areafx(&fxgot)) {
            if (fxgot.pos[0] == fx_pos[0] && fxgot.pos[1] == fx_pos[1] && fxgot.pos[2] == fx_pos[2]) {
                if (is_sender) self_fx = 1;
                else got_fx = 1;
            }
        }
        // A4 多人远端表：非发送方应同时看到房主（id 0）和另一位访客（id 1）。
        if (!is_sender) {
            float ppos[3];
            if (s2a_coop_net_remote_count() >= 2 && s2a_coop_net_remote_of(1, ppos, NULL, NULL) &&
                ppos[0] == kGuest1Pos[0] && ppos[1] == kGuest1Pos[1] && ppos[2] == kGuest1Pos[2])
                peer_seen = 1;
        }
        if (matched && now_ms() >= hold) break;
        sleep_ms(10);
    }
    unlink(path);
    s2a_coop_status st;
    memset(&st, 0, sizeof st);
    int ok = s2a_coop_net_status(&st) && st.connected && st.players == 3 && matched && arrivals >= 12;
    ok = ok && names_match() && down == !is_sender;
    ok = ok && extra_ordered && (is_sender ? posted_extra == 12 && received_extra == 0 : received_extra == 12) &&
         s2a_coop_net_pending_event_count() == 0;
    if (is_sender) ok = ok && sent && sent_fx && !self_back && !self_fx && got_enemy && enemy_miss == 0;
    else ok = ok && got_relay && got_fx && peer_seen;
    if (!ok) {
        fprintf(stderr,
                "multi guest %d: connected=%d players=%d matched=%d arrivals=%d sent=%d relay=%d self=%d enemy=%d "
                "fx_sent=%d fx=%d fx_self=%d peer=%d extra=%d/%d posted=%d ordered=%d pending=%d\n",
                local_port, st.connected, st.players, matched, arrivals, sent, got_relay, self_back, got_enemy,
                sent_fx, got_fx, self_fx, peer_seen, received_extra, is_sender ? 0 : 12, posted_extra,
                extra_ordered, s2a_coop_net_pending_event_count());
        return 1;
    }
    return 0;
}

int main(void) {
    int hp = 45000 + (int)(getpid() % 8000) * 2;
    int g1 = hp + 1, g2 = hp + 2;
    const float host_pos[3] = {1, 2, 3}, p1[3] = {-4, 5, 6}, p2[3] = {7, 8, 9};
    // 名册、位置和中继来源都按 First 为 1 号验收。分进程延时不能保证确认顺序，
    // 等 First 读到房主位置后再让 Second 入房。两个访客仍各自跑完整的收发循环。
    int ready[2];
    if (pipe(ready) != 0) return 2;
    pid_t c1 = fork();
    if (c1 == 0) {
        close(ready[0]);
        sleep_ms(150);
        _exit(run_guest(g1, hp, p1, host_pos, ready[1]));
    }
    pid_t c2 = fork();
    if (c2 == 0) {
        close(ready[1]);
        char signal;
        if (read(ready[0], &signal, 1) != 1) _exit(2);
        close(ready[0]);
        _exit(run_guest(g2, hp, p2, host_pos, -1));
    }
    close(ready[0]);
    close(ready[1]);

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
    int down = 0, host_seen = 0, host_bad = 0, host_fx = 0, host_peers = 0;
    int host_extra = 0, host_extra_ordered = 1;
    while (now_ms() < deadline) {
        s2a_coop_net_frame(host_pos, 0, 0, 0, 0, 0, 0);
        float rem[3];
        if (s2a_coop_net_remote(rem, NULL)) {
            host_seen = 1;
            if (rem[0] != p1[0] || rem[1] != p1[1] || rem[2] != p1[2]) host_bad++;
        }
        down += got_downed_from_one();
        s2a_coop_sharedinv host_item;
        while (s2a_coop_net_take_sharedinv(&host_item)) {
            if (host_item.delta > 10) {
                host_extra++;
                if (host_item.delta != 10 + host_extra) host_extra_ordered = 0;
            }
        }
        s2a_coop_area_fx hfx;
        while (s2a_coop_net_take_areafx(&hfx))
            if (hfx.pos[0] == 20.0f && hfx.pos[1] == 21.0f && hfx.pos[2] == 22.0f) host_fx = 1;
        // A4：房主自己的远端表里应有两位访客（id 1 / id 2），各自位置分开存。
        {
            float a[3], b[3];
            if (s2a_coop_net_remote_count() >= 2 && s2a_coop_net_remote_of(1, a, NULL, NULL) &&
                s2a_coop_net_remote_of(2, b, NULL, NULL) && a[0] == p1[0] && a[1] == p1[1] && a[2] == p1[2] &&
                b[0] == p2[0] && b[1] == p2[1] && b[2] == p2[2])
                host_peers = 1;
        }
        sleep_ms(20);
    }
    if (!host_fx) fprintf(stderr, "multi host: 未收到访客直发的 AREAFX（来源高位 0 的通路）\n");
    if (!host_seen || host_bad) fprintf(stderr, "multi host: seen=%d bad=%d（主访客单人替身只跟主访客）\n", host_seen, host_bad);
    if (host_extra != 12 || !host_extra_ordered)
        fprintf(stderr, "multi host: extra=%d/12 ordered=%d pending=%d\n", host_extra, host_extra_ordered,
                s2a_coop_net_pending_event_count());
    s2a_coop_status st;
    memset(&st, 0, sizeof st);
    int ok = s2a_coop_net_status(&st) && st.connected && st.peer_count == 2 && st.players == 3 && host_seen &&
             host_bad == 0 && host_fx && host_peers && names_match() && down == 1 && host_extra == 12 &&
             host_extra_ordered && s2a_coop_net_pending_event_count() == 0;
    if (!ok) fprintf(stderr, "multi host: connected=%d peers=%d players=%d host_peers=%d\n", st.connected, st.peer_count,
                     st.players, host_peers);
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
