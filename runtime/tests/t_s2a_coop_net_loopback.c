// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// N4 开房 + 访客本机回环测试：fork 出房主（enabled=1 无 peer）与访客两个进程，经 127.0.0.1 UDP 完成
// challenge → 确认 id → 双向 state 交换，验证不依赖游戏也能入房与互收位置。
#include <arpa/inet.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include "../src/s2a_coop_astree.h"
#include "../src/s2a_coop_pvp.h"
#include "../src/s2a_coop_status.h"
#include "../src/s2a_coop_inv.h"
#include <unistd.h>

void s2a_coop_net_set_aim(int pitch, int yaw, int flags);
int s2a_coop_net_remote_aim(int *pitch, int *yaw, int *flags);
void s2a_coop_net_set_astree(const s2a_coop_as_tree *t);
void s2a_coop_net_prepare(void);
void s2a_coop_net_frame(const float pos[3], float yaw, float speed, int anim, int anim_seq, int anim_upper,
                        int anim_upper_seq);
int s2a_coop_net_remote(float out[3], float *yaw);
int s2a_coop_net_remote_age_ms(void);
int s2a_coop_net_my_id(void);
void s2a_coop_net_stop(void);
int s2a_coop_net_remote_count(void);
int s2a_coop_net_status(s2a_coop_status *out);
uint8_t s2a_coop_net_host_revive_hi(void);
int s2a_coop_net_share_inv(void);
int s2a_coop_net_share_prog(void);
int s2a_coop_net_enemy_hp(void);
int s2a_coop_net_revive_mode(void);
int s2a_coop_net_send_event(uint16_t type, const void *data, int len);
int s2a_coop_net_take_sharedinv(s2a_coop_sharedinv *out);
int s2a_coop_net_pending_event_count(void);
void s2a_mod_set_remote(const float pos[3]);
void s2a_mod_set_remote(const float pos[3]) { (void)pos; }

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static int queue_sharedinv_batch(int count) {
    int queued = 0;
    for (int i = 1; i <= count; i++) {
        s2a_coop_sharedinv item;
        memset(&item, 0, sizeof item);
        item.kind = S2A_COOP_SINV_ITEM;
        item.delta = i;
        snprintf(item.name, sizeof item.name, "Item_Fruit_A");
        uint8_t wire[S2A_COOP_SHAREDINV_SIZE];
        s2a_coop_sharedinv_encode(&item, wire);
        queued += s2a_coop_net_send_event(S2A_COOP_EV_SHAREDINV, wire, (int)sizeof wire);
    }
    return queued;
}

