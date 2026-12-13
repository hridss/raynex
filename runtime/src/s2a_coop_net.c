// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// P1 spike（旷野之息 co-op）：S2Arm 内的最小 state 包收发（协议 105，plain 形式，1464 字节）。
// 包布局与 SavageWind-Coop / BOTWRecompAndroid 的 CoopPacket 一致（MIT，见方案文档参考实现）：
//   magic "SWCO" @0、version=105 @4、flags @5、anim @6、seq @8、pos[3] @12、yaw @24、speed @28、area @32、
//   session @40、echo @48，其余字段置 0。
// 只验证「本机位置发出去、对端位置收进来」；不含握手、房间码、敌人/物品同步。
#include "native.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define SWCO_MAGIC 0x4f435753u
#define COOP_VERSION 125   // SavageWind-Coop 0.6.2；包布局仍 1464 B，tag 8 B
#define STATE_SIZE 1464
#define COOP_TAG 8

void s2a_mod_set_remote(const float pos[3]);   // P2：把对端位置交给 mod（s2a_mod.c）

// SipHash-2-4 + join-code key（协议 53）：与 SavageWind-Coop 0.3.0 的 runtime/coop_net.c 同源，MIT。
static uint64_t g_k0, g_k1;
static inline uint64_t rotl64(uint64_t x, int b) { return (x << b) | (x >> (64 - b)); }
#define SIPROUND do { v0 += v1; v1 = rotl64(v1, 13); v1 ^= v0; v0 = rotl64(v0, 32); v2 += v3; v3 = rotl64(v3, 16); \
    v3 ^= v2; v0 += v3; v3 = rotl64(v3, 21); v3 ^= v0; v2 += v1; v1 = rotl64(v1, 17); v1 ^= v2; v2 = rotl64(v2, 32); } while (0)
static uint64_t siphash24(uint64_t k0, uint64_t k1, const unsigned char *in, size_t len) {
    uint64_t v0 = 0x736f6d6570736575ull ^ k0, v1 = 0x646f72616e646f6dull ^ k1;
    uint64_t v2 = 0x6c7967656e657261ull ^ k0, v3 = 0x7465646279746573ull ^ k1;
    size_t end = len & ~(size_t)7;
    for (size_t i = 0; i < end; i += 8) {
        uint64_t m = 0;
        for (int j = 7; j >= 0; j--) m = (m << 8) | in[i + j];
        v3 ^= m; SIPROUND; SIPROUND; v0 ^= m;
    }
    uint64_t b = (uint64_t)len << 56;
    for (size_t j = 0; j < (len & 7); j++) b |= (uint64_t)in[end + j] << (8 * j);
    v3 ^= b; SIPROUND; SIPROUND; v0 ^= b;
    v2 ^= 0xff; SIPROUND; SIPROUND; SIPROUND; SIPROUND;
    return v0 ^ v1 ^ v2 ^ v3;
}
static void code_key_derive(const char *code) {
    unsigned char c[64];
    size_t n = 0;
    while (code && (*code == ' ' || *code == '\t')) code++;
    for (; code && *code && n < sizeof c; code++) c[n++] = (unsigned char)(*code >= 'A' && *code <= 'Z' ? *code + 32 : *code);
    while (n && (c[n - 1] == ' ' || c[n - 1] == '\t' || c[n - 1] == '\r' || c[n - 1] == '\n')) n--;
    uint64_t k0 = siphash24(0x5361766167655769ull, 0x6e64436f6f704b30ull, c, n);
    uint64_t k1 = siphash24(0x5361766167655769ull, 0x6e64436f6f704b31ull, c, n);
    for (uint32_t i = 0; i < (1u << 20); i++) {   // 协议 100 的拉伸：每次启动一次
        uint64_t next = siphash24(k0, k1, c, n);
        k1 = siphash24(k1, k0, c, n) ^ i;
        k0 = next;
    }
    g_k0 = k0;
    g_k1 = k1;
}
static void tag_put(unsigned char *p, uint64_t t) { for (int i = 0; i < 8; i++) p[i] = (unsigned char)(t >> (8 * i)); }
static bool tag_check(const unsigned char *w, ssize_t n) {
    if (n < COOP_TAG + 8) return false;
    unsigned char t[8];
    tag_put(t, siphash24(g_k0, g_k1, w, (size_t)(n - COOP_TAG)));
    return memcmp(t, w + n - COOP_TAG, 8) == 0;
}

static int g_fd = -1;
static struct sockaddr_in g_peer;
static uint32_t g_seq;
static uint64_t g_session;   // 随机会话 id（host 会 retire 旧 session，重连必须用新的）
static uint64_t g_host_session, g_cookie;           // host 的 session / challenge cookie
static uint32_t g_host_area;                        // host state 里的 area（P2 验证：先回发同一区域）
static int g_my_id = 1, g_have_host;                 // host 分配的 guest id（未确认前按第一个 guest=1）
static int g_frames, g_rx, g_tx_fail;

