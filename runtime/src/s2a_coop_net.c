// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// 旷野之息 co-op 的宿主侧网络层（P1/P2 spike 收口）：20 Hz 发本机 state，非阻塞收对端 state / challenge；
// 线协议、join-code 派生与 tag 在 s2a_coop_proto.c。
//
// 配置只认玩家显式给的设置，缺一项就明确报「未配置」、不发包，不用写死的地址 / 房间码兜底：
//   S2A_COOP_PEER=ip[:port]   对端（PC 版 Savage Wind Co-op）；端口缺省 47000
//   S2A_COOP_CODE=<房间码>    与对端一致（协议 129）
//   S2A_COOP_PORT=<本地端口>  可选，缺省 47000
// 状态包字段与来源：位置来自 s2a_mod.c 的 guest 读取；area / session / cookie 来自 host 的包或本机随机 session。
#include "native.h"
#include "s2a_coop_anim.h"
#include "s2a_coop_astree.h"
#include "s2a_coop_chunk.h"
#include "s2a_coop_event.h"
#include "s2a_coop_enemy.h"
#include "s2a_coop_obj.h"
#include "s2a_coop_party.h"
#include "s2a_coop_inv.h"
#include "s2a_coop_worldev.h"
#include "s2a_coop_progev.h"
#include "s2a_coop_obj_events.h"
#include "s2a_coop_misc_events.h"
#include "s2a_coop_host.h"
#include "s2a_coop_pvp.h"
#include "s2a_coop_config.h"
#include "s2a_coop_proto.h"
#include "s2a_coop_roster.h"
#include "s2a_coop_sched.h"
#include "s2a_coop_status.h"
#include "s2a_docs.h"

#include <arpa/inet.h>
#include <errno.h>
#include <math.h>
#include <netinet/in.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

void s2a_mod_set_remote(const float pos[3]);   // P2：把对端位置交给 mod（s2a_mod.c）
__attribute__((weak)) void s2a_mod_set_remote(const float pos[3]) { (void)pos; }

static s2a_coop_key g_key;
static int g_init, g_fd = -1;
static struct sockaddr_in g_peer;
static uint32_t g_seq;
static uint64_t g_session;   // 随机会话 id（host 会 retire 旧 session，重连必须用新的）
static uint64_t g_host_session, g_cookie;           // host 的 session / challenge cookie
static uint64_t g_challenge_ns;
static int g_host_mode;                                // N4：本机开房（等待/接受一个访客）
static s2a_coop_host g_host_sm;
static uint64_t g_peer_session;                        // 开房模式：已确认访客的 session
static int g_peer_session_known;
static uint8_t g_peer_id = 1;                          // 开房模式：分配给访客的 id
static int g_host_chal_said;
static uint32_t g_local_area, g_remote_area;        // 本机区域 CRC / 对端 state 里的 area
static int g_my_id = 1, g_have_host;                // host 分配的 guest id（未确认前按第一个 guest=1）
static int g_rx, g_tx_fail, g_names_rx;
static s2a_coop_sched g_sched;
static int g_sched_ready;
static float g_remote[3]; static float g_remote_yaw; static int g_have_remote;
static uint32_t g_local_flags_extra;
static int g_remote_anim, g_remote_anim_seq, g_remote_upper, g_remote_upper_seq, g_remote_face;
static uint8_t g_host_revive_hi;
static uint8_t g_host_share_opts;
static int g_host_enemy_hp = -1;
// 房主声明的复活模式（0 关 / 1 限时 / 2 共享 / 3 限时单人）；-1 = 还没收到
static int g_host_revive_mode = -1;
// 每人一份远端状态（0 = 房主，1..7 = 访客）：房主给每名已确认访客存一份，访客收房主与经房主中继的其他访客。
// 旧接口 s2a_coop_net_remote() 继续返回主替身那份（房主跟主访客、访客跟房主），多人用 remote_of / remote_ids。
typedef struct {
    int used;
    uint32_t area, flags, seq;
    float pos[3], yaw;
    int anim, anim_seq, anim_upper, anim_upper_seq, face;
    int8_t aim_pitch, aim_yaw, prev_aim_yaw;
    uint8_t aim_flags;
    uint64_t prev_aim_ns;
    s2a_coop_equip equip;
    uint64_t rx_ns, session, name_ns;
} coop_remote_slot;
static coop_remote_slot g_remotes[S2A_COOP_ROSTER_MAX];
static s2a_coop_roster g_roster;
static int g_roster_ready;
static uint8_t g_guest_players;   // 只采纳房主自己发送的在线位图，0 表示未提供
typedef struct host_visit {
    uint64_t session;
    struct host_visit *previous;
} host_visit;
static host_visit *g_host_visits;
static s2a_coop_equip g_remote_equip;
static uint32_t g_remote_flags;
static s2a_coop_as_tree g_astree_local, g_astree_remote;
static int g_astree_has_local, g_astree_have_remote;
static uint32_t g_astree_seq, g_astree_rseq;
static uint64_t g_astree_rx_ns;
static uint64_t g_aim_tree_session, g_aim_state_session;
static s2a_coop_chunk_rx g_chunk_rx;
static uint32_t g_chunk_msg;
static s2a_coop_event_link g_ev_link;
// N5 多访客：房主按访客 id 各留一条双向事件可靠链，访客之间的事件经房主中继（出站序号各访客独立）。
static s2a_coop_event_link g_ev_fwd[S2A_COOP_HOST_MAX_PLAYERS];
static uint64_t g_ev_peer_session[S2A_COOP_HOST_MAX_PLAYERS];
// 每条来源链最多一条已在本机保存、仍有访客未入队的事件。
static struct {
    s2a_coop_event_item item;
    uint32_t remaining;
} g_ev_relay[S2A_COOP_HOST_MAX_PLAYERS];
static int g_ev_rx_count, g_ev_said;
static s2a_coop_area_fx g_areafx_q[16];
static int g_areafx_n;
static s2a_coop_arrow_fly g_arrowfly_q[16];
static int g_arrowfly_n;
static int g_arrowfly_said;
static s2a_coop_gone g_gone_q[16];
static int g_gone_n, g_gone_said;
static s2a_coop_enemy_weapon g_ew_q[16];
static int g_ew_n, g_ew_said;
static s2a_coop_enemy_weapon_rest g_ewr_q[16];
static int g_ewr_n, g_ewr_said;
static s2a_coop_event_item g_progev_q[32];
static int g_progev_n, g_progev_said;
static s2a_coop_event_item g_obj_ev_q[32];
static int g_obj_ev_n, g_obj_ev_said;
static s2a_coop_event_item g_misc_ev_q[32];
static int g_misc_ev_n, g_misc_ev_said;
static s2a_coop_enemy_world g_enemy_world;
typedef struct { int entry, name; } enemy_cursor;
static enemy_cursor g_enemy_cursor[S2A_COOP_HOST_MAX_PLAYERS];
static int g_have_enemies;
static uint64_t g_enemies_rx_ns;
static uint32_t g_enemy_eseq;
static int g_enemy_said, g_enemy_rx;
static s2a_coop_enemy_entry g_local_enemies[S2A_COOP_ENEMY_MAX];
static int g_local_enemy_n;
static s2a_coop_spawn_name g_sp_names[16];
static int g_sp_n, g_sp_turn;
static s2a_coop_obj g_local_objs[S2A_COOP_OBJ_MAX];
static int g_local_obj_n;
static s2a_coop_obj_packet g_remote_objs;
static int g_have_objs, g_obj_said, g_obj_rx;
static uint64_t g_objs_rx_ns;
// 多来源（房主 + 多个访客）世界样本按 hash 合并：每条记到达时间，超过 1.5 s 未刷新视为过期。
#define S2A_COOP_REMOTE_TTL_NS 1500000000ull
static uint64_t g_remote_obj_at[S2A_COOP_OBJ_MAX];
static uint32_t g_obj_seq;
static uint8_t g_remote_weather, g_remote_moon, g_remote_bloodmoon;
static int g_weather_said;
static float g_remote_hour = -1.0f;
static uint64_t g_hour_rx_ns;
static s2a_coop_vitals g_remote_vitals;
static int g_have_vitals, g_vitals_said;
static uint64_t g_vitals_rx_ns;
static s2a_coop_sharedinv g_remote_sinv;
static int g_have_sinv, g_sinv_said;
static s2a_coop_sharedinv g_sinv_q[16];
static int g_sinv_n;
// B5 赠送料理：请求与结果的接收队列（各 8 条，按到达顺序）。
static s2a_coop_dish_offer g_dish_offer_q[8];
static int g_dish_offer_n;
static s2a_coop_dish_result g_dish_result_q[8];
static int g_dish_result_n;
static uint64_t g_sinv_rx_ns;
static s2a_coop_shared_dish g_remote_dish;
static int g_have_dish, g_dish_said;
static uint64_t g_dish_rx_ns;
static int g_aim_pitch, g_aim_yaw, g_aim_flags;
static uint64_t g_rx_ns;
static char g_name[S2A_COOP_NAME_LEN] = "Raynex";
static s2a_coop_equip g_equip;
static uint8_t g_face;

void s2a_coop_net_set_equip(const s2a_coop_equip *eq) {
    if (eq) g_equip = *eq;
    else memset(&g_equip, 0, sizeof g_equip);
}

void s2a_coop_net_set_face(uint8_t face) {
    g_face = face < COOP_FACE_COUNT ? face : 0;
}

void s2a_coop_net_set_astree(const s2a_coop_as_tree *t) {
    if (t && s2a_coop_astree_ok(t)) {
        g_astree_local = *t;
        g_astree_has_local = 1;
    } else {
        g_astree_has_local = 0;
    }
}

static void init(void) {
    g_init = 1;
    s2a_coop_config cfg;
    char cfg_path[1200], docs[1200];
    docs[0] = 0;
    if (s2a_docs_path(docs, sizeof docs, "coop.ini") >= (int)sizeof docs) docs[0] = 0;
    int on = s2a_coop_config_get(docs, &cfg, cfg_path, sizeof cfg_path);
    if (cfg_path[0]) LOG("coop：读配置（路径不打印）");
    if (!on) {
        const char *ep = getenv("S2A_COOP_PEER");
        if (cfg.enabled == 0 && !(ep && *ep))
            LOG("coop：配置里关了联机，不启动");
        else if (!cfg.peer[0]) LOG("coop：未配置对端（S2A_COOP_PEER=ip[:port]），联机不启动");
        else if (!cfg.code[0]) LOG("coop：未配置房间码（S2A_COOP_CODE），联机不启动");
        else LOG("coop：联机未启用，不启动");
        return;
    }
    const char *peer = cfg.peer, *code = cfg.code, *name = cfg.name;
    const char *port_s = getenv("S2A_COOP_PORT");
    if (!peer[0]) {
        // N4 Raynex 开房：无对端，监听本地端口等一个访客
        int local = port_s && *port_s ? atoi(port_s) : 47000;
        if (local < 1 || local > 65535) { LOG("coop：本地端口无效（%d），开房不启动", local); return; }
        arc4random_buf(&g_session, sizeof g_session);
        if (!g_session) g_session = 1;
        g_fd = socket(AF_INET, SOCK_DGRAM, 0);
        if (g_fd < 0) { LOG("coop：socket 失败（errno=%d）", errno); return; }
        struct sockaddr_in me;
        memset(&me, 0, sizeof me);
        me.sin_family = AF_INET;
        me.sin_port = htons((uint16_t)local);
        me.sin_addr.s_addr = htonl(INADDR_ANY);
        if (bind(g_fd, (struct sockaddr *)&me, sizeof me)) {
            LOG("coop：bind %d 失败（errno=%d），开房不启动", local, errno);
            close(g_fd); g_fd = -1; return;
        }
        g_host_mode = 1;
        g_my_id = 0;
        g_host_revive_hi = s2a_coop_pvp_host_opts(cfg.pvp, cfg.story, cfg.liveworld, cfg.lwhits);
        g_host_revive_mode = cfg.revive;
        g_host_enemy_hp = cfg.enemy_hp;
        g_host_share_opts = s2a_coop_pvp_host_share_opts(cfg.prog, cfg.inv, cfg.rupees, cfg.hostsave);
        g_host_session = g_session;
        s2a_coop_host_init(&g_host_sm, g_session);
        s2a_coop_key_from_code(&g_key, code);
        if (name && *name) { snprintf(g_name, sizeof g_name, "%s", name); g_name[sizeof g_name - 1] = 0; }
        LOG("coop：开房模式 本地端口 %d，房间码已配置（地址/昵称不打印）", local);
        return;
    }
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
    int local = port_s && *port_s ? atoi(port_s) : 47000;
    if (port < 1 || port > 65535 || local < 1 || local > 65535) {
        LOG("coop：端口无效（本机 %d、对端 %d），联机不启动", local, port);
        return;
    }
    if (inet_pton(AF_INET, ip, &g_peer.sin_addr) != 1) {
        LOG("coop：对端地址无效，联机不启动");
        return;
    }
    arc4random_buf(&g_session, sizeof g_session);
    if (!g_session) g_session = 1;
    g_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (g_fd < 0) { LOG("coop：socket 失败（errno=%d）", errno); return; }
    struct sockaddr_in me;
    memset(&me, 0, sizeof me);
    me.sin_family = AF_INET;
    me.sin_port = htons((uint16_t)local);
    me.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(g_fd, (struct sockaddr *)&me, sizeof me)) {
        LOG("coop：bind %d 失败（errno=%d），联机不启动", local, errno);
        close(g_fd); g_fd = -1; return;
    }
    g_peer.sin_family = AF_INET;
    memset(&g_peer.sin_zero, 0, sizeof g_peer.sin_zero);
    g_peer.sin_port = htons((uint16_t)port);
    s2a_coop_key_from_code(&g_key, code);
    { const char *nm = name && *name ? name : NULL; if (nm) { snprintf(g_name, sizeof g_name, "%s", nm); g_name[sizeof g_name - 1] = 0; } }
    LOG("coop：本地端口 %d，对端已配置，房间码已配置（地址/昵称不打印）", local);
}

// S2A_COOP_DUMP=1：抓包日志（方向 / 长度 / magic / version），state 包额外打印动作、朝向、速度、origin 和间隔；
// 前 20 包全打、之后每 120 包一条。不打印 session / cookie / 房间码。
static uint64_t mono_ns(void);
static int peer_confirmed(void) {
    if (g_host_mode) return g_peer_session_known && g_peer.sin_port != 0;
    return g_have_host && g_remotes[0].used;
}
static uint64_t local_echo(void) {
    if (g_host_mode) return g_peer_session_known ? g_peer_session : g_session;
    return g_have_host ? g_host_session : g_session;
}
static int wire_session_ok(uint64_t sess, uint64_t echo) {
    if (g_host_mode) {
        if (!g_peer_session_known || sess != g_peer_session) return 0;
        return echo == 0 || echo == g_session;
    }
    return g_have_host && sess == g_host_session;
}

