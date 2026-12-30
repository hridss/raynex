// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// N4 Raynex 开房纯会话状态机单测：挑战→确认、id 分配、错误 cookie/echo/session、超时回收、重连保 id、多人。
#include "../src/s2a_coop_host.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s:%d %s\n", __FILE__, __LINE__, what); fails++; } } while (0)

static void check_pending(void) {
    s2a_coop_host h;
    s2a_coop_host_init(&h, 100);
    s2a_coop_host_reply r = s2a_coop_host_rx_state(&h, 1, 11000, 201, 0, 0, 0, 1);
    CHECK(r.status == 1 && r.cookie, "未编号访客先取得挑战");
    uint64_t proof = r.cookie;
    r = s2a_coop_host_rx_state(&h, 1, 11000, 201, 0, proof, 0, 2);
    CHECK(r.status == 3 && !r.id && !s2a_coop_host_count(&h), "只预留、不上线");
    s2a_coop_host reserved = h;
    r = s2a_coop_host_rx_state(&h, 1, 11001, 201, 0, 0, 0, 3);
    CHECK(!r.status, "预留中的同一会话换端口不能再领挑战");
    CHECK(!s2a_coop_host_rx_state(&h, 2, 11000, 201, 0, 0, 0, 3).status, "预留期间换 IP 拒绝");
    CHECK(!s2a_coop_host_rx_state(&h, 1, 11000, 202, 0, proof, 0, 3).status, "同端点新会话不能用旧挑战");
    CHECK(!s2a_coop_host_rx_state(&h, 1, 11000, 202, 0, 0, 0, 3).status, "同端点新会话不能挤掉预留");
    h = reserved;
    CHECK(!s2a_coop_host_check_peer(&h, 1, 11000, 201, 100, 3, NULL), "预留期间其他包不能通过校验");
    CHECK(!s2a_coop_host_rx_state(&h, 1, 11000, 201, 100, 0, 1, 3).status, "分配发出前不能确认");
    h = reserved;
    CHECK(s2a_coop_host_rx_state(&h, 1, 11000, 201, 0, proof, 0, 4).status != 2, "重发挑战不能确认");
    CHECK(!s2a_coop_host_expire(&h, 2 + S2A_COOP_HOST_TIMEOUT_NS, 0), "预留恰满 5 秒仍有效");
    h.peers[0].echo = h.host_session;   // 模拟已发出分配包，确认包在本帧清理前迟到。
    CHECK(!s2a_coop_host_rx_state(&h, 1, 11000, 201, 100, 0, 1, 3 + S2A_COOP_HOST_TIMEOUT_NS).status,
          "迟到的确认不能激活过期预留");
    CHECK(s2a_coop_host_expire(&h, 3 + S2A_COOP_HOST_TIMEOUT_NS, 0) == 1, "重复包不续期，超时只收回一席");
}

static void check_challenge(void) {
    s2a_coop_host h;
    s2a_coop_host_init(&h, 100);
    s2a_coop_host_reply r = s2a_coop_host_rx_state(&h, 1, 11000, 201, 0, 0, 0, 1);
    CHECK(!s2a_coop_host_rx_state(&h, 1, 11001, 100, 0, 0, 0, 1).status, "拒绝房主自身的会话");
    CHECK(!s2a_coop_host_rx_state(&h, 1, 11001, 202, 0, 0, 8, 1).status, "拒绝越界编号");
    s2a_coop_host before = h;
    CHECK(!s2a_coop_host_rx_state(&h, 1, 11000, 201, 201, r.cookie, 1, 2).status,
          "未编号访客不能换用 Raynex 回显直接上线");
    CHECK(!s2a_coop_host_rx_state(&before, 1, 11000, 201, 0, r.cookie, 0, 2 + S2A_COOP_HOST_TIMEOUT_NS).status,
          "过期挑战不能预留");
    s2a_coop_host_init(&h, 100);
    r = s2a_coop_host_rx_state(&h, 1, 11000, 201, 201, 0, 1, 1);
    before = h;
    CHECK(!s2a_coop_host_rx_state(&h, 1, 11000, 201, 0, r.cookie, 0, 2).status, "Raynex 挑战不能转成预留");
    CHECK(!s2a_coop_host_rx_state(&before, 1, 11000, 201, 201, r.cookie, 1, 2 + S2A_COOP_HOST_TIMEOUT_NS).status,
          "过期挑战不能直接上线");
}

