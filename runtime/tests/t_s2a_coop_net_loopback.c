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
#include "../src/s2a_coop_status.h"
#include <unistd.h>

void s2a_coop_net_prepare(void);
void s2a_coop_net_frame(const float pos[3], float yaw, float speed, int anim, int anim_seq, int anim_upper,
                        int anim_upper_seq);
int s2a_coop_net_remote(float out[3], float *yaw);
int s2a_coop_net_remote_age_ms(void);
int s2a_coop_net_my_id(void);
int s2a_coop_net_status(s2a_coop_status *out);
void s2a_mod_set_remote(const float pos[3]);
void s2a_mod_set_remote(const float pos[3]) { (void)pos; }

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static int run_peer(int is_host, int local_port, int peer_port, const float mypos[3], const float want[3]) {
    char path[128];
    snprintf(path, sizeof path, "/tmp/s2a-loop-%d-%d.ini", (int)getpid(), is_host);
    FILE *f = fopen(path, "w");
    if (!f) return 2;
    if (is_host) fprintf(f, "enabled=1\ncode=abc123\nname=Host\n");
    else fprintf(f, "enabled=1\npeer=127.0.0.1:%d\ncode=abc123\nname=Guest\n", peer_port);
    fclose(f);
    char ps[32];
    snprintf(ps, sizeof ps, "%d", local_port);
    unsetenv("S2A_COOP_PEER"); unsetenv("S2A_COOP_CODE"); unsetenv("S2A_COOP_NAME");
    setenv("S2A_COOP_CONFIG", path, 1);
    setenv("S2A_COOP_PORT", ps, 1);
    double t0 = now_ms();
    s2a_coop_net_prepare();
    int got = 0, frames = 0;
    double deadline = t0 + 2500.0;
    while (now_ms() < deadline) {
        s2a_coop_net_frame(mypos, 0.0f, 0.0f, 0, 0, 0, 0);
        frames++;
        float rem[3], yaw = 0;
        if (s2a_coop_net_remote(rem, &yaw) && s2a_coop_net_remote_age_ms() >= 0 &&
            s2a_coop_net_remote_age_ms() < 500) {
            float dx = rem[0] - want[0], dy = rem[1] - want[1], dz = rem[2] - want[2];
            if (dx * dx + dy * dy + dz * dz < 0.01f) { got = 1; break; }
        }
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
    if (!got) fprintf(stderr, "loopback %s: no remote state (frames=%d)\n", is_host ? "host" : "guest", frames);
    return got ? 0 : 1;
}

int main(void) {
    int hp = 30000 + (int)(getpid() % 15000) * 2;
    int gp = hp + 1;
    const float host_pos[3] = {1.0f, 2.0f, 3.0f}, guest_pos[3] = {-4.0f, 5.0f, 6.0f};
    pid_t pid = fork();
    if (pid < 0) { perror("fork"); return 2; }
    if (pid == 0) {
        struct timespec ts = {0, 150000000};
        nanosleep(&ts, NULL);
        _exit(run_peer(0, gp, hp, guest_pos, host_pos));
    }
    int hr = run_peer(1, hp, gp, host_pos, guest_pos);
    int st = 0;
    for (int i = 0; i < 200; i++) {
        if (waitpid(pid, &st, WNOHANG) == pid) break;
        struct timespec ts = {0, 20000000};
        nanosleep(&ts, NULL);
    }
    int gr = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    if (hr || gr) { printf("✗ t_s2a_coop_net_loopback：host rc=%d（0 成功 1 未收到 2 配置） guest rc=%d\n", hr, gr); return 1; }
    printf("✓ t_s2a_coop_net_loopback（房主开房 + 访客 challenge/确认 id=1 + 双向 state）\n");
    return 0;
}