// N5 世界包来源校验：房主接受任一已确认访客（转给其他访客），本地视图仍只跟主访客（单人替身）；访客只认房主。
static int host_accepts_world_from(const struct sockaddr_in *from, uint64_t sess, uint64_t echo) {
    uint8_t pid = 0;
    return s2a_coop_host_check_peer(&g_host_sm, from->sin_addr.s_addr, ntohs(from->sin_port), sess, echo, mono_ns(),
                                    &pid);
}

static void reset_enemies(uint16_t generation) {
    s2a_coop_enemy_reset(&g_enemy_world, g_local_area, generation);
    memset(g_enemy_cursor, 0, sizeof g_enemy_cursor);
    g_have_enemies = 0;
    g_enemies_rx_ns = 0;
    g_local_enemy_n = g_sp_n = g_sp_turn = 0;
}

// 条目与生成名各有独立轮次。每个接收者只推进自己的游标，最多扫表一遍。
static void enemy_page(s2a_coop_enemy_packet *ep, int receiver, uint64_t now) {
    if (receiver < 0 || receiver >= S2A_COOP_HOST_MAX_PLAYERS) return;
    enemy_cursor *cursor = &g_enemy_cursor[receiver];
    int n = g_enemy_world.count;
    for (int i = 0; i < n && ep->count < S2A_COOP_ENEMY_MAX; i++) {
        const s2a_coop_enemy_record *r = &g_enemy_world.records[cursor->entry];
        cursor->entry = (cursor->entry + 1) % n;
        uint64_t at;
        s2a_coop_enemy_entry entry;
        if (!s2a_coop_enemy_view(r, receiver, now, &entry, &at)) continue;
        if (!at || now - at >= S2A_COOP_ENEMY_FRESH_NS) {
            // 只有收件人仍在加载时，补发已结算伤害，不把旧位置和动作当成新样本。
            const s2a_coop_enemy_sample *own = &r->source[receiver];
            if (!g_host_mode || !receiver || !entry.damage || !(own->entry.flags & S2A_COOP_ENEMY_LOADED) ||
                now - own->at >= S2A_COOP_ENEMY_FRESH_NS || (entry.flags & S2A_COOP_ENEMY_SPAWNED)) continue;
            entry = (s2a_coop_enemy_entry){.hash = r->hash, .damage = entry.damage};
        }
        ep->e[ep->count++] = entry;
    }
    int names = 0;
    for (int i = 0; i < n && names < S2A_COOP_ENEMY_SPAWN_NAMES; i++) {
        const s2a_coop_enemy_record *r = &g_enemy_world.records[cursor->name];
        cursor->name = (cursor->name + 1) % n;
        if (r->name.id && r->name_source != receiver && now - r->name_at <= S2A_COOP_REMOTE_TTL_NS)
            ep->names[names++] = r->name;
    }
}

static void remote_obj_merge(const s2a_coop_obj_packet *op, uint64_t now) {
    int w = 0;
    for (int i = 0; i < g_remote_objs.count && i < S2A_COOP_OBJ_MAX; i++) {
        if (g_remote_obj_at[i] && now > g_remote_obj_at[i] && now - g_remote_obj_at[i] > S2A_COOP_REMOTE_TTL_NS) continue;
        if (w != i) {
            g_remote_objs.o[w] = g_remote_objs.o[i];
            g_remote_obj_at[w] = g_remote_obj_at[i];
        }
        w++;
    }
    g_remote_objs.count = (uint8_t)w;
    for (int i = 0; i < op->count && i < S2A_COOP_OBJ_MAX; i++) {
        const s2a_coop_obj *r = &op->o[i];
        if (!r->hash) continue;
        int k = -1;
        for (int j = 0; j < g_remote_objs.count; j++)
            if (g_remote_objs.o[j].hash == r->hash) { k = j; break; }
        if (k >= 0 && (int16_t)(r->gen - g_remote_objs.o[k].gen) < 0) continue;   // 旧代次不覆盖新样本
        if (k < 0) {
            if (g_remote_objs.count < S2A_COOP_OBJ_MAX) {
                k = g_remote_objs.count++;
            } else {
                k = 0;
                for (int j = 1; j < S2A_COOP_OBJ_MAX; j++)
                    if (g_remote_obj_at[j] < g_remote_obj_at[k]) k = j;
            }
        }
        g_remote_objs.o[k] = *r;
        g_remote_obj_at[k] = now;
    }
}

static void dump_packet(const char *dir, const uint8_t *b, size_t n) {
    static int on = -1, cnt, every = -1;
    static uint64_t last_ns[2];
    static int have_ns[2];
    if (on < 0) { const char *v = getenv("S2A_COOP_DUMP"); on = v && *v; }
    if (every < 0) { const char *v = getenv("S2A_COOP_DUMP_ALL"); every = v && *v; }
    if (!on || n < 8) return;
    if (!every) { if (++cnt > 20 && cnt % 120) return; } else cnt++;
    uint64_t now = mono_ns();
    int di = dir && strcmp(dir, "发") == 0 ? 0 : 1;
    double dt_ms = have_ns[di] && now >= last_ns[di] ? (double)(now - last_ns[di]) / 1e6 : 0.0;
    last_ns[di] = now;
    have_ns[di] = 1;
    if (n >= S2A_COOP_STATE_SIZE + S2A_COOP_TAG_SIZE && b[0] == 'S' && b[1] == 'W' && b[2] == 'C' && b[3] == 'O') {
        uint32_t seq = (uint32_t)b[8] | (uint32_t)b[9] << 8 | (uint32_t)b[10] << 16 | (uint32_t)b[11] << 24;
        float yaw, speed;
        memcpy(&yaw, b + 24, sizeof yaw);
        memcpy(&speed, b + 28, sizeof speed);
        char w[33], sh[33], bw[33], ar[3][33];
        memcpy(w, b + 56, 32), w[32] = 0;
        memcpy(sh, b + 88 + 84, 32), sh[32] = 0;
        memcpy(bw, b + 88 + 84 * 2, 32), bw[32] = 0;
        for (int i = 0; i < 3; i++) memcpy(ar[i], b + 592 + i * 32, 32), ar[i][32] = 0;
        char h0[25];
        memcpy(h0, b + 1120, 24), h0[24] = 0;
        LOG("coop 抓包 #%d %s %zu B state dt=%.1fms anim=%u seq=%u anim_seq=%u upper_seq=%u upper=%u yaw=%.1f speed=%.2f origin=%u your_id=%u role=%u players=%#x aim=%d/%d/%u face=%u w=%s s=%s b=%s armor=%s/%s/%s held=%s",
            cnt, dir, n, dt_ms, (unsigned)(b[6] | b[7] << 8), seq, b[36], b[37],
            (unsigned)(b[38] | b[39] << 8), yaw, speed, b[1424], b[1425], b[1426], b[1427],
            (int)(int8_t)b[689], (int)(int8_t)b[690], b[691], b[688], w[0] ? w : "-", sh[0] ? sh : "-", bw[0] ? bw : "-",
            ar[0][0] ? ar[0] : "-", ar[1][0] ? ar[1] : "-", ar[2][0] ? ar[2] : "-", h0[0] ? h0 : "-");
        return;
    }
    char magic[5] = {0};
    for (int i = 0; i < 4; i++) magic[i] = b[i] >= 32 && b[i] < 127 ? (char)b[i] : '.';
    LOG("coop 抓包 #%d %s %zu B magic=%s version=%u payload=%zu head=%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x",
        cnt, dir, n, magic, n > 4 ? b[4] : 0, n - 8,
        b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
}

static s2a_coop_mtu g_mtu;
static int chunk_mode(void) {
    static int mode = -1;
    if (mode < 0) {
        const char *v = getenv("S2A_COOP_CHUNK");
        mode = !v || !*v ? 2 : (strcmp(v, "0") == 0 ? 0 : 1);   // 0 关 / 1 强制 / 2 自动（默认）
    }
    return mode;
}

// 发送一个正文（含自身 8 字节 tag 的完整报文）。S2A_COOP_CHUNK=0 关、=1 强制；
// 默认自动（参考 mtu_want_chunk）：2.5 s 收不到全尺寸包或中途停收 → 切 <=1200 B 分片。
static int send_built_to(const uint8_t *buf, size_t n, const struct sockaddr_in *to) {
    size_t body_len = n > S2A_COOP_CHUNK_TAG ? n - S2A_COOP_CHUNK_TAG : 0;
    int say = 0;
    int want = s2a_coop_mtu_want(&g_mtu, (int)body_len, chunk_mode(), mono_ns(), &say);
    if (say)
        LOG("coop：联机：%s → 切换 <=1200B 分片（VPN/MTU 丢包？）",
            say == 2 ? "2.5 秒未收到全尺寸包" : "2.5 秒内未收到全尺寸包");
    if (want && body_len > S2A_COOP_CHUNK_PAYLOAD) {
        uint32_t mid = ++g_chunk_msg;
        int sent = 1;
        uint8_t part[16 + S2A_COOP_CHUNK_PAYLOAD + 8];
        for (int i = 0; i < 2; i++) {
            size_t pn = s2a_coop_chunk_build(&g_key, buf, body_len, mid, i, part, sizeof part);
            if (!pn) {
                sent = 0;
            } else if (sendto(g_fd, part, pn, 0, (const struct sockaddr *)to, sizeof *to) < 0) {
                if (++g_tx_fail <= 3) LOG("coop：SWCK sendto 失败（errno=%d）", errno);
                sent = 0;
            }
        }
        return sent;
    }
    if (sendto(g_fd, buf, n, 0, (const struct sockaddr *)to, sizeof *to) < 0) {
        if (++g_tx_fail <= 3) LOG("coop：sendto 失败（errno=%d）", errno);
        return 0;
    }
    return 1;
}

static void send_built(const uint8_t *buf, size_t n) {
    if (g_host_mode && !g_peer_session_known) return;
    send_built_to(buf, n, &g_peer);
}

static struct sockaddr_in peer_addr_of(const s2a_coop_host_peer *p) {
    struct sockaddr_in to;
    memset(&to, 0, sizeof to);
    to.sin_family = AF_INET;
    to.sin_addr.s_addr = p->ip;
    to.sin_port = htons(p->port);
    return to;
}

static int same_peer_addr(const struct sockaddr_in *a, const s2a_coop_host_peer *p) {
    return a->sin_addr.s_addr == p->ip && a->sin_port == htons(p->port);
}

static void host_ev_reset(uint8_t id) {
    if (id >= S2A_COOP_HOST_MAX_PLAYERS) return;
    s2a_coop_enemy_bind(&g_enemy_world, id, 0);
    g_enemy_cursor[id] = (enemy_cursor){0};
    s2a_coop_event_link_reset(&g_ev_fwd[id]);
    g_ev_peer_session[id] = 0;
    g_ev_relay[id].item.id = 0;
    for (int src = 1; src < S2A_COOP_HOST_MAX_PLAYERS; src++) g_ev_relay[src].remaining &= ~(1u << id);
}

// N5：房主给每个已确认访客各发一包事件（序号/重传各自独立）。
// 同一访客的上下行共用一条链，链的 out 是房主发给该访客的事件，in_last 是
// 访客发来的连续序号。这样访客的 ACK 会真正清掉房主的重发队首。
static void host_send_events(void) {
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++) {
        const s2a_coop_host_peer *p = &g_host_sm.peers[i];
        if (!p->used || !p->id || !p->session || p->id >= S2A_COOP_HOST_MAX_PLAYERS) continue;
        uint64_t now = mono_ns();
        s2a_coop_event_packet ep;
        int has = s2a_coop_event_prepare(&g_ev_fwd[p->id], &ep, g_session, p->session, now);
        if (!has) continue;
        uint8_t buf[S2A_COOP_EVENT_WIRE];
        size_t n = s2a_coop_event_build(&g_key, &ep, buf);
        if (!n) continue;
        struct sockaddr_in to = peer_addr_of(p);
        send_built_to(buf, n, &to);
    }
}

static int is_dish_event(uint16_t type) {
    return type == S2A_COOP_EV_DISH || type == S2A_COOP_EV_DISH_RESULT;
}

// 访客只知道自己和房主的会话。访客之间由房主核对两端，给请求补上收方会话。
static uint64_t event_session(int pid) {
    if (pid == g_my_id) return g_session;
    if (!pid) return g_host_session;
    return g_host_mode ? g_ev_peer_session[pid] : 0;
}

// 请求和回执均按负载里的席位和会话定向。无效或过期交易不能退回广播，也不能等到席位换人再交付。
static int dish_target(uint16_t type, const void *data, int len, int origin, uint8_t *relay) {
    s2a_coop_dish_offer offer;
    s2a_coop_dish_result result;
    int request = type == S2A_COOP_EV_DISH;
    if (request) {
        if (!s2a_coop_dish_offer_decode(data, len, &offer)) return -1;
    } else if (!s2a_coop_dish_result_decode(data, len, &result)) {
        return -1;
    }
    int src = request ? offer.from_pid : result.from_pid;
    int dst = request ? offer.to_pid : result.to_pid;
    uint64_t from = request ? offer.from : result.from;
    uint64_t to = request ? offer.to : result.to;
    uint64_t source = event_session(src);
    if (src != origin || (source && from != source)) return -1;
    uint64_t session = event_session(dst);
    if (!session) {
        // 只有访客发给另一访客时目标会话未知。请求留空，回执带原赠送方会话。
        if (g_host_mode || src != g_my_id || (request && to)) return -1;
    } else if (to != session) {
        if (!request || to || !g_host_mode || !dst || !relay) return -1;
        offer.to = session;
        s2a_coop_dish_offer_encode(&offer, relay);
    }
    return dst;
}

// N4 多访客：房主的状态/名册广播给所有已确认访客（各自 session/echo/分配 id）。世界包仍走主访客，直到多访客中继接入。
static uint32_t host_players_mask(void) {
    uint32_t mask = 1;
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++)
        if (g_host_sm.peers[i].used && g_host_sm.peers[i].id) mask |= 1u << g_host_sm.peers[i].id;
    return mask;
}