static void check_mixed_room(void) {
    s2a_coop_host h;
    s2a_coop_host_init(&h, 100);
    // 先预留两个编号，Raynex 仍用初始 origin=1 入房，实际分配 3..7。
    for (int i = 1; i <= 8; i++) {
        uint32_t origin = i <= 2 || i == 8 ? 0 : 1;
        uint64_t session = 200 + i, echo = origin ? session : 0;
        s2a_coop_host_reply r = s2a_coop_host_rx_state(&h, 1, 11000 + i, session, echo, 0, origin, i);
        if (i == 8 && !r.status) break;
        CHECK(r.status == 1 && r.cookie, "独立挑战");
        r = s2a_coop_host_rx_state(&h, 1, 11000 + i, session, echo, r.cookie, origin, i);
        if (i <= 2) CHECK(r.status == 3 && !r.id, "并发预留");
        else if (i <= 7) CHECK(r.status == 2 && r.id == i, "跳过已预留和已确认的编号");
        else CHECK(!r.status && !r.id, "房主加七席已满");
    }
    CHECK(s2a_coop_host_count(&h) == 5, "预留不计入在线人数");
    uint64_t now = S2A_COOP_HOST_TIMEOUT_NS + 2;
    CHECK(s2a_coop_host_expire(&h, now, 0) == 1, "只释放第一个预留");
    s2a_coop_host_reply r = s2a_coop_host_rx_state(&h, 1, 11009, 209, 0, 0, 0, now);
    CHECK(r.status == 1 && r.cookie, "回收后新访客取得挑战");
    r = s2a_coop_host_rx_state(&h, 1, 11009, 209, 0, r.cookie, 0, now);
    CHECK(r.status == 3 && h.peers[0].pending_id == 1 && h.peers[1].pending_id == 2, "只复用空出的编号");
}

// 预留包全丢后，SW129 仍可能每帧带上一次的挑战。新挑战也可能丢，重复请求不能续期。
static void check_expired_retry(int reserved, int keep_cookie) {
    s2a_coop_host h;
    s2a_coop_host_init(&h, 100);
    uint64_t now = 1;
    uint64_t old = s2a_coop_host_rx_state(&h, 1, 11000, 201, 0, 0, 0, now).cookie;
    CHECK(old, "首次挑战");
    if (reserved) {
        s2a_coop_host_reply r = s2a_coop_host_rx_state(&h, 1, 11000, 201, 0, old, 0, ++now);
        CHECK(r.status == 3 && h.peers[0].pending_id == 1 && !h.peers[0].cookie, "预留即消耗挑战，分配包全丢");
        h.peers[0].echo = h.host_session;
    }
    now += S2A_COOP_HOST_TIMEOUT_NS;
    CHECK(!s2a_coop_host_expire(&h, now, 0), "恰满五秒不回收");
    now++;
    CHECK(!s2a_coop_host_rx_state(&h, 1, 11000, 201, 0, old, 0, now).status, "回收前旧挑战不能续期");
    CHECK(s2a_coop_host_expire(&h, now, 0) == 1, "过期握手只回收一次");
    CHECK(!s2a_coop_host_rx_state(&h, 1, 11001, 201, 0, old, 0, now).status, "旧挑战换端口无效");
    CHECK(!s2a_coop_host_rx_state(&h, 2, 11000, 201, 0, old, 0, now).status, "旧挑战换地址无效");
    CHECK(!s2a_coop_host_rx_state(&h, 1, 11000, 202, 0, old, 0, now).status, "旧挑战换会话无效");
    CHECK(!s2a_coop_host_rx_state(&h, 1, 11000, 201, 201, old, 1, now).status, "旧挑战换类型无效");
    CHECK(!s2a_coop_host_rx_state(&h, 1, 11000, 201, 0, old ^ 1, 0, now).status, "未知挑战不触发重握手");
    uint64_t fresh = 0;
    int issued = 0;
    for (int i = 0; i < 19; i++) {
        s2a_coop_host_reply r = s2a_coop_host_rx_state(&h, 1, 11000, 201, 0, keep_cookie ? old : 0, 0,
                                                       now + i * 50000000ull);
        if (!i) fresh = r.cookie;
        if (r.status == 1 && !r.id && fresh && fresh != old && r.cookie == fresh) issued++;
    }
    printf("SW129 expired reserved=%d keep_cookie=%d challenge=%d/19\n", reserved, keep_cookie, issued);
    CHECK(issued == 19, "回收后只重发同一份新挑战");
    if (issued != 19) return;
    CHECK(!h.peers[0].pending_id && !h.peers[0].id && h.peers[0].last_ns == now, "旧挑战不能预留、确认或续期");
    // 新下发的挑战也可能连续丢失。不能让这些未送达的值挤掉访客仍在回传的旧值。
    if (reserved && keep_cookie) {
        for (int i = 0; i <= S2A_COOP_HOST_MAX_PLAYERS; i++) {
            now += S2A_COOP_HOST_TIMEOUT_NS + 1;
            CHECK(s2a_coop_host_expire(&h, now, 0) == 1, "每轮挑战独立超时");
            s2a_coop_host_reply next = s2a_coop_host_rx_state(&h, 1, 11000, 201, 0, old, 0, now);
            CHECK(next.status == 1 && next.cookie && next.cookie != fresh && next.cookie != old, "多轮超时后仍可重领");
            if (next.status != 1) return;
            fresh = next.cookie;
        }
    }
    now += 1000000000ull;
    s2a_coop_host_reply r = s2a_coop_host_rx_state(&h, 1, 11000, 201, 0, fresh, 0, now);
    CHECK(r.status == 3 && h.peers[0].pending_id == 1 && !h.peers[0].echo, "新挑战只换新预留");
    CHECK(!s2a_coop_host_rx_state(&h, 1, 11000, 201, 100, 0, 1, now).status, "旧分配的回显不能确认新预留");
    h.peers[0].echo = h.host_session;
    CHECK(!s2a_coop_host_rx_state(&h, 1, 11000, 201, 100, old, 1, now).status, "带旧挑战的回显拒绝");
    CHECK(!s2a_coop_host_rx_state(&h, 1, 11000, 201, 201, 0, 1, now).status, "清掉挑战但仍回显访客会话不能确认");
    r = s2a_coop_host_rx_state(&h, 1, 11000, 201, 100, 0, 1, now);
    CHECK(r.status == 2 && r.id == 1 && s2a_coop_host_count(&h) == 1, "新分配回显后上线");
    CHECK(!s2a_coop_host_rx_state(&h, 1, 11000, 201, 0, old, 0, now + 1).status, "旧挑战不重开已确认会话");
    CHECK(s2a_coop_host_check_peer(&h, 1, 11000, 201, 100, now + 1, NULL), "确认后仍在线");
}

