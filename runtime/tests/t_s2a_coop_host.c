// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// N4 Raynex 开房纯会话状态机单测：挑战→确认、id 分配、错误 cookie/echo/session、超时回收、重连保 id、多人。
#include "../src/s2a_coop_host.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    s2a_coop_host h;
    s2a_coop_host_init(&h, 0xABC0000011112222ull);
    CHECK(h.host_session == 0xABC0000011112222ull && s2a_coop_host_count(&h) == 0, "初始化房主会话");
    uint64_t t = 1000000000ull;
    // 新访客：先发 cookie=0 状态 → 挑战
    s2a_coop_host_reply r = s2a_coop_host_rx_state(&h, 0x0a000001, 47000, 0x1234, 0, 0, t);
    CHECK(r.status == 1 && r.cookie != 0 && r.id == 0, "新访客收到 cookie 挑战");
    uint64_t cookie = r.cookie;
    // 带错误 cookie 拒绝
    CHECK(s2a_coop_host_rx_state(&h, 0x0a000001, 47000, 0x1234, 0xABC0000011112222ull, cookie ^ 1, t).status == 0,
          "错误 cookie 拒绝");
    // cookie 对但 echo 既非自己的 session 也非 host session → 拒绝
    CHECK(s2a_coop_host_rx_state(&h, 0x0a000001, 47000, 0x1234, 0x9999, cookie, t).status == 0, "echo 错拒绝");
    // 正确确认（访客尚未知 host session，echo=自己的 session）→ id 1
    r = s2a_coop_host_rx_state(&h, 0x0a000001, 47000, 0x1234, 0x1234, cookie, t + 1000);
    CHECK(r.status == 2 && r.id == 1 && s2a_coop_host_count(&h) == 1, "确认并分配 id=1");
    // 后续包校验：session/echo/地址必须匹配
    uint8_t id = 0;
    CHECK(s2a_coop_host_check_peer(&h, 0x0a000001, 47000, 0x1234, 0xABC0000011112222ull, t + 2000, &id) == 1 && id == 1,
          "已确认访客包校验通过");
    CHECK(s2a_coop_host_check_peer(&h, 0x0a000001, 47000, 0x9999, 0xABC0000011112222ull, t + 2000, &id) == 0,
          "错误 session 拒绝");
    CHECK(s2a_coop_host_check_peer(&h, 0x0a000001, 47000, 0x1234, 0x1234, t + 2000, &id) == 0, "错误 echo 拒绝");
    CHECK(s2a_coop_host_check_peer(&h, 0x0a000002, 47000, 0x1234, 0xABC0000011112222ull, t + 2000, &id) == 0,
          "错误来源地址拒绝");
    // 重发相同状态幂等，还是 id 1
    r = s2a_coop_host_rx_state(&h, 0x0a000001, 47000, 0x1234, 0xABC0000011112222ull, cookie, t + 3000);
    CHECK(r.status == 2 && r.id == 1 && s2a_coop_host_count(&h) == 1, "重复 state 幂等");
    // 第二个访客 → id 2
    r = s2a_coop_host_rx_state(&h, 0x0a000002, 47001, 0x5678, 0, 0, t);
    uint64_t c2 = r.cookie;
    CHECK(r.status == 1 && c2 != cookie, "第二访客独立 cookie");
    r = s2a_coop_host_rx_state(&h, 0x0a000002, 47001, 0x5678, 0xABC0000011112222ull, c2, t + 10);
    CHECK(r.status == 2 && r.id == 2 && s2a_coop_host_count(&h) == 2, "第二访客 id=2");
    // 超时回收
    CHECK(s2a_coop_host_expire(&h, t + 4000, 5000000000ull) == 0, "4 s 未超时不回收");
    CHECK(s2a_coop_host_expire(&h, t + 10000000000ull, 5000000000ull) == 2 && s2a_coop_host_count(&h) == 0,
          "超时回收访客");
    CHECK(s2a_coop_host_check_peer(&h, 0x0a000001, 47000, 0x1234, 0xABC0000011112222ull, t + 11000000000ull, &id) == 0,
          "回收后旧会话拒绝");
    // 8 人上限：最多 7 个访客
    s2a_coop_host_init(&h, 0x5555ull);
    int accepted = 0;
    for (int i = 0; i < 9; i++) {
        uint32_t ip = 0x0a000100 + (uint32_t)i;
        uint16_t port = (uint16_t)(48000 + i);
        uint64_t sess = 0x100 + (uint64_t)i;
        s2a_coop_host_reply q = s2a_coop_host_rx_state(&h, ip, port, sess, 0, 0, t);
        if (q.status != 1) continue;
        q = s2a_coop_host_rx_state(&h, ip, port, sess, 0x5555ull, q.cookie, t + 1);
        if (q.status == 2) accepted++;
    }
    CHECK(accepted == 7 && s2a_coop_host_count(&h) == 7, "访客上限 7 人（总 8 人）");
    if (fails) { printf("✗ t_s2a_coop_host：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_host\n");
    return 0;
}