static void host_broadcast_state(const s2a_coop_state *st) {
    if (!g_host_mode) return;
    uint32_t mask = host_players_mask();
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++) {
        s2a_coop_host_peer *p = &g_host_sm.peers[i];
        // 预留席位只接收分配给自己的 SWCO。重复发送，直到访客回显房主会话或超时。
        uint8_t id = p->id ? p->id : p->pending_id;
        if (!p->used || !id || !p->session) continue;
        // send_built 已单发给主访客。主访客离开后 g_peer 仍保留旧地址，不能据此跳过新预留。
        if (p->id && g_peer_session_known && p->session == g_peer_session) continue;
        s2a_coop_state c = *st;
        c.echo = p->session;
        c.your_id = id;
        c.players = mask | (1u << id);
        uint8_t buf[S2A_COOP_STATE_SIZE + S2A_COOP_TAG_SIZE];
        size_t n = s2a_coop_build_state(&g_key, &c, buf);
        struct sockaddr_in to = peer_addr_of(p);
        if (!n || !send_built_to(buf, n, &to)) continue;
        if (p->pending_id) p->echo = c.session;
    }
}

static int same_from(const struct sockaddr_in *a, const struct sockaddr_in *b) {
    return a->sin_addr.s_addr == b->sin_addr.s_addr && a->sin_port == b->sin_port;
}

// N4 多访客：把某位访客的 state 转给其他已确认访客（origin 保留发送者、echo 改成收件人会话），
// 让访客之间也能看到彼此的替身。主替身镜像仍只跟房主/主访客。
static void host_relay_state(uint8_t sender, const s2a_coop_state *st, const struct sockaddr_in *from) {
    if (!g_host_mode) return;
    uint32_t mask = host_players_mask();
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++) {
        const s2a_coop_host_peer *p = &g_host_sm.peers[i];
        if (!p->used || !p->id || !p->session) continue;
        struct sockaddr_in to = peer_addr_of(p);
        if (same_from(&to, from)) continue;
        s2a_coop_state c = *st;
        c.origin = sender;
        c.your_id = p->id;
        c.players = mask;
        c.role = 0;
        c.weather = c.moon_day = c.bloodmoon = 0;
        c.cookie = 0;   // 只属于访客到房主的链路
        c.session = g_host_session;
        c.echo = p->session;
        uint8_t buf[S2A_COOP_STATE_SIZE + S2A_COOP_TAG_SIZE];
        size_t n = s2a_coop_build_state(&g_key, &c, buf);
        if (n) send_built_to(buf, n, &to);
    }
}

// N5 中继：访客上行世界包按房主会话改写后转给其他已确认访客（origin 保留发送者）。
static void host_relay_astree(const s2a_coop_as_tree_packet *ap, const struct sockaddr_in *from) {
    if (!g_host_mode) return;
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++) {
        const s2a_coop_host_peer *p = &g_host_sm.peers[i];
        if (!p->used || !p->id || !p->session) continue;
        struct sockaddr_in to = peer_addr_of(p);
        if (same_from(&to, from)) continue;
        s2a_coop_as_tree_packet c = *ap;
        c.session = g_host_session;
        c.echo = p->session;
        uint8_t b[S2A_COOP_ASTREE_WIRE];
        size_t n = s2a_coop_astree_build(&g_key, &c, b);
        if (n) send_built_to(b, n, &to);
    }
}

static void host_relay_obj(const s2a_coop_obj_packet *op, const struct sockaddr_in *from) {
    if (!g_host_mode) return;
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++) {
        const s2a_coop_host_peer *p = &g_host_sm.peers[i];
        if (!p->used || !p->id || !p->session) continue;
        struct sockaddr_in to = peer_addr_of(p);
        if (same_from(&to, from)) continue;
        s2a_coop_obj_packet c = *op;
        c.session = g_host_session;
        c.echo = p->session;
        uint8_t b[S2A_COOP_OBJ_WIRE];
        size_t n = s2a_coop_obj_pack(&c, b, S2A_COOP_OBJ_BODY_SIZE);
        if (n != S2A_COOP_OBJ_BODY_SIZE) continue;
        uint64_t tag = s2a_coop_siphash24(g_key.k0, g_key.k1, b, n);
        memcpy(b + n, &tag, 8);
        send_built_to(b, n + 8, &to);
    }
}

static void host_broadcast_astree(const s2a_coop_as_tree_packet *ap) {
    if (!g_host_mode) return;
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++) {
        const s2a_coop_host_peer *p = &g_host_sm.peers[i];
        if (!p->used || !p->id || !p->session || same_peer_addr(&g_peer, p)) continue;
        s2a_coop_as_tree_packet c = *ap;
        c.echo = p->session;
        uint8_t b[S2A_COOP_ASTREE_WIRE];
        size_t n = s2a_coop_astree_build(&g_key, &c, b);
        struct sockaddr_in to = peer_addr_of(p);
        if (n) send_built_to(b, n, &to);
    }
}

static void send_enemy_to(const s2a_coop_enemy_packet *ep, const struct sockaddr_in *to) {
    uint8_t b[S2A_COOP_ENEMY_WIRE];
    size_t n = s2a_coop_enemy_pack(ep, b, S2A_COOP_ENEMY_BODY_SIZE);
    if (n != S2A_COOP_ENEMY_BODY_SIZE) return;
    uint64_t tag = s2a_coop_siphash24(g_key.k0, g_key.k1, b, n);
    memcpy(b + n, &tag, sizeof tag);
    send_built_to(b, n + sizeof tag, to);
}

// SWCE 没有来源字段。房主每轮只给每位访客发一份汇总，使用房主序号和收方会话。
static void host_send_enemies(const s2a_coop_enemy_packet *local) {
    uint64_t now = mono_ns();
    s2a_coop_enemy_bind(&g_enemy_world, 0, g_session);
    s2a_coop_enemy_update(&g_enemy_world, 0, g_local_area, local, now);
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++) {
        const s2a_coop_host_peer *p = &g_host_sm.peers[i];
        if (!p->used || !p->id || !p->session) continue;
        s2a_coop_enemy_packet ep = {.version = local->version, .generation = local->generation, .seq = local->seq,
                                    .session = g_session, .echo = p->session, .hour = local->hour};
        if (!g_local_area || !g_remotes[p->id].area || g_remotes[p->id].area == g_local_area)
            enemy_page(&ep, p->id, now);
        struct sockaddr_in to = peer_addr_of(p);
        send_enemy_to(&ep, &to);
    }
}

static void host_broadcast_obj(const s2a_coop_obj_packet *op) {
    if (!g_host_mode) return;
    for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++) {
        const s2a_coop_host_peer *p = &g_host_sm.peers[i];
        if (!p->used || !p->id || !p->session || same_peer_addr(&g_peer, p)) continue;
        s2a_coop_obj_packet c = *op;
        c.echo = p->session;
        uint8_t b[S2A_COOP_OBJ_WIRE];
        size_t n = s2a_coop_obj_pack(&c, b, S2A_COOP_OBJ_BODY_SIZE);
        if (n != S2A_COOP_OBJ_BODY_SIZE) continue;
        uint64_t tag = s2a_coop_siphash24(g_key.k0, g_key.k1, b, n);
        memcpy(b + n, &tag, 8);
        struct sockaddr_in to = peer_addr_of(p);
        send_built_to(b, n + 8, &to);
    }
}

static void send_state(const float pos[3], float yaw, float speed,
                       int anim, int anim_seq, int anim_upper, int anim_upper_seq) {
    s2a_coop_state st;
    memset(&st, 0, sizeof st);
    st.seq = ++g_seq;
    memcpy(st.pos, pos, sizeof st.pos);
    if (isfinite(yaw)) st.yaw = yaw;
    if (isfinite(speed) && speed >= 0.0f) st.speed = speed;
    if (anim >= 0 && anim < COOP_ANIM_COUNT) st.anim = (uint16_t)anim;
    if (anim_upper >= 0 && anim_upper < COOP_ANIM_UPPER_COUNT) st.anim_upper = (uint16_t)anim_upper;
    st.anim_seq = (uint8_t)anim_seq;
    st.anim_upper_seq = (uint8_t)anim_upper_seq;
    st.area = g_local_area ? g_local_area : g_remote_area;
    st.flags = ((pos[0] * pos[0] + pos[1] * pos[1] + pos[2] * pos[2]) > 1.0f ? 1u : 0u) |
               (g_local_flags_extra & ~S2A_COOP_FLAG_IN_WORLD);   // 世界内才声明 IN_WORLD；元素等额外位
    st.session = g_session;
    // 房主同端口重开后不认上一局的 cookie。断收超时先用初次入房的 SWCO 重新请求，
    // 旧房主若只是单向断流，恢复发包时仍可沿用原链和未确认事件。
    int probe = !g_host_mode && g_have_host && !g_remotes[0].used;
    st.echo = probe ? g_session : local_echo();
    if (!g_host_mode && !g_my_id) st.echo = 0;   // SW129 未编号时还没有可回显的房主会话。
    st.origin = g_host_mode ? 0u : (uint32_t)g_my_id;
    st.your_id = g_host_mode ? (uint32_t)g_peer_id : 0u;
    st.role = g_host_mode ? 3u : 0u;
    st.players = g_host_mode && g_peer_session_known ? host_players_mask() : 0u;
    st.cookie = g_host_mode || probe ? 0 : g_cookie;
    st.aim_pitch = (int8_t)g_aim_pitch;                    // 上半身瞄准（P3）：游戏在瞄准时才非 0
    st.aim_yaw = (int8_t)g_aim_yaw;
    st.aim_flags = (uint8_t)g_aim_flags;
    memcpy(st.weapon, g_equip.weapon, sizeof st.weapon);
    memcpy(st.gear, g_equip.gear, sizeof st.gear);
    memcpy(st.armor, g_equip.armor, sizeof st.armor);
    memcpy(st.held, g_equip.held, sizeof st.held);
    st.face = g_face;
    st.weapon[sizeof st.weapon - 1] = 0;
    for (int i = 0; i < (int)S2A_COOP_GEAR_COUNT; i++) st.gear[i].name[sizeof st.gear[i].name - 1] = 0;
    for (int i = 0; i < (int)S2A_COOP_ARMOR_SLOTS; i++) st.armor[i][sizeof st.armor[i] - 1] = 0;
    uint8_t buf[S2A_COOP_STATE_SIZE + S2A_COOP_TAG_SIZE];
    size_t n = s2a_coop_build_state(&g_key, &st, buf);
    send_built(buf, n);
    host_broadcast_state(&st);
    dump_packet("发", buf, n);
    if (peer_confirmed() && g_astree_has_local && s2a_coop_astree_ok(&g_astree_local)) {
        s2a_coop_as_tree_packet ap;
        memset(&ap, 0, sizeof ap);
        ap.magic = S2A_COOP_ASTREE_MAGIC;
        ap.version = (uint8_t)S2A_COOP_VERSION;
        ap.origin = (uint8_t)g_my_id;
        ap.seq = ++g_astree_seq;
        ap.session = g_session;
        ap.echo = local_echo();
        ap.t = g_astree_local;
        uint8_t abuf[S2A_COOP_ASTREE_WIRE];
        size_t an = s2a_coop_astree_build(&g_key, &ap, abuf);
        if (an) send_built(abuf, an);
        host_broadcast_astree(&ap);
    }
    if (g_host_mode) {
        host_send_events();
    } else if (peer_confirmed()) {
        s2a_coop_event_packet ep;
        if (s2a_coop_event_prepare(&g_ev_link, &ep, g_session, local_echo(), mono_ns())) {
            uint8_t ebuf[S2A_COOP_EVENT_WIRE];
            size_t en = s2a_coop_event_build(&g_key, &ep, ebuf);
            if (en) send_built(ebuf, en);
        }
    }
    {
        s2a_coop_enemy_packet ep;
        memset(&ep, 0, sizeof ep);
        ep.magic = S2A_COOP_ENEMY_MAGIC;
        ep.version = (uint8_t)S2A_COOP_VERSION;
        ep.count = (uint8_t)g_local_enemy_n;
        if (g_local_enemy_n) memcpy(ep.e, g_local_enemies, sizeof ep.e[0] * (size_t)g_local_enemy_n);
        if (g_sp_n > 0) {
            for (int i = 0; i < S2A_COOP_ENEMY_SPAWN_NAMES; i++)
                ep.names[i] = g_sp_names[(g_sp_turn + i) % g_sp_n];
            g_sp_turn = (g_sp_turn + S2A_COOP_ENEMY_SPAWN_NAMES) % g_sp_n;
        }
        ep.generation = g_enemy_world.generation;
        ep.seq = ++g_enemy_eseq;
        ep.hour = -1.0f;
        ep.session = g_session;
        ep.echo = local_echo();
        if (g_host_mode) host_send_enemies(&ep);
        else send_enemy_to(&ep, &g_peer);
        if (peer_confirmed() && g_enemy_said < 2) {
            g_enemy_said++;
            LOG("coop 敌人：本机 SWCE count=%u seq=%u", ep.count, ep.seq);
        }
    }
    {
        s2a_coop_obj_packet op;
        memset(&op, 0, sizeof op);
        op.magic = S2A_COOP_OBJ_MAGIC;
        op.version = (uint8_t)S2A_COOP_VERSION;
        op.count = (uint8_t)g_local_obj_n;
        op.seq = ++g_obj_seq;
        op.session = g_session;
        op.echo = local_echo();
        if (g_local_obj_n) memcpy(op.o, g_local_objs, sizeof op.o[0] * (size_t)g_local_obj_n);
        uint8_t obuf[S2A_COOP_OBJ_WIRE];
        size_t bn = s2a_coop_obj_pack(&op, obuf, S2A_COOP_OBJ_BODY_SIZE);
        if (bn == S2A_COOP_OBJ_BODY_SIZE) {
            uint64_t tag = s2a_coop_siphash24(g_key.k0, g_key.k1, obuf, bn);
            memcpy(obuf + bn, &tag, 8);
            send_built(obuf, bn + 8);
            host_broadcast_obj(&op);
            if (g_obj_said < 2) { g_obj_said++; LOG("coop 对象：发送 SWCB count=%u seq=%u", op.count, op.seq); }
        }
    }
    static int sent;
    if (++sent <= 3) LOG("coop：发送 state seq=%u pos=(%.2f, %.2f, %.2f)", st.seq, pos[0], pos[1], pos[2]);
    if (sent % 120 == 0) LOG("coop：已发送 state %d 个（序号/会话不打印）", sent);
}