int main(void) {
    check_pending();
    check_challenge();
    check_mixed_room();
    check_expired_retry(1, 0);
    check_expired_retry(1, 1);
    check_expired_retry(0, 1);
    s2a_coop_host h;
    s2a_coop_host_init(&h, 0xABC0000011112222ull);
    CHECK(h.host_session == 0xABC0000011112222ull && s2a_coop_host_count(&h) == 0, "初始化房主会话");
    uint64_t t = 1000000000ull;
    // 新访客：先发 cookie=0 状态 → 挑战
    s2a_coop_host_reply r = s2a_coop_host_rx_state(&h, 0x0a000001, 47000, 0x1234, 0, 0, 1, t);
    CHECK(r.status == 1 && r.cookie != 0 && r.id == 0, "新访客收到 cookie 挑战");
    uint64_t cookie = r.cookie;
    // 带错误 cookie 拒绝
    CHECK(s2a_coop_host_rx_state(&h, 0x0a000001, 47000, 0x1234, 0xABC0000011112222ull, cookie ^ 1, 1, t).status == 0,
          "错误 cookie 拒绝");
    // cookie 对但 echo 既非自己的 session 也非 host session → 拒绝
    CHECK(s2a_coop_host_rx_state(&h, 0x0a000001, 47000, 0x1234, 0x9999, cookie, 1, t).status == 0, "echo 错拒绝");
    // 正确确认（访客尚未知 host session，echo=自己的 session）→ id 1
    r = s2a_coop_host_rx_state(&h, 0x0a000001, 47000, 0x1234, 0x1234, cookie, 1, t + 1000);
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
    r = s2a_coop_host_rx_state(&h, 0x0a000001, 47000, 0x1234, 0xABC0000011112222ull, cookie, 1, t + 3000);
    CHECK(r.status == 2 && r.id == 1 && s2a_coop_host_count(&h) == 1, "重复 state 幂等");
    // 第二个访客 → id 2
    r = s2a_coop_host_rx_state(&h, 0x0a000002, 47001, 0x5678, 0, 0, 1, t);
    uint64_t c2 = r.cookie;
    CHECK(r.status == 1 && c2 != cookie, "第二访客独立 cookie");
    r = s2a_coop_host_rx_state(&h, 0x0a000002, 47001, 0x5678, 0xABC0000011112222ull, c2, 1, t + 10);
    CHECK(r.status == 2 && r.id == 2 && s2a_coop_host_count(&h) == 2, "第二访客 id=2");
    CHECK(!s2a_coop_host_rx_state(&h, 0x0a000002, 47001, 0x5678, h.host_session, c2, 1, t + 11).status,
          "已确认的 Raynex 访客不得再声明其他编号");
    CHECK(!s2a_coop_host_rx_state(&h, 0x0a000002, 47001, 0x5679, 0, 0, 0, t + 11).status,
          "同端点新会话不顶掉已确认席位");
    CHECK(!s2a_coop_host_rx_state(&h, 0x0a000002, 47001, 0x5678, h.host_session, c2 ^ 1, 2, t + 11).status,
          "已确认的 Raynex 访客仍须带正确挑战");
    r = s2a_coop_host_rx_state(&h, 0x0a000002, 47001, 0x5678, h.host_session, c2, 2, t + 12);
    CHECK(r.status == 2 && r.id == 2, "原会话仍然在线");
    // 超时回收
    CHECK(s2a_coop_host_expire(&h, t + 4000, 5000000000ull) == 0, "未超时不回收");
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
        s2a_coop_host_reply q = s2a_coop_host_rx_state(&h, ip, port, sess, 0, 0, 1, t);
        if (q.status != 1) continue;
        q = s2a_coop_host_rx_state(&h, ip, port, sess, 0x5555ull, q.cookie, 1, t + 1);
        if (q.status == 2) accepted++;
    }
    CHECK(accepted == 7 && s2a_coop_host_count(&h) == 7, "访客上限 7 人（总 8 人）");
    if (fails) { printf("✗ t_s2a_coop_host：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_host\n");
    return 0;
}