static void init(void) {
    const char *peer = getenv("S2A_COOP_PEER");     // "ip:port"；P1 缺省 PC 端 192.168.31.138:47000
    const char *port_s = getenv("S2A_COOP_PORT");   // 本地端口，缺省 47000
    const char *code = getenv("S2A_COOP_CODE");     // join code，缺省与 PC 端一致
    if (!peer || !*peer) peer = "192.168.31.138:47000";
    char ip[64] = "";
    int port = 47000;
    const char *colon = strrchr(peer, ':');
    if (colon) {
        size_t n = (size_t)(colon - peer);
        if (n >= sizeof ip) n = sizeof ip - 1;
        memcpy(ip, peer, n);
        ip[n] = 0;
        port = atoi(colon + 1);
    } else {
        snprintf(ip, sizeof ip, "%s", peer);
    }
    arc4random_buf(&g_session, sizeof g_session);
    if (!g_session) g_session = 1;
    int local = port_s && *port_s ? atoi(port_s) : 47000;
    g_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (g_fd < 0) { LOG("coop P1：socket 失败（errno=%d）", errno); return; }
    struct sockaddr_in me;
    memset(&me, 0, sizeof me);
    me.sin_family = AF_INET;
    me.sin_port = htons((uint16_t)local);
    me.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(g_fd, (struct sockaddr *)&me, sizeof me)) {
        LOG("coop P1：bind %d 失败（errno=%d）", local, errno);
        close(g_fd); g_fd = -1; return;
    }
    memset(&g_peer, 0, sizeof g_peer);
    g_peer.sin_family = AF_INET;
    g_peer.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, ip, &g_peer.sin_addr) != 1) {
        LOG("coop P1：对端地址 %s 无效", ip);
        close(g_fd); g_fd = -1; return;
    }
    LOG("coop P1：本地端口 %d，对端 %s:%d", local, ip, port);
    code_key_derive(code && *code ? code : "123456");
    LOG("coop P1：join-code key 已派生（%s）", code && *code ? "环境变量" : "缺省 123456");
}

static void send_state(const float pos[3]) {
    uint8_t buf[STATE_SIZE + COOP_TAG];
    memset(buf, 0, sizeof buf);
    uint32_t magic = SWCO_MAGIC;
    memcpy(buf + 0, &magic, 4);
    buf[4] = COOP_VERSION;   // version
    buf[5] = 1;              // flags: COOP_FLAG_IN_WORLD
    uint32_t seq = ++g_seq;
    memcpy(buf + 8, &seq, 4);
    memcpy(buf + 12, pos, 12);
    float yaw = 0, speed = 0;
    memcpy(buf + 24, &yaw, 4);
    memcpy(buf + 28, &speed, 4);
    uint32_t area = g_host_area;
    memcpy(buf + 32, &area, 4);
    memcpy(buf + 40, &g_session, 8);                 // 本机 session
    uint64_t echo = g_have_host ? g_host_session : g_session;
    memcpy(buf + 48, &echo, 8);                      // echo：host 的 session
    buf[1424] = (uint8_t)g_my_id;                    // origin：guest 自己的 id（offsetof 实测 1424）
    buf[1425] = 0;                                   // your_id（host 才填）
    memcpy(buf + 1432, &g_cookie, 8);                // challenge：host 发来的 cookie
    tag_put(buf + STATE_SIZE, siphash24(g_k0, g_k1, buf, STATE_SIZE));
    if (sendto(g_fd, buf, sizeof buf, 0, (struct sockaddr *)&g_peer, sizeof g_peer) < 0 && ++g_tx_fail <= 3)
        LOG("coop P1：sendto 失败（errno=%d）", errno);
    static int sent;
    if (++sent % 120 == 0)
        LOG("coop P1：send echo=%#llx challenge=%#llx origin=%d host=%d",
            (unsigned long long)echo, (unsigned long long)g_cookie, g_my_id, g_have_host);
}

static void recv_state(void) {
    for (;;) {
        uint8_t buf[STATE_SIZE + 64];
        ssize_t n = recvfrom(g_fd, buf, sizeof buf, MSG_DONTWAIT, NULL, NULL);
        if (n <= 0) break;
        if (!tag_check(buf, n)) continue;
        ssize_t plen = n - COOP_TAG;
        if (plen < 24) continue;
        uint32_t magic;
        memcpy(&magic, buf, 4);
        if (magic == 0x56435753u && plen == 24 && buf[4] == COOP_VERSION) {   // "SWCV" CoopChallenge（事件包同名，靠长度区分）
            uint64_t ck;
            memcpy(&ck, buf + 16, 8);
            if (ck && ck != g_cookie) {
                g_cookie = ck;
                LOG("coop P1：收到 host challenge（cookie 已更新）");
            }
            continue;   // challenge 的 session 字段是 guest 自己，不当作 host session
        }
        if (magic != SWCO_MAGIC || buf[4] != COOP_VERSION || plen < 1424) continue;
        if (buf[1424] == 0) {   // host 的 state：your_id 是分配给我们的 id
            uint64_t hs;
            memcpy(&hs, buf + 40, 8);
            g_host_session = hs;
            g_my_id = buf[1425] ? buf[1425] : 1;
            if (!g_have_host) {
                g_have_host = 1;
                LOG("coop P1：host 已确认（your_id=%d, session=%#llx）", g_my_id, (unsigned long long)hs);
            }
        }
        float pos[3];
        memcpy(pos, buf + 12, 12);
        memcpy(&g_host_area, buf + 32, 4);   // 记录 host 的 area（P2 验证用）
        s2a_mod_set_remote(pos);
        float yaw;
        memcpy(&yaw, buf + 24, 4);
        uint32_t seq;
        memcpy(&seq, buf + 8, 4);
        g_rx++;
        if (g_rx <= 3 || g_rx % 60 == 0)
            LOG("coop P1：收到对端 seq=%u pos=(%.2f, %.2f, %.2f) yaw=%.1f（第 %d 个）",
                seq, pos[0], pos[1], pos[2], yaw, g_rx);
    }
}

// 每帧 present 线程调：20 Hz 发本机位置，非阻塞收对端位置。
void s2a_coop_net_frame(const float pos[3]) {
    static int tried;
    if (!tried) { tried = 1; init(); }
    if (g_fd < 0) return;
    recv_state();
    if (++g_frames % 3) return;   // 60 Hz present → 20 Hz
    send_state(pos);
}