static void send_name(void) {
    s2a_coop_name nm;
    memset(&nm, 0, sizeof nm);
    nm.count = 1;
    nm.session = g_session;
    nm.echo = local_echo();
    // 房规只由房主声明（参考 send_names）：低字节 = 复活模式 + 1，高字节 = COOP_HOST_OPT2_*；全 0 = 未声明。
    // 访客按收到的高字节办事（s2a_coop_net_host_revive_hi → s2a_coop_pvp_host_rules），不用本机配置覆盖房主。
    if (g_host_mode) {
        s2a_coop_config cfg;
        s2a_coop_config_get(NULL, &cfg, NULL, 0);
        nm.revive = (uint16_t)((cfg.revive + 1) |
                               ((unsigned)s2a_coop_pvp_host_opts(cfg.pvp, cfg.story, cfg.liveworld, cfg.lwhits) << 8));
        nm.respawn = (uint8_t)(cfg.respawn + 1);
        nm.enemy_hp = (uint16_t)(cfg.enemy_hp + 1);   // 参考 send_names：存的是「+1」，0 表示未声明
        nm.share_opts = s2a_coop_pvp_host_share_opts(cfg.prog, cfg.inv, cfg.rupees, cfg.hostsave);
    }
    struct timespec ts;
    if (!clock_gettime(CLOCK_MONOTONIC, &ts)) nm.t_ns = (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
    nm.e[0].pid = (uint8_t)g_my_id;
    nm.e[0].tint = 0;
    if (g_host_mode && g_roster_ready) {
        for (int i = 0; i < S2A_COOP_ROSTER_MAX && nm.count < S2A_COOP_MAX_PLAYERS; i++) {
            const s2a_coop_roster_player *r = &g_roster.p[i];
            if (!r->used || !r->id) continue;
            s2a_coop_name_entry *entry = &nm.e[nm.count++];
            entry->pid = r->id;
            memcpy(entry->name, r->name, sizeof entry->name);
        }
    }
    memcpy(nm.e[0].name, g_name, sizeof nm.e[0].name);
    nm.e[0].name[sizeof nm.e[0].name - 1] = 0;
    if (g_host_mode && !g_peer_session_known) return;
    uint8_t buf[S2A_COOP_NAME_SIZE + S2A_COOP_TAG_SIZE];
    size_t n = s2a_coop_build_name(&g_key, &nm, buf);
    sendto(g_fd, buf, n, 0, (struct sockaddr *)&g_peer, sizeof g_peer);
    if (g_host_mode) {
        for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++) {
            const s2a_coop_host_peer *p = &g_host_sm.peers[i];
            if (!p->used || !p->id || !p->session || same_peer_addr(&g_peer, p)) continue;
            s2a_coop_name c = nm;
            c.echo = p->session;
            uint8_t b2[S2A_COOP_NAME_SIZE + S2A_COOP_TAG_SIZE];
            size_t n2 = s2a_coop_build_name(&g_key, &c, b2);
            struct sockaddr_in to = peer_addr_of(p);
            if (n2) send_built_to(b2, n2, &to);
        }
    }
    dump_packet("发", buf, n);
}