static int run_peer(int is_host, int local_port, int peer_port, const float mypos[3], const float want[3], int event_count) {
    char path[128];
    snprintf(path, sizeof path, "/tmp/s2a-loop-%d-%d.ini", (int)getpid(), is_host);
    FILE *f = fopen(path, "w");
    if (!f) return 2;
    if (is_host) fprintf(f, "enabled=1\ncode=abc123\nname=Host\npvp=0\nstory=0\nliveworld=1\nrevive=2\nrespawn=1\nenemy_hp=2\ninv=1\nprog=0\n");
    else fprintf(f, "enabled=1\npeer=127.0.0.1:%d\ncode=abc123\nname=Guest\n", peer_port);
    fclose(f);
    char ps[32];
    snprintf(ps, sizeof ps, "%d", local_port);
    unsetenv("S2A_COOP_PEER"); unsetenv("S2A_COOP_CODE"); unsetenv("S2A_COOP_NAME");
    setenv("S2A_COOP_CONFIG", path, 1);
    setenv("S2A_COOP_PORT", ps, 1);
    double t0 = now_ms();
    s2a_coop_net_prepare();
    s2a_coop_net_set_aim(is_host ? 12 : -27, is_host ? -4 : 8, is_host ? 7 : 3);
    s2a_coop_net_set_astree(&(s2a_coop_as_tree){.flags=S2A_COOP_ASTREE_VALID, .as={1}});
    int got_aim = 0, pitch, aim_yaw, flags;
    int got = 0, frames = 0, sent_events = 0, received_events = 0, ordered = 1;
    double deadline = t0 + 3500.0;
    while (now_ms() < deadline) {
        s2a_coop_net_frame(mypos, 0.0f, 0.0f, 0, 0, 0, 0);
        frames++;
        if (s2a_coop_net_remote_aim(&pitch, &aim_yaw, &flags) &&
            pitch == (is_host ? -27 : 12) && aim_yaw == (is_host ? 8 : -4) && flags == (is_host ? 3 : 7))
            got_aim = 1;
        float rem[3], yaw = 0;
        if (s2a_coop_net_remote(rem, &yaw) && s2a_coop_net_remote_age_ms() >= 0 &&
            s2a_coop_net_remote_age_ms() < 500) {
            float dx = rem[0] - want[0], dy = rem[1] - want[1], dz = rem[2] - want[2];
            if (dx * dx + dy * dy + dz * dz < 0.01f) {
                got = 1;
            }
        }
        if (got && !sent_events) sent_events = queue_sharedinv_batch(event_count);
        s2a_coop_sharedinv event;
        while (s2a_coop_net_take_sharedinv(&event)) {
            received_events++;
            if (event.delta != received_events) ordered = 0;
        }
        int events_done = sent_events == event_count && received_events == event_count &&
                          s2a_coop_net_pending_event_count() == 0;
        // 访客还要等房主的 name 包（2 Hz）把房规带过来，再退出环路；否则会读到未声明的 0。
        if (got && got_aim && (is_host || s2a_coop_net_host_revive_hi()) && events_done) break;
        struct timespec ts = {0, 20000000};
        nanosleep(&ts, NULL);
    }
    // 房主先收到访客状态就退出时，访客可能还没收到房主的 state（20 Hz 发包 + challenge 往返）：留一点收尾时间继续发。
    if (is_host && got) {
        double until = now_ms() + 400.0;
        while (now_ms() < until) {
            s2a_coop_net_frame(mypos, 0.0f, 0.0f, 0, 0, 0, 0);
            struct timespec ts = {0, 20000000};
            nanosleep(&ts, NULL);
        }
    }
    unlink(path);
    s2a_coop_status status;
    if (s2a_coop_net_status(&status) != 1 || !status.enabled) {
        fprintf(stderr, "loopback %s: no status\n", is_host ? "host" : "guest");
        return 4;
    }
    if (is_host ? (!status.connected || status.players < 2) : (!status.connected || status.players != 2)) {
        fprintf(stderr, "loopback %s: status connected=%d players=%d\n", is_host ? "host" : "guest",
                status.connected, status.players);
        return 4;
    }
    if (!is_host && s2a_coop_net_my_id() != 1) {
        fprintf(stderr, "loopback guest: my_id=%d\n", s2a_coop_net_my_id());
        return 3;
    }
    // F1 房规：房主配置里 pvp=0 / story=0 / liveworld=1，访客必须从 name 包读到同一组位。
    if (!is_host) {
        uint8_t want = S2A_COOP_HOST_OPT2_KNOWN | S2A_COOP_HOST_OPT2_STORY_OFF | S2A_COOP_HOST_OPT2_PVP_OFF |
                       S2A_COOP_HOST_OPT2_LIVEWORLD;
        uint8_t got_hi = s2a_coop_net_host_revive_hi();
        if (got_hi != want) {
            fprintf(stderr, "loopback guest: 房规高字节 %#x != 期望 %#x\n", got_hi, want);
            return 5;
        }
        s2a_coop_host_rules rules = s2a_coop_pvp_host_rules(got_hi);
        if (!rules.known || rules.damage_on || !rules.story_off || !rules.liveworld) {
            fprintf(stderr, "loopback guest: 房规解析 known=%d damage=%d story_off=%d liveworld=%d\n", rules.known,
                    rules.damage_on, rules.story_off, rules.liveworld);
            return 5;
        }
        // A2/B7 复活模式：房主 revive=2（共享死亡），访客必须读到同一模式。
        if (s2a_coop_net_revive_mode() != 2) {
            fprintf(stderr, "loopback guest: revive_mode=%d\n", s2a_coop_net_revive_mode());
            return 5;
        }
        // B6 敌人生命加成：房主 enemy_hp=2，访客必须读到 2（房主决定）。
        if (s2a_coop_net_enemy_hp() != 2) {
            fprintf(stderr, "loopback guest: enemy_hp=%d\n", s2a_coop_net_enemy_hp());
            return 5;
        }
        // 共享选项：房主 inv=1 / prog=0，访客按声明办事。
        if (s2a_coop_net_share_inv() != 1 || s2a_coop_net_share_prog() != 0) {
            fprintf(stderr, "loopback guest: share_inv=%d share_prog=%d\n", s2a_coop_net_share_inv(),
                    s2a_coop_net_share_prog());
            return 5;
        }
    }
    if (is_host && s2a_coop_net_my_id() != 0) {
        fprintf(stderr, "房主编号应为 0，实际 %d\n", s2a_coop_net_my_id());
        return 6;
    }
    if (sent_events != event_count || received_events != event_count || !ordered ||
        s2a_coop_net_pending_event_count() != 0) {
        fprintf(stderr, "loopback %s: events queued=%d/%d received=%d/%d ordered=%d pending=%d\n",
                is_host ? "host" : "guest", sent_events, event_count, received_events, event_count, ordered,
                s2a_coop_net_pending_event_count());
        s2a_coop_net_stop();
        return 8;
    }
    s2a_coop_net_stop();
    if (!got_aim || s2a_coop_net_remote_aim(&pitch, &aim_yaw, &flags)) {
        fprintf(stderr, "loopback %s: missing peer aim or aim retained after stop\n", is_host ? "host" : "guest");
        return 9;
    }
    if (s2a_coop_net_remote_count() || s2a_coop_net_host_revive_hi() || s2a_coop_net_share_inv() != -1 ||
        s2a_coop_net_revive_mode() != -1 || s2a_coop_net_enemy_hp() != -1) {
        fprintf(stderr, "退出房间后仍有远端或旧房规\n");
        return 7;
    }
    if (!got) fprintf(stderr, "loopback %s: no remote state (frames=%d)\n", is_host ? "host" : "guest", frames);
    return got ? 0 : 1;
}