static uint64_t mono_ns(void) {
    struct timespec ts;
    return clock_gettime(CLOCK_MONOTONIC, &ts) ? 0 : (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static void put32le(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static void put64le(uint8_t *p, uint64_t v) { for (int i = 0; i < 8; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static void send_challenge_to(const struct sockaddr_in *to, uint64_t guest_session, uint64_t cookie) {
    uint8_t b[S2A_COOP_CHALLENGE_SIZE + S2A_COOP_TAG_SIZE];
    memset(b, 0, sizeof b);
    put32le(b, S2A_COOP_MAGIC_EVENT);
    b[4] = (uint8_t)S2A_COOP_VERSION;
    put64le(b + 8, guest_session);
    put64le(b + 16, cookie);
    uint64_t tag = s2a_coop_siphash24(g_key.k0, g_key.k1, b, S2A_COOP_CHALLENGE_SIZE);
    memcpy(b + S2A_COOP_CHALLENGE_SIZE, &tag, 8);
    if (sendto(g_fd, b, sizeof b, 0, (const struct sockaddr *)to, sizeof *to) < 0 && ++g_tx_fail <= 3)
        LOG("coop：challenge sendto 失败（errno=%d）", errno);
}

// 把一条传输事件保存到应用接收队列或最新快照。返回 0 表示目标队列已满，
// 调用方必须保留这条事件的传输序号，等应用取出空间后由可靠链重发。
static int store_event(const s2a_coop_event_item *item, int origin) {
    uint16_t et = item->type & 0xff;
    if (et == S2A_COOP_EV_AREAFX && item->len == sizeof(s2a_coop_area_fx)) {
        s2a_coop_area_fx e;
        memcpy(&e, item->data, sizeof e);
        if (s2a_coop_areafx_ok(&e)) {
            if (g_areafx_n >= (int)(sizeof g_areafx_q / sizeof g_areafx_q[0])) return 0;
            g_areafx_q[g_areafx_n++] = e;
            if (g_ev_said++ < 20)
                LOG("coop：收到 AREAFX 来源=%d kind=%u flags=%u dmg=%d pos=(%.2f,%.2f,%.2f)", origin, e.kind,
                    e.flags, e.damage, e.pos[0], e.pos[1], e.pos[2]);
        }
    } else if (et == S2A_COOP_EV_DISH && item->len == S2A_COOP_DISH_OFFER_SIZE) {
        s2a_coop_dish_offer d;
        if (s2a_coop_dish_offer_decode(item->data, item->len, &d)) {
            if (g_dish_offer_n >= (int)(sizeof g_dish_offer_q / sizeof g_dish_offer_q[0])) return 0;
            g_dish_offer_q[g_dish_offer_n++] = d;
            if (g_ev_said++ < 20)
                LOG("coop 赠送料理：收到 %s id=%llu 来源=%d 收方=%u area=%08x", d.dish.name,
                    (unsigned long long)d.id, origin, d.to_pid, d.area);
        }
    } else if (et == S2A_COOP_EV_DISH_RESULT && item->len == S2A_COOP_DISH_RESULT_SIZE) {
        s2a_coop_dish_result r;
        if (s2a_coop_dish_result_decode(item->data, item->len, &r)) {
            if (g_dish_result_n >= (int)(sizeof g_dish_result_q / sizeof g_dish_result_q[0])) return 0;
            g_dish_result_q[g_dish_result_n++] = r;
            if (g_ev_said++ < 20)
                LOG("coop 赠送料理结果：id=%llu 收下了=%u 来源=%d", (unsigned long long)r.id, r.accepted, origin);
        }
    } else if (et == S2A_COOP_EV_SHAREDINV && item->len == S2A_COOP_SHAREDINV_SIZE) {
        s2a_coop_sharedinv e;
        if (s2a_coop_sharedinv_decode(item->data, item->len, &e)) {
            if (g_sinv_n >= (int)(sizeof g_sinv_q / sizeof g_sinv_q[0])) return 0;
            g_sinv_q[g_sinv_n++] = e;
            g_remote_sinv = e;
            g_have_sinv = 1;
            g_sinv_rx_ns = mono_ns();
            if (g_sinv_said++ < 10)
                LOG("coop 共享背包：kind=%u delta=%d val2=%d name=%s orb=%d", e.kind, e.delta, e.val2,
                    e.name[0] ? e.name : "-", e.orb_delta);
        }
    } else if (et == S2A_COOP_EV_SHAREDINV_DISH && item->len == S2A_COOP_SHAREDINV_DISH_SIZE) {
        s2a_coop_shared_dish d;
        if (s2a_coop_shared_dish_decode(item->data, item->len, &d)) {
            g_remote_dish = d;
            g_have_dish = 1;
            g_dish_rx_ns = mono_ns();
            if (g_dish_said++ < 10)
                LOG("coop 共享料理：%s kind=%u count=%u hearts=%d level=%.0f", d.dish.name, d.kind, d.count,
                    d.dish.hearts, d.dish.level);
        }
    } else if (et == S2A_COOP_EV_VITALS && item->len == S2A_COOP_VITALS_SIZE) {
        s2a_coop_vitals v;
        if (s2a_coop_vitals_decode(item->data, item->len, &v)) {
            int changed = !g_have_vitals || v.life != g_remote_vitals.life || v.life_max != g_remote_vitals.life_max ||
                          v.stamina_max != g_remote_vitals.stamina_max || abs((int)v.stamina - (int)g_remote_vitals.stamina) >= 20;
            g_remote_vitals = v;
            g_have_vitals = 1;
            g_vitals_rx_ns = mono_ns();
            if (g_vitals_said < 3 || changed) {
                g_vitals_said++;
                LOG("coop 生命：对端 %d/%d 四分之一心，体力 %u/%u（seq %u）", v.life, v.life_max, v.stamina,
                    v.stamina_max, v.seq);
            }
        }
    } else if (et == S2A_COOP_EV_GONE && item->len == S2A_COOP_GONE_SIZE) {
        s2a_coop_gone e;
        if (s2a_coop_gone_decode(item->data, item->len, &e)) {
            int dup = 0;
            for (int k = 0; k < g_gone_n; k++)
                if (!strcmp(g_gone_q[k].flag, e.flag)) dup = 1;
            if (!dup) {
                if (g_gone_n >= (int)(sizeof g_gone_q / sizeof g_gone_q[0])) return 0;
                g_gone_q[g_gone_n++] = e;
            }
            if (g_gone_said++ < 20) LOG("coop：收到 GONE %s", e.flag);
        }
    } else if (et == S2A_COOP_EV_ENEMY_WEAPON && item->len == S2A_COOP_ENEMY_WEAPON_SIZE) {
        s2a_coop_enemy_weapon e;
        if (s2a_coop_enemy_weapon_decode(item->data, item->len, &e)) {
            if (g_ew_n >= (int)(sizeof g_ew_q / sizeof g_ew_q[0])) return 0;
            g_ew_q[g_ew_n++] = e;
            if (g_ew_said++ < 20)
                LOG("coop：收到 ENEMY_WEAPON hash=%#x slot=%u name=%s taken=%#x", e.hash, e.slot,
                    e.name[0] ? e.name : "-", e.taken);
        }
    } else if (et == S2A_COOP_EV_ENEMY_WEAPON_REST && item->len == S2A_COOP_ENEMY_WEAPON_REST_SIZE) {
        s2a_coop_enemy_weapon_rest e;
        if (s2a_coop_enemy_weapon_rest_decode(item->data, item->len, &e)) {
            if (g_ewr_n >= (int)(sizeof g_ewr_q / sizeof g_ewr_q[0])) return 0;
            g_ewr_q[g_ewr_n++] = e;
            if (g_ewr_said++ < 20)
                LOG("coop：收到 ENEMY_WEAPON_REST hash=%#x held=%u name=%s pos=(%.2f,%.2f,%.2f)", e.hash,
                    e.held, e.name, e.pos[0], e.pos[1], e.pos[2]);
        }
    } else if (s2a_coop_progev_check(et, item->data, item->len)) {
        if (g_progev_n >= (int)(sizeof g_progev_q / sizeof g_progev_q[0])) return 0;
        g_progev_q[g_progev_n++] = *item;
        if (g_progev_said++ < 20) LOG("coop：收到进度事件 type=%u 来源=%d len=%u", et, origin, item->len);
    } else if (s2a_coop_obj_events_check(et, item->data, item->len)) {
        if (g_obj_ev_n >= (int)(sizeof g_obj_ev_q / sizeof g_obj_ev_q[0])) return 0;
        g_obj_ev_q[g_obj_ev_n++] = *item;
        if (g_obj_ev_said++ < 20) LOG("coop：收到物体事件 type=%u 来源=%d len=%u", et, origin, item->len);
    } else if (s2a_coop_misc_events_check(et, item->data, item->len)) {
        if (g_misc_ev_n >= (int)(sizeof g_misc_ev_q / sizeof g_misc_ev_q[0])) return 0;
        g_misc_ev_q[g_misc_ev_n++] = *item;
        if (g_misc_ev_said++ < 20) LOG("coop：收到杂项事件 type=%u 来源=%d len=%u", et, origin, item->len);
    } else if (et == S2A_COOP_EV_ARROW_FLY && item->len == sizeof(s2a_coop_arrow_fly)) {
        s2a_coop_arrow_fly e;
        memcpy(&e, item->data, sizeof e);
        if (s2a_coop_arrow_fly_ok(&e)) {
            if (g_arrowfly_n >= (int)(sizeof g_arrowfly_q / sizeof g_arrowfly_q[0])) return 0;
            g_arrowfly_q[g_arrowfly_n++] = e;
            if (g_arrowfly_said++ < 20)
                LOG("coop：收到 ARROW_FLY 来源=%d flags=%u kind=%u id=%#x pos=(%.2f,%.2f,%.2f)", origin,
                    e.flags, e.kind, e.id, e.pos[0], e.pos[1], e.pos[2]);
        }
    } else if (g_ev_said++ < 20) {
        LOG("coop：事件未接 type=%u 来源=%d id=%u len=%u（按传输 ACK）", et, origin, item->id, item->len);
    }
    return 1;
}

// 只对每条链的首个未确认事件做补发。房主和已入队的访客不再重复处理它，
// 其余访客各自有空间时再补发。席位离开时清掉对应的位，不把旧事件发给新会话。
static int relay_event(int src, const s2a_coop_event_item *item, uint32_t targets) {
    for (int id = 1; id < S2A_COOP_HOST_MAX_PLAYERS; id++) {
        if ((targets & (1u << id)) && s2a_coop_event_push(&g_ev_fwd[id], item->type, item->data, item->len))
            targets &= ~(1u << id);
    }
    g_ev_relay[src].remaining = targets;
    if (!targets) {
        g_ev_relay[src].item.id = 0;
        return 1;
    }
    if (!g_ev_relay[src].item.id) g_ev_relay[src].item = *item;
    return 0;
}

static int accept_event(const s2a_coop_event_item *wire, void *ctx) {
    int src = *(int *)ctx;
    if (g_host_mode && g_ev_relay[src].item.id)
        return relay_event(src, &g_ev_relay[src].item, g_ev_relay[src].remaining);

    uint16_t et = wire->type & 0xff;
    int high = wire->type >> 8;
    int origin = g_host_mode ? src : high;
    if (origin >= S2A_COOP_ROSTER_MAX || origin == g_my_id) return 1;
    s2a_coop_event_item item = *wire;
    item.type = (uint16_t)((origin << 8) | et);
    if (is_dish_event(et)) {
        // SW129 定向事件的高字节上行是目标，下行是来源。无效交易确认后跳过，避免卡住后续事件。
        int target = dish_target(et, wire->data, wire->len, origin, item.data);
        if (target < 0 || (g_host_mode ? high != target : target != g_my_id)) return 1;
        if (g_host_mode && target) return relay_event(src, &item, 1u << target);
        return store_event(&item, origin);
    }
    if (g_host_mode && high && high != src) return 1;
    if (!store_event(&item, origin)) return 0;
    if (!g_host_mode) return 1;
    return relay_event(src, &item, host_players_mask() & ~1u & ~(1u << src));
}

static void clear_room_view(void) {
    g_host_revive_hi = g_host_share_opts = 0;
    g_host_enemy_hp = g_host_revive_mode = -1;
    g_roster_ready = g_have_remote = 0;
    g_guest_players = 0;
    memset(&g_roster, 0, sizeof g_roster);
    memset(g_remotes, 0, sizeof g_remotes);
    g_remote_area = 0;
    // 换主后的首个 SWCO 和新世界的首个 SWCE / SWCB 可能不在同一帧。
    reset_enemies(0);
    g_have_objs = g_have_sinv = g_have_dish = g_have_vitals = 0;
    g_astree_have_remote = 0;
    g_aim_tree_session = g_aim_state_session = 0;
    g_remote_hour = -1.0f;
    g_objs_rx_ns = g_hour_rx_ns = g_astree_rx_ns = 0;
    memset(&g_remote_objs, 0, sizeof g_remote_objs);
    memset(g_remote_obj_at, 0, sizeof g_remote_obj_at);
    g_dish_offer_n = g_dish_result_n = 0;
    g_progev_n = g_obj_ev_n = g_misc_ev_n = g_sinv_n = 0;
    g_areafx_n = g_arrowfly_n = g_gone_n = g_ew_n = g_ewr_n = 0;
    s2a_coop_event_link_reset(&g_ev_link);
}

static void forget_remote(uint8_t id) {
    memset(&g_remotes[id], 0, sizeof g_remotes[id]);
    if (g_roster_ready) s2a_coop_roster_leave(&g_roster, id);
}

// SWCO 的序号属于原玩家。重复或迟到的包不能刷新位置年龄，也不能续期或再次中继。
static int state_newer(uint8_t id, const s2a_coop_state *st) {
    const coop_remote_slot *r = &g_remotes[id];
    return r->session != st->session || (int32_t)(st->seq - r->seq) > 0;
}

// 房主收包时访客可能还不知道自己的编号。按已确认的会话查序号，先于 host_rx_state
// 更新活跃时间和本帧的超时回收，不能用访客自报的 origin 选席位。
static int guest_state_newer(const s2a_coop_state *st) {
    for (uint8_t id = 1; id < S2A_COOP_ROSTER_MAX; id++)
        if (!state_newer(id, st)) return 0;
    return 1;
}

// 同一端点重开房后，上一局延迟到达的房主包仍会回显本机会话。参考 adopt_session，
// 只在首次见到新房主时记录一次，重新握手可沿用当前房主，退出联机后释放历史。
static int accept_host_state(const s2a_coop_state *st) {
    if (st->your_id >= S2A_COOP_ROSTER_MAX || !state_newer(0, st)) return 0;
    if (!g_my_id && !st->your_id) return 0;
    if (!g_host_visits || g_host_visits->session != st->session) {
        for (host_visit *v = g_host_visits; v; v = v->previous)
            if (v->session == st->session) return 0;
        host_visit *v = malloc(sizeof *v);
        if (!v) {
            LOG("coop：无法记录房主会话，保留当前名册");
            return 0;
        }
        *v = (host_visit){.session = st->session, .previous = g_host_visits};
        g_host_visits = v;
        if (g_have_host) {
            clear_room_view();
            s2a_coop_chunk_rx_reset(&g_chunk_rx);
        }
    }
    g_host_session = st->session;
    // 未编号访客收到有效分配才消耗一次性挑战，丢包期间仍可重发。带初始编号的链路逐包保留 cookie。
    if (!g_my_id) g_cookie = 0;
    if (st->your_id) g_my_id = (int)st->your_id;
    if (st->players & 1u) g_guest_players = (uint8_t)st->players;
    // 中继包只携带房主会话。房主撤下席位时先清空名字和序号，不能等下一人覆盖位置。
    for (int id = 1; id < S2A_COOP_ROSTER_MAX; ++id)
        if (g_remotes[id].used && (id == g_my_id || (g_guest_players && !(g_guest_players & (1u << id)))))
            forget_remote((uint8_t)id);
    return 1;
}

static void recv_state(void) {
    enum { RECV_PACKETS_PER_CALL = 64 };
    const uint64_t budget_ns = 2000000;   // 每轮接收最多 64 包 / 2 ms，余下的留给下一帧
    uint64_t start = mono_ns();
    for (int got = 0; got < RECV_PACKETS_PER_CALL; got++) {
        if (got && (got & 7) == 0 && mono_ns() - start >= budget_ns) break;
        uint8_t buf[S2A_COOP_STATE_SIZE + 64];
        struct sockaddr_in from;
        socklen_t fromlen = sizeof from;
        memset(&from, 0, sizeof from);
        ssize_t n = recvfrom(g_fd, buf, sizeof buf, MSG_DONTWAIT, (struct sockaddr *)&from, &fromlen);
        if (n <= 0) break;
        const uint8_t *msg = buf;
        size_t mn = (size_t)n;
        uint8_t chunked[S2A_COOP_CHUNK_MAX + S2A_COOP_CHUNK_TAG];
        int was_chunk = (size_t)n >= S2A_COOP_CHUNK_HDR + S2A_COOP_CHUNK_TAG && buf[0] == 'S' && buf[1] == 'W' &&
                        buf[2] == 'C' && buf[3] == 'K';
        s2a_coop_mtu_rx(&g_mtu, (int)n, was_chunk, mono_ns());
        if (was_chunk) {
            size_t blen = 0;
            int cr = s2a_coop_chunk_feed(&g_chunk_rx, &g_key, buf, (size_t)n, from.sin_addr.s_addr, from.sin_port,
                                         mono_ns(), chunked, &blen);
            if (cr != 2) continue;
            uint64_t tag = s2a_coop_siphash24(g_key.k0, g_key.k1, chunked, blen);
            for (int i = 0; i < 8; i++) chunked[blen + (size_t)i] = (uint8_t)(tag >> (8 * i));
            msg = chunked;
            mn = blen + S2A_COOP_CHUNK_TAG;
        }
        dump_packet("收", msg, mn);
        if (mn == S2A_COOP_EVENT_WIRE) {
            s2a_coop_event_packet ep;
            s2a_coop_event_link *inl = NULL;
            int src = 0;
            if (s2a_coop_event_parse(&g_key, msg, mn, &ep)) {
                if (g_host_mode) {
                    uint8_t pid = 0;
                    if (s2a_coop_host_check_peer(&g_host_sm, from.sin_addr.s_addr, ntohs(from.sin_port), ep.session,
                                                 ep.echo, mono_ns(), &pid) &&
                        pid > 0 && pid < S2A_COOP_HOST_MAX_PLAYERS) {
                        if (g_ev_peer_session[pid] != ep.session) {
                            host_ev_reset(pid);
                            g_ev_peer_session[pid] = ep.session;
                        }
                        // 房主与每位访客共用一条双向可靠链。访客包里的 ACK
                        // 必须落到房主向该访客的 out 队列上，否则前 8 条会永久重发。
                        inl = &g_ev_fwd[pid];
                        src = pid;
                    }
                } else if (wire_session_ok(ep.session, ep.echo)) {
                    inl = &g_ev_link;
                }
            }
            if (inl) g_ev_rx_count += s2a_coop_event_receive(inl, &ep, mono_ns(), accept_event, &src);
            continue;
        }
        if (mn == S2A_COOP_ASTREE_WIRE) {
            s2a_coop_as_tree_packet ap;
            if (s2a_coop_astree_parse(&g_key, msg, mn, &ap)) {
                if (g_host_mode) {
                    uint8_t src;
                    if (!s2a_coop_host_check_peer(&g_host_sm, from.sin_addr.s_addr, ntohs(from.sin_port),
                                                  ap.session, ap.echo, mono_ns(), &src)) continue;
                    ap.origin = src;
                    host_relay_astree(&ap, &from);
                }
                // 主访客另存一份供房主本机播放，转发只在确认来源后做一次。
                if (wire_session_ok(ap.session, ap.echo)) {
                    uint64_t now = mono_ns();
                    if (!g_astree_have_remote || (int32_t)(ap.seq - g_astree_rseq) > 0 || now - g_astree_rx_ns > 1000000000ull) {
                        g_astree_remote = ap.t;
                        // 中继的树也带房主会话。仅记录本次播放的树能否与主替身配对，不改变收发规则。
                        g_aim_tree_session = same_from(&from, &g_peer) && (!ap.echo || ap.echo == g_session) &&
                            ap.origin == (g_host_mode ? g_peer_id : 0) ? ap.session : 0;
                        g_astree_rseq = ap.seq;
                        g_astree_rx_ns = now;
                        if (!g_astree_have_remote)
                            LOG("coop：收到 SWCA 动作树（origin=%u seq=%u flags=%u as0=%u）", ap.origin, ap.seq, ap.t.flags, ap.t.as[0]);
                        g_astree_have_remote = 1;
                    }
                }
            }
            continue;
        }
        if (mn == S2A_COOP_OBJ_WIRE && msg[0] == 'S' && msg[1] == 'W' && msg[2] == 'C' && msg[3] == 'B') {
            if (s2a_coop_tag_check(&g_key, msg, mn)) {
                s2a_coop_obj_packet op;
                if (s2a_coop_obj_parse(msg, mn - S2A_COOP_TAG_SIZE, (uint8_t)S2A_COOP_VERSION, &op)) {
                    int guest_ok = g_host_mode && host_accepts_world_from(&from, op.session, op.echo);
                    if (guest_ok) host_relay_obj(&op, &from);
                    if (!guest_ok && !wire_session_ok(op.session, op.echo)) continue;
                    remote_obj_merge(&op, mono_ns());
                    g_have_objs = 1;
                    g_objs_rx_ns = mono_ns();
                    g_obj_rx++;
                    if (g_obj_rx <= 3 || g_obj_rx % 60 == 0) {
                        if (op.count)
                            LOG("coop 对象：收到 SWCB count=%u seq=%u 首项 hash=%u gen=%u flags=%#x pid=%u pos=(%.1f,%.1f,%.1f)",
                                op.count, op.seq, op.o[0].hash, op.o[0].gen, op.o[0].flags, op.o[0].pid, op.o[0].pos[0],
                                op.o[0].pos[1], op.o[0].pos[2]);
                        else
                            LOG("coop 对象：收到 SWCB count=0 seq=%u", op.seq);
                    }
                }
            }
            continue;
        }
        if (mn == S2A_COOP_ENEMY_WIRE && msg[0] == 'S' && msg[1] == 'W' && msg[2] == 'C' && msg[3] == 'E') {
            if (s2a_coop_tag_check(&g_key, msg, mn)) {
                s2a_coop_enemy_packet ep;
                if (s2a_coop_enemy_parse(msg, mn - S2A_COOP_TAG_SIZE, (uint8_t)S2A_COOP_VERSION, &ep)) {
                    uint64_t now = mono_ns();
                    uint8_t src = 0;
                    if (g_host_mode) {
                        if (!s2a_coop_host_check_peer(&g_host_sm, from.sin_addr.s_addr, ntohs(from.sin_port),
                                                      ep.session, ep.echo, now, &src)) continue;
                    } else {
                        if (!g_have_host || !same_from(&from, &g_peer) || ep.session != g_host_session ||
                            (ep.echo && ep.echo != g_session)) continue;
                        // 只有房主可以推进世界代次。上行仍使用本房已确认的代次。
                        if (ep.generation != g_enemy_world.generation) {
                            if (g_have_enemies && (int16_t)(ep.generation - g_enemy_world.generation) <= 0) continue;
                            reset_enemies(ep.generation);
                        }
                    }
                    s2a_coop_enemy_bind(&g_enemy_world, src, ep.session);
                    int changed = s2a_coop_enemy_update(&g_enemy_world, src, g_remotes[src].area, &ep, now);
                    if (!changed) continue;
                    g_have_enemies = 1;
                    g_enemies_rx_ns = now;
                    g_enemy_rx++;
                    if ((changed & S2A_COOP_ENEMY_NEW_HEADER) && isfinite(ep.hour) && ep.hour >= 0.0f && ep.hour <= 24.0f) {
                        if (g_remote_hour < 0.0f || fabsf(ep.hour - g_remote_hour) > 0.05f)
                            LOG("coop 时间：对端小时 %.2f", ep.hour);
                        g_remote_hour = ep.hour;
                        g_hour_rx_ns = mono_ns();
                    }
                    if (g_enemy_rx <= 3 || g_enemy_rx % 60 == 0) {
                        if (ep.count) {
                            int pos_n = 0, fi = -1;
                            for (int i = 0; i < ep.count && i < S2A_COOP_ENEMY_MAX; i++) {
                                if (ep.e[i].hash && (ep.e[i].flags & S2A_COOP_ENEMY_POS)) {
                                    pos_n++;
                                    if (fi < 0) fi = i;
                                }
                            }
                            if (fi >= 0)
                                LOG("coop 敌人：收到 SWCE count=%u 带位置=%d 首项 hash=%u dmg=%u flags=%#x；首个位置项 hash=%u pos=(%.1f,%.1f,%.1f) as=%s",
                                    ep.count, pos_n, ep.e[0].hash, ep.e[0].damage, ep.e[0].flags, ep.e[fi].hash,
                                    ep.e[fi].pos[0], ep.e[fi].pos[1], ep.e[fi].pos[2], ep.e[fi].as[0] ? ep.e[fi].as : "-");
                            else
                                LOG("coop 敌人：收到 SWCE count=%u 带位置=0 首项 hash=%u dmg=%u flags=%#x gen=%u seq=%u",
                                    ep.count, ep.e[0].hash, ep.e[0].damage, ep.e[0].flags, ep.generation, ep.seq);
                        } else {
                            LOG("coop 敌人：收到 SWCE count=0 gen=%u seq=%u hour=%.1f", ep.generation, ep.seq, ep.hour);
                        }
                    }
                }
            }
            continue;
        }
        s2a_coop_packet pkt;
        s2a_coop_kind kind = s2a_coop_parse(&g_key, msg, mn, &pkt);
        if (kind == S2A_COOP_KIND_NONE) continue;
        if (kind == S2A_COOP_KIND_CHALLENGE) {
            if (g_host_mode || !same_from(&from, &g_peer) || pkt.challenge_session != g_session || !pkt.cookie) continue;
            if (peer_confirmed()) continue;   // 迟到的挑战不能改写已确认链路的 cookie。
            if (g_have_host) {
                clear_room_view();
                s2a_coop_chunk_rx_reset(&g_chunk_rx);
                g_have_host = 0;
                g_host_session = 0;
                g_my_id = 1;
            }
            g_challenge_ns = mono_ns();
            if (pkt.cookie != g_cookie) {
                g_cookie = pkt.cookie;
                LOG("coop：收到 host challenge（cookie 已更新）");
            }
            continue;   // challenge 的 session 字段是 guest 自己，不当作 host session
        }
        if (kind == S2A_COOP_KIND_NAME) {
            uint8_t sender = 0;
            if (g_host_mode) {
                if (!s2a_coop_host_check_peer(&g_host_sm, from.sin_addr.s_addr, ntohs(from.sin_port),
                                              pkt.name.session, pkt.name.echo, mono_ns(), &sender)) continue;
            } else {
                if (!g_have_host || pkt.name.session != g_host_session || !same_from(&from, &g_peer) ||
                    (pkt.name.echo && pkt.name.echo != g_session)) continue;
            }
            // 房主的 SWCN 描述整个名册。按发件人单调时间去重，席位复用后不补回旧名。
            coop_remote_slot *source = &g_remotes[sender];
            if (source->name_ns && pkt.name.t_ns <= source->name_ns) continue;
            source->name_ns = pkt.name.t_ns;
            if (!g_host_mode) {
                uint8_t rv = (uint8_t)(pkt.name.revive >> 8);
                g_host_revive_hi = (rv & S2A_COOP_HOST_OPT2_KNOWN) ? rv : 0;
                g_host_share_opts = pkt.name.share_opts;
                g_host_enemy_hp = (int)pkt.name.enemy_hp - 1;
                unsigned rl = pkt.name.revive & 0xffu;
                g_host_revive_mode = rl && rl <= 4 ? (int)rl - 1 : -1;
            }
            for (int j = 0; j < pkt.name.count; j++) {
                const s2a_coop_name_entry *entry = &pkt.name.e[j];
                if (g_host_mode && entry->pid != sender) continue;
                for (int k = 0; k < S2A_COOP_ROSTER_MAX; k++) {
                    s2a_coop_roster_player *r = &g_roster.p[k];
                    if (r->used && r->id == entry->pid) memcpy(r->name, entry->name, sizeof r->name);
                }
            }
            if (g_names_rx++ < 3) {
                char list[128];
                size_t o = 0;
                for (uint8_t i = 0; i < pkt.name.count && i < S2A_COOP_MAX_PLAYERS && o + 16 < sizeof list; i++)
                    o += (size_t)snprintf(list + o, sizeof list - o, "%s%u", i ? " " : "", pkt.name.e[i].pid);
                LOG("coop：收到名册 count=%u pids=[%s]（第 %d 个，昵称不打印）", pkt.name.count, list, g_names_rx);
            } else if (g_names_rx % 30 == 0) {
                LOG("coop：收到名册 count=%u 首个 pid=%u（第 %d 个，昵称不打印）", pkt.name.count,
                    pkt.name.count ? pkt.name.e[0].pid : 0, g_names_rx);
            }
            continue;
        }
        if (kind != S2A_COOP_KIND_STATE) continue;
        const s2a_coop_state *st = &pkt.state;
        if (!st->session) continue;
        if (!g_host_mode && (!same_from(&from, &g_peer) || st->echo != g_session)) continue;
        int slot = -1;   // 远端玩家编号：0 = 房主，1..7 = 访客
        if (g_host_mode) {
            // 未编号的访客也用 origin=0，但不会声明房主分配的编号、房规和在线名单。
            if (!st->origin && (st->your_id || st->role || st->players)) continue;
            if (!guest_state_newer(st)) continue;
            s2a_coop_host_reply rep = s2a_coop_host_rx_state(&g_host_sm, from.sin_addr.s_addr, ntohs(from.sin_port),
                                                             st->session, st->echo, st->cookie, st->origin, mono_ns());
            if (rep.status == 1) {
                send_challenge_to(&from, st->session, rep.cookie);
                if (g_host_chal_said++ < 3) LOG("coop：开房：收到访客请求，已发 challenge");
                continue;
            }
            if (rep.status != 2) continue;
            slot = (int)rep.id;   // 房主按确认到的访客编号存
            if (rep.id < S2A_COOP_HOST_MAX_PLAYERS && g_ev_peer_session[rep.id] != st->session) {
                host_ev_reset(rep.id);
                g_ev_peer_session[rep.id] = st->session;
                s2a_coop_chunk_rx_reset(&g_chunk_rx);   // 换会话不沿用旧半包
            }
            if (!g_peer_session_known) {   // 主访客固定为第一个确认的会话（其余访客走广播/中继）
                g_peer = from;
                g_peer_session = st->session;
                g_peer_session_known = 1;
                g_peer_id = rep.id;
                LOG("coop：开房：访客已确认 id=%u（会话值不打印）", (unsigned)rep.id);
            }
            g_have_host = 1;
        } else if (st->origin == 0) {   // host 的 state：your_id 是分配给我们的 id
            if (!accept_host_state(st)) continue;
            if (!g_have_host) {
                g_have_host = 1;
                LOG("coop：host 已确认（your_id=%d，会话值不打印）", g_my_id);
            }
            slot = 0;
        } else if (peer_confirmed() && st->origin < S2A_COOP_ROSTER_MAX) {
            // 旧版中继未填写 your_id。只有房主本人的包能换主、改本机编号或更新在线位图。
            slot = (int)st->origin;
            if (st->session != g_host_session || slot == g_my_id ||
                (st->your_id && st->your_id != (uint32_t)g_my_id) ||
                (g_guest_players && !(g_guest_players & (1u << slot))) || !state_newer((uint8_t)slot, st)) continue;
        } else {
            continue;
        }
        if (slot < 0 || slot >= S2A_COOP_ROSTER_MAX) continue;
        coop_remote_slot *rs = &g_remotes[slot];
        if ((g_host_mode || !slot) && rs->used && rs->area && st->area && rs->area != st->area)
            s2a_coop_enemy_bind(&g_enemy_world, slot, 0);
        // 只留同一动作相邻两包的方位。按收包推进，渲染线程多次读一包不重复采样。
        rs->prev_aim_ns = 0;
        if (rs->used && rs->session == st->session && st->seq == rs->seq + 1u &&
            rs->area == st->area && (rs->flags & st->flags & S2A_COOP_FLAG_IN_WORLD) &&
            rs->anim_upper == st->anim_upper && rs->anim_upper_seq == st->anim_upper_seq &&
            rs->aim_flags == st->aim_flags && (rs->aim_flags & 5) == 5) {
            rs->prev_aim_yaw = rs->aim_yaw;
            rs->prev_aim_ns = rs->rx_ns;
        }
        if (rs->session != st->session) rs->name_ns = 0;
        rs->session = st->session;
        rs->seq = st->seq;
        rs->used = 1;
        rs->area = st->area;
        rs->flags = st->flags;
        memcpy(rs->pos, st->pos, sizeof rs->pos);
        rs->yaw = st->yaw;
        rs->anim = st->anim;
        rs->anim_seq = st->anim_seq;
        rs->anim_upper = st->anim_upper;
        rs->anim_upper_seq = st->anim_upper_seq;
        rs->face = st->face;
        rs->aim_pitch = st->aim_pitch;
        rs->aim_yaw = st->aim_yaw;
        rs->aim_flags = st->aim_flags;
        memset(&rs->equip, 0, sizeof rs->equip);
        memcpy(rs->equip.weapon, st->weapon, sizeof rs->equip.weapon);
        memcpy(rs->equip.gear, st->gear, sizeof rs->equip.gear);
        memcpy(rs->equip.armor, st->armor, sizeof rs->equip.armor);
        memcpy(rs->equip.held, st->held, sizeof rs->equip.held);
        rs->rx_ns = mono_ns();
        // 名册：每人一行，掉线由 s2a_coop_net_frame 的超时回收清掉。
        if (!g_roster_ready) {
            s2a_coop_roster_init(&g_roster, g_host_mode ? g_session : g_host_session);
            g_roster_ready = 1;
        }
        if (!s2a_coop_roster_update(&g_roster, (uint8_t)slot, st->session, st->area, st->pos,
                                    (st->flags & S2A_COOP_FLAG_IN_WORLD) != 0, 0, rs->rx_ns)) {
            s2a_coop_roster_leave(&g_roster, (uint8_t)slot);
            s2a_coop_roster_join(&g_roster, (uint8_t)slot, st->session, "", rs->rx_ns);
            s2a_coop_roster_update(&g_roster, (uint8_t)slot, st->session, st->area, st->pos,
                               (st->flags & S2A_COOP_FLAG_IN_WORLD) != 0, 0, rs->rx_ns);
        }
        for (int i = 0; i < S2A_COOP_ROSTER_MAX; ++i)
            if (g_roster.p[i].used && g_roster.p[i].id == slot) {
                g_roster.p[i].anim = st->anim;
                break;
            }
        if (st->weather != g_remote_weather || st->moon_day != g_remote_moon || st->bloodmoon != g_remote_bloodmoon) {
            g_remote_weather = st->weather;
            g_remote_moon = st->moon_day;
            g_remote_bloodmoon = st->bloodmoon;
            if (g_weather_said++ < 10 || g_weather_said % 60 == 0)
                LOG("coop 天气：对端 weather=%u 月相=%u 血月=%u", st->weather, st->moon_day, st->bloodmoon);
        }
        g_rx++;
        if (g_host_mode) host_relay_state((uint8_t)slot, st, &from);   // 访客之间互看：房主转发这位访客的 state
        if (g_rx <= 3)
            LOG("coop：收到 state 来源=%d your_id=%u role=%u players=%#x", slot, st->your_id, st->role, st->players);
        if (!(g_host_mode ? slot == (int)g_peer_id : slot == 0)) continue;   // 以下只更新主替身镜像
        if (st->area != g_remote_area) LOG("coop：对端 area 0x%08x（本机 0x%08x）", st->area, g_local_area);
        g_remote_area = st->area;
        memcpy(g_remote, st->pos, sizeof g_remote); g_remote_yaw = st->yaw; g_have_remote = 1;
        g_remote_anim = st->anim; g_remote_anim_seq = st->anim_seq;
        g_remote_upper = st->anim_upper; g_remote_upper_seq = st->anim_upper_seq;
        g_remote_face = st->face;
        g_remote_flags = st->flags;
        memcpy(&g_remote_equip, &rs->equip, sizeof g_remote_equip);
        g_rx_ns = rs->rx_ns;
        g_aim_state_session = rs->session;
        s2a_mod_set_remote(st->pos);
        if (g_rx <= 3 || g_rx % 60 == 0)
            LOG("coop：收到对端 seq=%u pos=(%.2f, %.2f, %.2f) yaw=%.1f（第 %d 个）",
                st->seq, st->pos[0], st->pos[1], st->pos[2], st->yaw, g_rx);
    }
}

// 对端 state 的新鲜度（毫秒）；没收到过 = -1。
int s2a_coop_net_remote_age_ms(void) {
    if (!g_have_remote || !g_rx_ns) return -1;
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) return 0;
    uint64_t now = (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
    return now > g_rx_ns ? (int)((now - g_rx_ns) / 1000000ull) : 0;
}

// P3：本机上半身瞄准（pitch −90..90、yaw 相对躯干 −127..127、flags 0 = 没瞄）；每帧由游戏适配器写。
void s2a_coop_net_set_aim(int pitch, int yaw, int flags) {
    g_aim_pitch = pitch < -90 ? -90 : pitch > 90 ? 90 : pitch;
    g_aim_yaw = yaw < -127 ? -127 : yaw > 127 ? 127 : yaw;
    g_aim_flags = flags & 0x0f;
}

// P2：最近一次收到的对端位置（三维）与朝向（度）；false = 还没收到过。
int s2a_coop_net_remote(float out[3], float *yaw) {
    if (!g_have_remote) return 0;
    memcpy(out, g_remote, sizeof g_remote);
    if (yaw) *yaw = g_remote_yaw;
    return 1;
}

// 多人：远端玩家数量 / 编号表 / 按编号取位置（0 = 房主，1..7 = 访客）。表由 recv_state 维护、frame 里超时回收。
int s2a_coop_net_remote_count(void) {
    int n = 0;
    for (int i = 0; i < S2A_COOP_ROSTER_MAX; i++)
        if (g_remotes[i].used) n++;
    return n;
}

int s2a_coop_net_remote_ids(uint8_t *ids, int cap) {
    int n = 0;
    if (!ids || cap <= 0) return 0;
    for (int i = 0; i < S2A_COOP_ROSTER_MAX && n < cap; i++)
        if (g_remotes[i].used) ids[n++] = (uint8_t)i;
    return n;
}

int s2a_coop_net_remote_of(uint8_t id, float pos[3], float *yaw, int *age_ms) {
    if (id >= S2A_COOP_ROSTER_MAX || !g_remotes[id].used) return 0;
    if (pos) memcpy(pos, g_remotes[id].pos, sizeof g_remotes[id].pos);
    if (yaw) *yaw = g_remotes[id].yaw;
    if (age_ms) {
        *age_ms = -1;
        struct timespec ts;
        if (!clock_gettime(CLOCK_MONOTONIC, &ts)) {
            uint64_t now = (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
            *age_ms = now > g_remotes[id].rx_ns ? (int)((now - g_remotes[id].rx_ns) / 1000000ull) : 0;
        }
    }
    return 1;
}

int s2a_coop_net_remote_equip_of(uint8_t id, s2a_coop_equip *out) {
    if (id >= S2A_COOP_ROSTER_MAX || !g_remotes[id].used || !out) return 0;
    *out = g_remotes[id].equip;
    return 1;
}

const s2a_coop_roster *s2a_coop_net_roster(void) { return g_roster_ready ? &g_roster : NULL; }

// 最近一次收到的对端动作 / 表情字段；0 = 还没收到过。
int s2a_coop_net_remote_anim(int *anim, int *anim_seq, int *anim_upper, int *anim_upper_seq, int *face) {
    if (!g_have_remote) return 0;
    if (anim) *anim = g_remote_anim;
    if (anim_seq) *anim_seq = g_remote_anim_seq;
    if (anim_upper) *anim_upper = g_remote_upper;
    if (anim_upper_seq) *anim_upper_seq = g_remote_upper_seq;
    if (face) *face = g_remote_face;
    return 1;
}

// 最近一次收到的对端装备（weapon / gear / armor / held）；false = 还没收到过。
int s2a_coop_net_remote_equip(s2a_coop_equip *out) {
    if (!g_have_remote || !out) return 0;
    *out = g_remote_equip;
    return 1;
}

// 本机运行时生成敌人的名字表（发送 SWCE 时每包轮换带 2 条，供对端按名字建副本）。
void s2a_coop_net_set_spawn_names(const s2a_coop_spawn_name *n, int count) {
    if (!n || count < 0) count = 0;
    if (count > 16) count = 16;
    if (count) memcpy(g_sp_names, n, sizeof g_sp_names[0] * (size_t)count);
    g_sp_n = count;
    if (g_sp_n && g_sp_turn >= g_sp_n) g_sp_turn = 0;
}

int s2a_coop_net_my_id(void) { return g_my_id; }
// 本机会话值（赠送料理等「按会话寻址」的包要用）。
uint64_t s2a_coop_net_session(void) { return g_session; }

// 本机已加载的敌人列表（hook 每 2 秒扫场景后写入；发送 state 时附在 SWCE 包里）。
void s2a_coop_net_set_enemies(const s2a_coop_enemy_entry *e, int n) {
    if (!e || n < 0) n = 0;
    if (n > S2A_COOP_ENEMY_MAX) n = S2A_COOP_ENEMY_MAX;
    if (n) memcpy(g_local_enemies, e, sizeof g_local_enemies[0] * (size_t)n);
    if (n < g_local_enemy_n) memset(g_local_enemies + n, 0, sizeof g_local_enemies[0] * (size_t)(g_local_enemy_n - n));
    g_local_enemy_n = n;
}

// 对端最近一次共享背包 / 共享料理事件；false = 还没收到。
int s2a_coop_net_remote_sharedinv(s2a_coop_sharedinv *out, int *age_ms) {
    if (!g_have_sinv) return 0;
    if (out) *out = g_remote_sinv;
    int age = -1;
    if (g_sinv_rx_ns) {
        uint64_t now = mono_ns();
        age = now > g_sinv_rx_ns ? (int)((now - g_sinv_rx_ns) / 1000000ull) : 0;
    }
    if (age_ms) *age_ms = age;
    return 1;
}
int s2a_coop_net_remote_shared_dish(s2a_coop_shared_dish *out, int *age_ms) {
    if (!g_have_dish) return 0;
    if (out) *out = g_remote_dish;
    int age = -1;
    if (g_dish_rx_ns) {
        uint64_t now = mono_ns();
        age = now > g_dish_rx_ns ? (int)((now - g_dish_rx_ns) / 1000000ull) : 0;
    }
    if (age_ms) *age_ms = age;
    return 1;
}

// 对端 state 里的天气/月相/血月标记；false = 还没收到 state。
int s2a_coop_net_remote_weather(uint8_t *weather, uint8_t *moon_day, uint8_t *bloodmoon, int *age_ms) {
    if (!g_have_remote) return 0;
    if (weather) *weather = g_remote_weather;
    if (moon_day) *moon_day = g_remote_moon;
    if (bloodmoon) *bloodmoon = g_remote_bloodmoon;
    if (age_ms) *age_ms = s2a_coop_net_remote_age_ms();
    return 1;
}

// 对端 SWCE 里发来的游戏内小时（0..24）；false = 还没收到。
int s2a_coop_net_remote_hour(float *hour, int *age_ms) {
    if (g_remote_hour < 0.0f) return 0;
    if (hour) *hour = g_remote_hour;
    int age = -1;
    if (g_hour_rx_ns) {
        uint64_t now = mono_ns();
        age = now > g_hour_rx_ns ? (int)((now - g_hour_rx_ns) / 1000000ull) : 0;
    }
    if (age_ms) *age_ms = age;
    return 1;
}

// 对端最近一次生命/体力事件（COOP_EV_VITALS）及年龄；false = 还没收到。
int s2a_coop_net_remote_vitals(s2a_coop_vitals *out, int *age_ms) {
    if (!g_have_vitals) return 0;
    if (out) *out = g_remote_vitals;
    int age = -1;
    if (g_vitals_rx_ns) {
        uint64_t now = mono_ns();
        age = now > g_vitals_rx_ns ? (int)((now - g_vitals_rx_ns) / 1000000ull) : 0;
    }
    if (age_ms) *age_ms = age;
    return 1;
}

// 本机拥有的共享物理对象列表（hook 扫场景后写入；发送 SWCB 时附带）。
void s2a_coop_net_set_objects(const s2a_coop_obj *o, int n) {
    if (!o || n < 0) n = 0;
    if (n > S2A_COOP_OBJ_MAX) n = S2A_COOP_OBJ_MAX;
    if (n) memcpy(g_local_objs, o, sizeof g_local_objs[0] * (size_t)n);
    if (n < g_local_obj_n) memset(g_local_objs + n, 0, sizeof g_local_objs[0] * (size_t)(g_local_obj_n - n));
    for (int i = 0; i < n; i++) g_local_objs[i].pid = (uint8_t)(g_my_id > 0 ? g_my_id : 0);
    g_local_obj_n = n;
}

// 对端最近一包 SWCB 里某个对象条目及年龄；false = 没收到或列表里没有。
static int age_ms_of(uint64_t at_ns) {
    if (!at_ns) return -1;
    uint64_t now = mono_ns();
    return now > at_ns ? (int)((now - at_ns) / 1000000ull) : 0;
}

int s2a_coop_net_remote_object(uint32_t hash, s2a_coop_obj *out, int *age_ms) {
    if (!g_have_objs || !hash) return 0;
    for (int i = 0; i < g_remote_objs.count && i < S2A_COOP_OBJ_MAX; i++) {
        if (g_remote_objs.o[i].hash != hash) continue;
        if (out) *out = g_remote_objs.o[i];
        if (age_ms) *age_ms = age_ms_of(g_remote_obj_at[i] ? g_remote_obj_at[i] : g_objs_rx_ns);
        return 1;
    }
    return 0;
}

// 最近一包 SWCB 的完整内容及年龄；false = 还没收到。
int s2a_coop_net_remote_objects(s2a_coop_obj_packet *out, int *age_ms) {
    if (!g_have_objs) return 0;
    if (out) *out = g_remote_objs;
    int age = -1;
    if (g_objs_rx_ns) {
        uint64_t now = mono_ns();
        age = now > g_objs_rx_ns ? (int)((now - g_objs_rx_ns) / 1000000ull) : 0;
    }
    if (age_ms) *age_ms = age;
    return 1;
}

static int remote_enemy(uint32_t hash, s2a_coop_enemy_entry *e, int *age_ms) {
    if (!g_have_enemies || !hash) return 0;
    const s2a_coop_enemy_record *r = s2a_coop_enemy_find(&g_enemy_world, hash);
    uint64_t at;
    if (!s2a_coop_enemy_view(r, g_my_id, mono_ns(), e, &at)) return 0;
    if (age_ms) *age_ms = age_ms_of(at);
    return 1;
}

// 年龄只取本条位置来源的采样时间。其他观察者的伤害或空包不能给位置续期。
int s2a_coop_net_remote_enemy_pos(uint32_t hash, float pos[3], float rot[4], int *age_ms, char *as, size_t cap) {
    s2a_coop_enemy_entry e;
    int age;
    if (!remote_enemy(hash, &e, &age) || !(e.flags & S2A_COOP_ENEMY_POS)) return 0;
    if (pos) memcpy(pos, e.pos, sizeof e.pos);
    if (rot) memcpy(rot, e.rot, sizeof e.rot);
    if (as && cap) snprintf(as, cap, "%s", e.as);
    if (age_ms) *age_ms = age;
    return 1;
}

int s2a_coop_net_remote_enemy_flags(uint32_t hash, uint32_t *flags, int *age_ms) {
    s2a_coop_enemy_entry e;
    if (!remote_enemy(hash, &e, age_ms)) return 0;
    if (flags) *flags = e.flags;
    return 1;
}

int s2a_coop_net_remote_enemy_damage(uint32_t hash, uint32_t *damage) {
    s2a_coop_enemy_entry e;
    if (!remote_enemy(hash, &e, NULL)) return 0;
    if (damage) *damage = e.damage;
    return 1;
}

int s2a_coop_net_remote_enemies(s2a_coop_enemy_packet *out, int *age_ms) {
    if (!g_have_enemies) return 0;
    if (out) {
        *out = (s2a_coop_enemy_packet){.generation = g_enemy_world.generation, .hour = g_remote_hour};
        enemy_page(out, g_my_id, mono_ns());
    }
    if (age_ms) *age_ms = age_ms_of(g_enemies_rx_ns);
    return 1;
}

int s2a_coop_net_remote_spawn_name(uint32_t id, char *name, size_t cap) {
    if (!id || !name || !cap) return 0;
    const s2a_coop_enemy_record *r = s2a_coop_enemy_find(&g_enemy_world, id);
    if (!r || !r->name.id || r->name_source == g_my_id || mono_ns() - r->name_at > S2A_COOP_REMOTE_TTL_NS) return 0;
    snprintf(name, cap, "%s", r->name.name);
    return 1;
}

// 取一条收到的箭矢飞行事件（目前只收房主 origin=0）；false = 队列空。
int s2a_coop_net_take_arrowfly(s2a_coop_arrow_fly *out) {
    if (g_arrowfly_n <= 0) return 0;
    if (out) *out = g_arrowfly_q[0];
    g_arrowfly_n--;
    if (g_arrowfly_n > 0) memmove(g_arrowfly_q, g_arrowfly_q + 1, sizeof g_arrowfly_q[0] * (size_t)g_arrowfly_n);
    return 1;
}

// 最近一次收到的对端 state.area（区域 CRC；0 = 没收到过）。
uint32_t s2a_coop_net_remote_area(void) { return g_remote_area; }

// 本机当前区域 CRC（hook 读游戏地图类型/名字算，参考 avatar.inc local_area）。
void s2a_coop_net_set_area(uint32_t area) {
    if (area == g_local_area) return;
    g_local_area = area;
    reset_enemies(g_enemy_world.generation);
}

// 本机与对端是否同区；任一方未知时按同区处理（兼容旧对端）。
int s2a_coop_net_same_area(void) {
    if (!g_local_area || !g_remote_area) return 1;
    return g_local_area == g_remote_area;
}

// 主替身只消费同一已确认来源的状态、装备与动作树。主访客刚改选时，旧镜像可能仍在。
int s2a_coop_net_remote_aim(int *pitch, int *yaw, int *flags) {
    *pitch = *yaw = *flags = 0;
    if (!peer_confirmed() || !g_have_remote || !g_astree_have_remote || !s2a_coop_net_same_area()) return 0;
    const coop_remote_slot *r = &g_remotes[g_host_mode ? g_peer_id : 0];
    if (!r->used || !r->session || r->session != (g_host_mode ? g_peer_session : g_host_session) ||
        r->session != g_aim_state_session || r->session != g_aim_tree_session || r->rx_ns != g_rx_ns ||
        !(r->flags & S2A_COOP_FLAG_IN_WORLD) || !(r->aim_flags & 1) || !(g_astree_remote.flags & S2A_COOP_ASTREE_VALID))
        return 0;
    // 20 Hz 下连续三次没更新就撤销，不能用新树给旧角度续期，反之亦然。
    uint64_t now = mono_ns();
    if (!now || now - r->rx_ns >= 150000000ull || now - g_astree_rx_ns >= 150000000ull) return 0;
    *pitch = r->aim_pitch;
    *yaw = r->aim_yaw;
    *flags = r->aim_flags;
    return 1;
}

// 与当前角共用主替身及树的归属检查。新包不能给上一包续期。
int s2a_coop_net_remote_prev_yaw(int *yaw) {
    int pitch, current, flags;
    *yaw = 0;
    if (!s2a_coop_net_remote_aim(&pitch, &current, &flags)) return 0;
    const coop_remote_slot *r = &g_remotes[g_host_mode ? g_peer_id : 0];
    if (!r->prev_aim_ns || mono_ns() - r->prev_aim_ns >= 150000000ull) return 0;
    *yaw = r->prev_aim_yaw;
    return 1;
}

// 本机要带在 state.flags 里的额外位（元素状态 LINK_FIRE/ICE/SHOCK 等；bit0 IN_WORLD 由世界位置决定）。
void s2a_coop_net_set_local_flags(uint32_t extra) { g_local_flags_extra = extra & ~S2A_COOP_FLAG_IN_WORLD; }

// 最近一次收到的对端 state flags（COOP_FLAG_IN_WORLD 等）；0 = 没收到过。
uint32_t s2a_coop_net_remote_flags(void) {
    return g_have_remote ? g_remote_flags : 0;
}

// 最近一次收到的对端动作树和它的年龄（毫秒）；false = 还没收到过。
int s2a_coop_net_remote_astree(s2a_coop_as_tree *out, int *age_ms) {
    if (!g_astree_have_remote) return 0;
    if (out) *out = g_astree_remote;
    int age = 0;
    if (g_astree_rx_ns) {
        struct timespec ts;
        if (!clock_gettime(CLOCK_MONOTONIC, &ts)) {
            uint64_t now = (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
            age = now > g_astree_rx_ns ? (int)((now - g_astree_rx_ns) / 1000000ull) : 0;
        }
    }
    if (age_ms) *age_ms = age;
    return 1;
}

// 最近一次收到的房主选项高字节（CoopNamePacket.revive >> 8）；0 = 还没收到。
uint8_t s2a_coop_net_host_revive_hi(void) { return g_host_revive_hi; }

// 房主声明的共享选项（share_opts）。返回 -1 = 还没收到声明、0 = 关、1 = 开；
// 参考行为：未声明时按关处理，宁可不同步也不误改玩家物品。
static int share_opt(int bit) {
    if (!(g_host_share_opts & S2A_COOP_SHARE_OPT_KNOWN)) return -1;
    return (g_host_share_opts & (unsigned)bit) ? 1 : 0;
}
int s2a_coop_net_share_prog(void) { return share_opt(S2A_COOP_SHARE_OPT_PROG); }
int s2a_coop_net_enemy_hp(void) { return g_host_enemy_hp; }
int s2a_coop_net_revive_mode(void) { return g_host_revive_mode; }
int s2a_coop_net_share_inv(void) { return share_opt(S2A_COOP_SHARE_OPT_INV); }
int s2a_coop_net_share_rupees(void) { return share_opt(S2A_COOP_SHARE_OPT_RUPEES); }
int s2a_coop_net_hostsave(void) { return share_opt(S2A_COOP_SHARE_OPT_HOSTSAVE); }

// 发一条可靠事件（进发送队列，由事件包重发直到对端 ACK）；false = 还没确认对端或队列满。
int s2a_coop_net_send_event(uint16_t type, const void *data, int len) {
    if (!g_have_host) return 0;
    uint16_t et = type & 0xff;
    if (is_dish_event(et)) {
        int target = dish_target(et, data, len, g_my_id, NULL);
        if (target < 0) return 0;
        if (g_host_mode) return s2a_coop_event_push(&g_ev_fwd[target], et, data, len);
        type = (uint16_t)((target << 8) | et);
    }
    if (!g_host_mode) return s2a_coop_event_push(&g_ev_link, type, data, len);

    // 本机广播没有可供中继补发的上行序号。同一帧线程先确认所有收方都有空位，
    // 否则整条留给调用方重试，避免返回成功却漏人、返回失败又重复入队。
    uint32_t targets = host_players_mask() & ~1u;
    for (int id = 1; id < S2A_COOP_HOST_MAX_PLAYERS; id++)
        if ((targets & (1u << id)) && g_ev_fwd[id].out_count >= (int)S2A_COOP_EVENT_QUEUE) return 0;
    for (int id = 1; id < S2A_COOP_HOST_MAX_PLAYERS; id++)
        if ((targets & (1u << id)) && !s2a_coop_event_push(&g_ev_fwd[id], type, data, len)) return 0;
    return targets != 0;
}

#ifdef S2A_UNIT_TEST
// 单测用：返回本机仍在等待 ACK 的可靠事件数。生产接口不暴露此读数。
int s2a_coop_net_pending_event_count(void) {
    if (g_host_mode) {
        int n = 0;
        for (int i = 0; i < S2A_COOP_HOST_MAX_PLAYERS; i++) {
            const s2a_coop_host_peer *p = &g_host_sm.peers[i];
            if (!p->used || !p->id || p->id >= S2A_COOP_HOST_MAX_PLAYERS) continue;
            n += g_ev_fwd[p->id].out_count;
        }
        return n;
    }
    return g_ev_link.out_count;
}
#endif

// B5 赠送料理：取一条收到的请求 / 结果；false = 队列空。
int s2a_coop_net_take_dish_offer(s2a_coop_dish_offer *out) {
    if (g_dish_offer_n <= 0) return 0;
    if (out) *out = g_dish_offer_q[0];
    g_dish_offer_n--;
    if (g_dish_offer_n > 0) memmove(g_dish_offer_q, g_dish_offer_q + 1, sizeof g_dish_offer_q[0] * (size_t)g_dish_offer_n);
    return 1;
}

int s2a_coop_net_take_dish_result(s2a_coop_dish_result *out) {
    if (g_dish_result_n <= 0) return 0;
    if (out) *out = g_dish_result_q[0];
    g_dish_result_n--;
    if (g_dish_result_n > 0)
        memmove(g_dish_result_q, g_dish_result_q + 1, sizeof g_dish_result_q[0] * (size_t)g_dish_result_n);
    return 1;
}

// 取一条收到的共享背包事件（COOP_EV_SHAREDINV 40）；false = 队列空。
int s2a_coop_net_take_sharedinv(s2a_coop_sharedinv *out) {
    if (g_sinv_n <= 0) return 0;
    if (out) *out = g_sinv_q[0];
    g_sinv_n--;
    if (g_sinv_n > 0) memmove(g_sinv_q, g_sinv_q + 1, sizeof g_sinv_q[0] * (size_t)g_sinv_n);
    return 1;
}

// 取一条收到的 GONE / ENEMY_WEAPON / ENEMY_WEAPON_REST 事件；false = 队列空。
int s2a_coop_net_take_gone(s2a_coop_gone *out) {
    if (g_gone_n <= 0) return 0;
    if (out) *out = g_gone_q[0];
    g_gone_n--;
    if (g_gone_n > 0) memmove(g_gone_q, g_gone_q + 1, sizeof g_gone_q[0] * (size_t)g_gone_n);
    return 1;
}

int s2a_coop_net_take_enemy_weapon(s2a_coop_enemy_weapon *out) {
    if (g_ew_n <= 0) return 0;
    if (out) *out = g_ew_q[0];
    g_ew_n--;
    if (g_ew_n > 0) memmove(g_ew_q, g_ew_q + 1, sizeof g_ew_q[0] * (size_t)g_ew_n);
    return 1;
}

int s2a_coop_net_take_enemy_weapon_rest(s2a_coop_enemy_weapon_rest *out) {
    if (g_ewr_n <= 0) return 0;
    if (out) *out = g_ewr_q[0];
    g_ewr_n--;
    if (g_ewr_n > 0) memmove(g_ewr_q, g_ewr_q + 1, sizeof g_ewr_q[0] * (size_t)g_ewr_n);
    return 1;
}

// 取一条收到的 W6 进度 / 机关事件（原样负载，调用方按 type 用 s2a_coop_progev_*_decode 解）；false = 队列空。
int s2a_coop_net_take_progev_from(uint8_t *from, uint16_t *type, uint8_t *out, size_t cap, int *len) {
    if (g_progev_n <= 0) return 0;
    s2a_coop_event_item *e = &g_progev_q[0];
    if (from) *from = (uint8_t)(e->type >> 8);
    if (type) *type = (uint16_t)(e->type & 0xff);
    if (len) *len = e->len;
    if (out && cap) {
        size_t n = e->len < cap ? e->len : cap;
        memcpy(out, e->data, n);
    }
    g_progev_n--;
    if (g_progev_n > 0) memmove(g_progev_q, g_progev_q + 1, sizeof g_progev_q[0] * (size_t)g_progev_n);
    return 1;
}
int s2a_coop_net_take_progev(uint16_t *type, uint8_t *out, size_t cap, int *len) {
    return s2a_coop_net_take_progev_from(NULL, type, out, cap, len);
}

// 取一条收到的 W3 物体事件（原样负载，调用方按 type 用 s2a_coop_obj_events_*_decode 解）；false = 队列空。
int s2a_coop_net_take_obj_event_from(uint8_t *from, uint16_t *type, uint8_t *out, size_t cap, int *len) {
    if (g_obj_ev_n <= 0) return 0;
    s2a_coop_event_item *e = &g_obj_ev_q[0];
    if (from) *from = (uint8_t)(e->type >> 8);
    if (type) *type = (uint16_t)(e->type & 0xff);
    if (len) *len = e->len;
    if (out && cap) {
        size_t n = e->len < cap ? e->len : cap;
        memcpy(out, e->data, n);
    }
    g_obj_ev_n--;
    if (g_obj_ev_n > 0) memmove(g_obj_ev_q, g_obj_ev_q + 1, sizeof g_obj_ev_q[0] * (size_t)g_obj_ev_n);
    return 1;
}
int s2a_coop_net_take_obj_event(uint16_t *type, uint8_t *out, size_t cap, int *len) {
    return s2a_coop_net_take_obj_event_from(NULL, type, out, cap, len);
}

// 取一条收到的 W5/W7/W8 杂项事件（原样负载，调用方按 type 用 s2a_coop_misc_events_*_decode 解）；false = 队列空。
int s2a_coop_net_take_misc_event_from(uint8_t *from, uint16_t *type, uint8_t *out, size_t cap, int *len) {
    if (g_misc_ev_n <= 0) return 0;
    s2a_coop_event_item *e = &g_misc_ev_q[0];
    if (from) *from = (uint8_t)(e->type >> 8);
    if (type) *type = (uint16_t)(e->type & 0xff);
    if (len) *len = e->len;
    if (out && cap) {
        size_t n = e->len < cap ? e->len : cap;
        memcpy(out, e->data, n);
    }
    g_misc_ev_n--;
    if (g_misc_ev_n > 0) memmove(g_misc_ev_q, g_misc_ev_q + 1, sizeof g_misc_ev_q[0] * (size_t)g_misc_ev_n);
    return 1;
}
int s2a_coop_net_take_misc_event(uint16_t *type, uint8_t *out, size_t cap, int *len) {
    return s2a_coop_net_take_misc_event_from(NULL, type, out, cap, len);
}

// 取一条收到的 AREAFX 事件（包括房主转发的其他访客事件）；false = 队列空。
int s2a_coop_net_take_areafx(s2a_coop_area_fx *out) {
    if (g_areafx_n <= 0) return 0;
    if (out) *out = g_areafx_q[0];
    g_areafx_n--;
    if (g_areafx_n > 0) memmove(g_areafx_q, g_areafx_q + 1, sizeof g_areafx_q[0] * (size_t)g_areafx_n);
    return 1;
}

// 开房模式 / 已确认访客 id（hook 用于给 REVIVE 等事件标发送席位；多访客扩展前只有 1 个）。
int s2a_coop_net_host_mode(void) { return g_host_mode; }
int s2a_coop_net_peer_id(void) { return (int)g_peer_id; }

int s2a_coop_net_status(s2a_coop_status *out) {
    if (!out) return 0;
    memset(out, 0, sizeof *out);
    out->enabled = g_init && g_fd >= 0;
    if (!out->enabled) return 0;
    out->host_mode = g_host_mode;
    out->area = g_local_area;
    out->remote_area = g_remote_area;
    out->same_area = s2a_coop_net_same_area();
    out->remote_age_ms = s2a_coop_net_remote_age_ms();
    if (g_host_mode) {
        out->host_running = 1;
        out->peer_count = s2a_coop_host_count(&g_host_sm);
        out->connected = out->peer_count > 0;
        out->players = out->connected ? out->peer_count + 1 : 0;
    } else {
        out->connected = g_have_host && g_remotes[0].used;
        out->players = out->connected ? 1 + s2a_coop_net_remote_count() : 0;
    }
    return 1;
}

// 起游戏线程之前调（host_main）：把 socket 绑定与 join-code 派生（1<<20 轮）放到游戏线程之外。
// 模块卸载：停网络（关 socket、清初始化态、清事件/世界队列），之后帧调用不再发包。
void s2a_coop_net_stop(void) {
    if (g_fd >= 0) {
        close(g_fd);
        g_fd = -1;
    }
    g_init = 0;
    clear_room_view();
    while (g_host_visits) {
        host_visit *v = g_host_visits;
        g_host_visits = v->previous;
        free(v);
    }
    g_sched_ready = 0;
    g_cookie = g_session = g_challenge_ns = 0;
    snprintf(g_name, sizeof g_name, "Raynex");
    g_my_id = g_peer_id = 1;
    g_host_mode = 0;
    g_host_session = 0;
    g_peer_session_known = 0;
    g_have_host = 0;
    g_peer_session = 0;
    memset(&g_host_sm, 0, sizeof g_host_sm);
    memset(g_ev_fwd, 0, sizeof g_ev_fwd);
    memset(g_ev_relay, 0, sizeof g_ev_relay);
    memset(g_ev_peer_session, 0, sizeof g_ev_peer_session);
    s2a_coop_chunk_rx_reset(&g_chunk_rx);
    g_local_obj_n = g_astree_has_local = 0;
}

void s2a_coop_net_prepare(void) {
    if (!g_init) init();
}

// 每帧 present 线程调：按单调时间 20 Hz 发本机位置、2 Hz 发名册，非阻塞收对端位置。
void s2a_coop_net_frame(const float pos[3], float yaw, float speed,
                        int anim, int anim_seq, int anim_upper, int anim_upper_seq) {
    if (!g_init) init();
    if (g_fd < 0) return;
    uint64_t now = mono_ns();
    if (!g_sched_ready) { s2a_coop_sched_reset(&g_sched, now); g_sched_ready = 1; }
    recv_state();
    // 挑战到达后、首份房主状态到达前也可能换房主，此时还没有名册槽可供超时回收。
    if (!g_host_mode && !g_have_host && g_cookie && now > g_challenge_ns &&
        now - g_challenge_ns > S2A_COOP_HOST_TIMEOUT_NS) g_cookie = 0;
    if (g_host_mode) {
        s2a_coop_host_expire(&g_host_sm, now, S2A_COOP_HOST_TIMEOUT_NS);
        for (int id = 1; id < S2A_COOP_HOST_MAX_PLAYERS; id++) {
            if (!g_ev_peer_session[id]) continue;
            int live = 0;
            for (int k = 0; k < S2A_COOP_HOST_MAX_PLAYERS; k++) {
                const s2a_coop_host_peer *p = &g_host_sm.peers[k];
                if (p->used && p->id == id && p->session) { live = 1; break; }
            }
            if (!live) host_ev_reset((uint8_t)id);
        }
        // 主访客超时回收后就近改选一名已确认访客；一个都没有则清掉主会话
        int primary_live = 0;
        for (int k = 0; k < S2A_COOP_HOST_MAX_PLAYERS; k++) {
            const s2a_coop_host_peer *p = &g_host_sm.peers[k];
            if (p->used && p->id && p->session && p->session == g_peer_session) { primary_live = 1; break; }
        }
        if (!primary_live) {
            g_peer_session_known = 0;
            for (int k = 0; k < S2A_COOP_HOST_MAX_PLAYERS; k++) {
                const s2a_coop_host_peer *p = &g_host_sm.peers[k];
                if (!p->used || !p->id || !p->session) continue;
                g_peer = peer_addr_of(p);
                g_peer_session = p->session;
                g_peer_session_known = 1;
                g_peer_id = p->id;
                break;
            }
        }
    }
    unsigned due = s2a_coop_sched_due(&g_sched, now);
    if (due & S2A_COOP_DUE_NAME) send_name();
    if (due & S2A_COOP_DUE_STATE) send_state(pos, yaw, speed, anim, anim_seq, anim_upper, anim_upper_seq);
    // 远端超时回收：5 秒没有状态就从表和名册里删掉（掉线、换图、读档后重连都走这一条）。
    for (int i = 0; i < S2A_COOP_ROSTER_MAX; i++) {
        coop_remote_slot *rs = &g_remotes[i];
        if (!rs->used) continue;
        if (now > rs->rx_ns && now - rs->rx_ns > S2A_COOP_ROSTER_TIMEOUT_NS) {
            uint64_t idle_ms = (now - rs->rx_ns) / 1000000ull;
            if (!i) {
                // 断收还可能回到同一房主。清掉可见状态，保留序号以免旧包重新点亮整间房。
                g_have_remote = 0;
                *rs = (coop_remote_slot){.session = rs->session, .seq = rs->seq, .name_ns = rs->name_ns};
                s2a_coop_roster_leave(&g_roster, 0);
                for (uint8_t id = 1; id < S2A_COOP_ROSTER_MAX; id++)
                    if (g_remotes[id].used) forget_remote(id);
            } else {
                forget_remote((uint8_t)i);
            }
            LOG("coop：远端 %d 超时离开（%llu 毫秒无状态）", i, (unsigned long long)idle_ms);
        }
    }
}