static int run_case(int event_count, int hp) {
    int gp = hp + 1;
    const float host_pos[3] = {1.0f, 2.0f, 3.0f}, guest_pos[3] = {-4.0f, 5.0f, 6.0f};
    pid_t pid = fork();
    if (pid < 0) { perror("fork"); return 2; }
    if (pid == 0) {
        struct timespec ts = {0, 150000000};
        nanosleep(&ts, NULL);
        _exit(run_peer(0, gp, hp, guest_pos, host_pos, event_count));
    }
    int hr = run_peer(1, hp, gp, host_pos, guest_pos, event_count);
    int st = 0;
    for (int i = 0; i < 200; i++) {
        if (waitpid(pid, &st, WNOHANG) == pid) break;
        struct timespec ts = {0, 20000000};
        nanosleep(&ts, NULL);
    }
    int gr = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    if (hr || gr) {
        printf("✗ t_s2a_coop_net_loopback count=%d：host rc=%d guest rc=%d\n", event_count, hr, gr);
        return 1;
    }
    return 0;
}

int main(void) {
    int base = 30000 + (int)(getpid() % 10000) * 2;
    const int counts[] = {8, 9, 24};
    for (int i = 0; i < (int)(sizeof counts / sizeof counts[0]); i++) {
        pid_t p = fork();
        if (p < 0) { perror("fork"); return 2; }
        if (p == 0) _exit(run_case(counts[i], base + i * 4));
        int st = 0;
        if (waitpid(p, &st, 0) != p || !WIFEXITED(st) || WEXITSTATUS(st)) return 1;
        printf("✓ t_s2a_coop_net_loopback count=%d（8 条一包边界、重发 ACK、双向序号与队列清空）\n", counts[i]);
    }
    return 0;
}
