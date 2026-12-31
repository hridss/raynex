// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// Mac 只在本局 main 映像封为 RX 前安装入口。先生成跳板，最后发布分支；失败保留原指令。
// 宿主为模块独占分配代码页和参数页，游戏包本身不需要预置联机补丁。
#if defined(__APPLE__)

#include "native.h"
#include "s2a_coop_anim.h"
#include "s2a_coop_astree.h"
#include "s2a_coop_avatar.h"
#include "s2a_coop_chest.h"
#include "s2a_coop_enemyscale.h"
#include "s2a_coop_death.h"
#include "s2a_coop_config.h"
#include "s2a_coop_ping.h"
#include "s2a_coop_mapview.h"
#include "visuals.h"
#include "s2a_coop_roster.h"
#include "s2a_coop_storyspot.h"
#include "s2a_coop_leave.h"
#include "s2a_coop_enemy.h"
#include "s2a_coop_events_apply.h"
#include "s2a_coop_w_bridge.h"
#include "s2a_coop_story_start.h"
#include "s2a_coop_worldev.h"
#include "s2a_coop_duel_entry.h"
#include "s2a_coop_duel_udp.h"
#include <arpa/inet.h>
#include "s2a_coop_misc_events.h"
#include "s2a_coop_obj.h"
#include "s2a_coop_obj_events.h"
#include "s2a_coop_party.h"
#include "s2a_coop_local.h"
#include "s2a_coop_proto.h"
#include "s2a_coop_pvp.h"
#include "s2a_mod_abi.h"
#include "s2a_mod_host.h"
#include "sites.h"
#include "botw_faces.h"
#include "botw_weapons.h"
#include "botw_obj_names.h"
#include "botw_world_names.h"
#include "botw_dish_name.h"
#include "botw_species.h"
#include "botw_anim_classify.h"
#include "botw_gate_names.h"
#include "botw_tree_names.h"
#include "s2a_docs.h"

#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <mach/mach.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

void s2a_coop_net_frame(const float pos[3], float yaw, float speed,
                        int anim, int anim_seq, int anim_upper, int anim_upper_seq);
void s2a_coop_net_set_equip(const s2a_coop_equip *eq);
void s2a_coop_net_set_face(uint8_t face);
int s2a_coop_net_remote_anim(int *anim, int *anim_seq, int *anim_upper, int *anim_upper_seq, int *face);
int s2a_coop_net_remote_equip(s2a_coop_equip *out);
uint32_t s2a_coop_net_remote_flags(void);
uint32_t s2a_coop_net_remote_area(void);
uint8_t s2a_coop_net_host_revive_hi(void);
int s2a_coop_net_share_inv(void);
int s2a_coop_net_enemy_hp(void);
int s2a_coop_net_revive_mode(void);
int s2a_coop_duel_entry_contact(s2a_coop_duel_entry *e, int attacker, int target, int guarded, uint32_t instance,
                                uint64_t now_ms);
int s2a_coop_duel_entry_report_contact(s2a_coop_duel_entry *e, int attacker, int target, int guarded,
                                       uint32_t instance, uint64_t now_ms);
const s2a_coop_duel_ui_state *s2a_coop_duel_entry_ui(s2a_coop_duel_entry *e, uint64_t now_ms);
size_t s2a_coop_duel_ui_format(const s2a_coop_duel_ui_state *s, char *out, size_t cap);
int s2a_coop_net_take_areafx(s2a_coop_area_fx *out);
int s2a_coop_net_take_arrowfly(s2a_coop_arrow_fly *out);
int s2a_coop_net_take_gone(s2a_coop_gone *out);
int s2a_coop_net_take_enemy_weapon(s2a_coop_enemy_weapon *out);
int s2a_coop_net_take_enemy_weapon_rest(s2a_coop_enemy_weapon_rest *out);
int s2a_coop_net_take_misc_event_from(uint8_t *from, uint16_t *type, uint8_t *out, size_t cap, int *len);
int s2a_coop_net_take_progev_from(uint8_t *from, uint16_t *type, uint8_t *out, size_t cap, int *len);
int s2a_coop_net_take_obj_event_from(uint8_t *from, uint16_t *type, uint8_t *out, size_t cap, int *len);
int s2a_coop_net_remote_of(uint8_t id, float pos[3], float *yaw, int *age_ms);
int s2a_coop_net_remote_count(void);
int s2a_coop_net_remote_ids(uint8_t *ids, int cap);
int s2a_coop_net_take_sharedinv(s2a_coop_sharedinv *out);
int s2a_coop_net_take_dish_offer(s2a_coop_dish_offer *out);
int s2a_coop_net_take_dish_result(s2a_coop_dish_result *out);
uint64_t s2a_coop_net_session(void);
int s2a_coop_net_host_mode(void);
int s2a_coop_net_peer_id(void);
void s2a_coop_net_set_enemies(const s2a_coop_enemy_entry *e, int n);
int s2a_coop_net_remote_enemy_damage(uint32_t hash, uint32_t *damage);
int s2a_coop_net_remote_enemy_pos(uint32_t hash, float pos[3], float rot[4], int *age_ms, char *as, size_t cap);
int s2a_coop_net_remote_enemy_flags(uint32_t hash, uint32_t *flags, int *age_ms);
int s2a_coop_net_remote_enemies(s2a_coop_enemy_packet *out, int *age_ms);
int s2a_coop_net_remote_spawn_name(uint32_t id, char *name, size_t cap);
void s2a_coop_net_set_spawn_names(const s2a_coop_spawn_name *n, int count);
int s2a_coop_net_my_id(void);
void s2a_coop_net_set_objects(const s2a_coop_obj *o, int n);
int s2a_coop_net_remote_object(uint32_t hash, s2a_coop_obj *out, int *age_ms);
int s2a_coop_net_remote_objects(s2a_coop_obj_packet *out, int *age_ms);
int s2a_coop_net_send_event(uint16_t type, const void *data, int len);
void s2a_coop_net_set_astree(const s2a_coop_as_tree *t);
int s2a_coop_net_remote_astree(s2a_coop_as_tree *out, int *age_ms);
static uint64_t coop_mono_ns(void);
void s2a_coop_net_set_aim(int pitch, int yaw, int flags);
int s2a_coop_net_remote_aim(int *pitch, int *yaw, int *flags);
int s2a_coop_net_remote_prev_yaw(int *yaw);
void s2a_coop_net_set_local_flags(uint32_t extra);
int s2a_coop_net_remote_age_ms(void);
void s2a_coop_net_prepare(void);
void s2a_coop_net_stop(void);
int s2a_coop_net_remote(float out[3], float *yaw);
void s2a_coop_net_set_area(uint32_t area);
int s2a_coop_net_same_area(void);

typedef struct {
    uint64_t main;
    int sent_downed, prev_life;
    s2a_coop_avatar av_track;
    uint64_t av_track_actor;
} coop_ctx;

static coop_ctx g_ctx;
// VFR 直接进入插件，不经过宿主描述符的在途计数。跳板只保存安装代号，旧页不能重新取得新局的对象。
static pthread_mutex_t g_frame_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_frame_idle = PTHREAD_COND_INITIALIZER;
static uint64_t g_generation, g_active;
static int g_in_frame, g_closing;
static uint64_t g_wb, g_ws;
static uint64_t g_main_cache;
static int g_frames;

static uint64_t ld64(uint64_t a) { return *(volatile uint64_t *)(uintptr_t)a; }
static int seg_ok(uint64_t base, uint64_t off, uint64_t len);
static void seg_bad(const char *what, uint64_t base, uint64_t off);
static int finite3h(const float v[3]) { return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]); }
static uint32_t ld32(uint64_t a) { return *(volatile uint32_t *)(uintptr_t)a; }
static uint16_t ld16(uint64_t a) { return *(volatile uint16_t *)(uintptr_t)a; }
static void st64(uint64_t a, uint64_t v) { *(volatile uint64_t *)(uintptr_t)a = v; }
static int in_window(uint64_t a, uint64_t n) { return a >= g_wb && a + n > a && a + n <= g_wb + g_ws; }

typedef uint64_t (*fn6_t)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef void (*fn4_t)(uint64_t, uint64_t, uint64_t, uint64_t);
typedef void (*fn2_t)(uint64_t, uint64_t);

static int g_p2_state;   // 0 未做、1 做成、2 失败（只试一次）
static int g_last_rx_frame;   // 最近一次收到对端 state 的帧号（断线超过 5 秒删替身）
static int g_p2_frame, g_p2_anim_done, g_p2_as_check;
static int g_anim_n, g_anim_idx, g_anim_next;
static char g_anim_names[4][40];
static uint64_t g_p2_mem, g_p2_actor;
static bool g_pose_started;
static uint32_t g_area_hash;
// B2 GATE_LEAVE：对端离开副本时本机跟着走同一条出口（参考 gate.inc leave_follow）。
// 三种落法：神兽内部 → 该神兽入口点；已通过神庙 → DgnObj_GoalExit 出口台；其余 → DgnObj_EntranceElevator 上方 1.5 m。
// 游戏每帧回写位置，落位要连写若干帧（与 S2A_COOP_TP 同一条路）。
static struct { int on; uint64_t until_ns; uint32_t area; char name[64]; } g_leave;
static float g_warp_to[3];
static uint64_t g_warp_left;
// B4 共享过场：对端的起始矩阵（STORYREQ 51）与最近一次应答（STORY_ACK 13）。
static struct { char flow[48]; float m[12]; uint64_t at_ns; } g_story_req[S2A_COOP_MAX_PLAYERS];
// B8 望远镜指点：每人一处标记（B8 只做接收与状态；世界里/地图上的图标由宿主渲染层画，未接）。
// C2 决斗会话：RXD1 独立端口，不碰 SW129；挥剑接触从这里上报。
static s2a_coop_duel_entry g_duel;
static int g_duel_on;
static s2a_coop_pings g_pings;
static int g_pings_ready, g_pings_last_n;
// B3 CHEST_SHUT：对端开箱失败把箱子关回去。收到后在本机按 HashId 找同一个箱子再决定动不动。
static struct { uint32_t hash, area; uint64_t until_ns; } g_chest_rx;
// R3 逐项回退开关（coop.ini actions / avatar / pvp / world；缺省全开）
enum { COOP_F_ACTIONS = 0, COOP_F_AVATAR, COOP_F_PVP, COOP_F_WORLD };
static s2a_coop_config g_features;
static int g_features_ready;
static int coop_feature_on(int which) {
    if (!g_features_ready) {
        s2a_coop_config_get(NULL, &g_features, NULL, 0);
        g_features_ready = 1;
    }
    switch (which) {
    case COOP_F_ACTIONS: return g_features.actions;
    case COOP_F_AVATAR: return g_features.avatar;
    case COOP_F_PVP: return g_features.pvp;
    case COOP_F_WORLD: return g_features.world;
    default: return 1;
    }
}

// 背包共享：世界同步关时一律不同步；房主按本机 inv 配置，访客按房主在 share_opts 里的声明（未声明 = 关）。
// 与 COOP_F_WORLD 分开，避免「只想同步世界却同步了物品」（完成情况 6.2④）。
static int coop_inv_shared(void) {
    if (!coop_feature_on(COOP_F_WORLD)) return 0;
    return s2a_coop_net_share_inv() == 1;
}
static char g_area_txt[96];
static uint32_t g_p2_area;
static int g_avatar_show;
static uint64_t g_avatar_hide_log_ns;

// 轨道相机（1.9.0，参考 control_cells.c）：pinfo+0x60 → +0x2b8/+0x328 两个对象，eye/target 各 3 float。
// yaw = atan2(target.x − eye.x, target.z − eye.z)（0 = 朝 +z，90 = 朝 +x）。
static const uint64_t CAM_OBJS[2] = {0x2b8, 0x328}, CAM_EYES[2] = {0x5b0, 0x540}, CAM_TGTS[2] = {0x5bc, 0x54c};
static int cam_obj(uint64_t pinfo, int chain, uint64_t *obj) {
    uint64_t pa = ld64(pinfo + 0x60);
    if (!in_window(pa, 0x600)) return 0;
    uint64_t o = ld64(pa + CAM_OBJS[chain]);
    if (!in_window(o, 0x600)) return 0;
    *obj = o;
    return 1;
}
static int cam_read(uint64_t pinfo, float eye[3], float target[3], int *chain) {
    for (int i = 0; i < 2; i++) {
        uint64_t o;
        if (!cam_obj(pinfo, i, &o)) continue;
        memcpy(eye, (const void *)(uintptr_t)(o + CAM_EYES[i]), 12);
        memcpy(target, (const void *)(uintptr_t)(o + CAM_TGTS[i]), 12);
        float px = *(volatile float *)(uintptr_t)(pinfo + 0x88), pz = *(volatile float *)(uintptr_t)(pinfo + 0x90);
        float te = (target[0] - px) * (target[0] - px) + (target[2] - pz) * (target[2] - pz);
        float ee = (eye[0] - px) * (eye[0] - px) + (eye[2] - pz) * (eye[2] - pz);
        if (te <= 400.0f && ee <= 90000.0f) { if (chain) *chain = i; return 1; }
    }
    return 0;
}

// 把相机转到朝 (tx,tz)：保持 eye 到 target 的距离与高度，绕 target 旋转 eye。
static void cam_aim(uint64_t pinfo, float tx, float tz) {
    float eye[3], target[3];
    int chain = 0;
    if (!cam_read(pinfo, eye, target, &chain)) return;
    float dx = target[0] - eye[0], dz = target[2] - eye[2];
    float len = sqrtf(dx * dx + dz * dz);
    if (!(len > 0.5f && len < 50.0f)) return;
    float wx = tx - target[0], wz = tz - target[2], wl = sqrtf(wx * wx + wz * wz);
    if (wl < 1.0f) return;
    eye[0] = target[0] - wx / wl * len;
    eye[2] = target[2] - wz / wl * len;
    uint64_t o;
    if (!cam_obj(pinfo, chain, &o)) return;
    memcpy((void *)(uintptr_t)(o + CAM_EYES[chain]), eye, 3 * sizeof(float));
}

// 替身的世界矩阵（sead::Matrix34f，3 行 4 列；第 4 列是位移）。参考实现每帧写 +0x398 与 +0x3d0 两份。
#define ACTOR_MTX 0x398ull
#define ACTOR_MTX2 0x3d0ull
static void write_mtx(uint64_t m, const float p[3], float yaw_deg) {
    float a = yaw_deg * 3.14159265f / 180.0f, cs = cosf(a), sn = sinf(a);
    float v[12] = {cs, 0, sn, p[0], 0, 1, 0, p[1], -sn, 0, cs, p[2]};
    memcpy((void *)(uintptr_t)m, v, sizeof v);
}

typedef void (*fn5v_t)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, float, float);
typedef uint64_t (*fn1_vctor)(uint64_t);
typedef uint64_t (*fn3_t)(uint64_t, uint64_t, uint64_t);
// 槽位当前 AS 的名字（SafeString 风格对象 +8 是名字）；打不出来就空串。
static void read_as_name(uint64_t main, uint64_t actor, int slot, char *out, size_t cap) {
    out[0] = 0;
    uint64_t as = ld64(actor + ACTOR_AS);
    if (!in_window(as, 8)) return;
    fn3_t f = (fn3_t)(uintptr_t)(main + A_CURRENT_AS);
    uint64_t obj = f(as, (uint64_t)slot, 0);
    if (!in_window(obj, 0x10)) return;
    uint64_t name = ld64(obj + 8);
    if (in_window(name, 1)) snprintf(out, cap, "%s", (const char *)(uintptr_t)name);
}
static int play_as_blend(uint64_t main, uint64_t actor, const char *name, int slot, int layer, bool blend) {
    uint64_t as = ld64(actor + ACTOR_AS), m = g_p2_mem;
    if (!in_window(as, 8) || !m || !name || !*name) return 0;
    uint64_t ss = m + 0x300, str = m + 0x340;
    st64(ss, ld64(main + A_SAFESTRING_VT_SLOT) + 0x10);
    st64(ss + 8, str);
    snprintf((char *)(uintptr_t)str, 0xc0, "%s", name);
    fn5v_t f = (fn5v_t)(uintptr_t)(main + A_PLAY_AS);
    f(as, ss, (uint64_t)slot, (uint64_t)layer, blend, -1.0f, -1.0f);
    return 1;
}

static int play_as(uint64_t main, uint64_t actor, const char *name, int slot, int layer) {
    // 新替身首个动作没有前一姿势，不能从模型的展开姿势插值。
    return play_as_blend(main, actor, name, slot, layer, actor != g_p2_actor || g_pose_started);
}

static void play_anim(uint64_t main, uint64_t actor, const char *name) {
    uint64_t as = ld64(actor + ACTOR_AS);
    char before[64];
    read_as_name(main, actor, 0, before, sizeof before);
    if (!play_as(main, actor, name, 0, 0)) {
        LOG("coop P3：动画控制器未就绪（as=%#llx）", (unsigned long long)as);
        return;
    }
    g_p2_as_check = g_frames + 5;
    LOG("coop P3：播放 AS「%s」（as=%#llx，播放前 slot0=「%s」）", name, (unsigned long long)as, before);
}

static void spawn_remote(uint64_t main, const float pos[3]) {
    uint64_t m = g_p2_mem;
    if (!m) { LOG("coop P2：替身参数页未就绪"); g_p2_state = 2; return; }
    LOG("coop P2：开始（mem=%#llx）", (unsigned long long)m);
    uint64_t params = m + 0x40, key = m + 0x140, vpos = m + 0x160, name = m + 0x180;
    const char *aname = getenv("S2A_COOP_ACTOR");
    if (!aname || !*aname) aname = "Dm_CoopLinkF";   // 带玩家 ELink 效果集的替身（动作树 fx 属性能写）；E 无效果集，S 另带声音集
    snprintf((char *)(uintptr_t)name, 0x100, "%s", aname);
    uint64_t cslot = ld64(main + A_CREATOR_SLOT);
    uint64_t creator = in_window(cslot, 8) ? ld64(cslot) : 0;
    uint64_t h = ld64(main + A_HEAPS_SLOT);
    h = in_window(h, 8) ? ld64(h) : 0;
    uint64_t heap = in_window(h, 0x30) ? ld64(h + 0x28) : 0;
    if (!in_window(creator, 8) || !in_window(heap, 8)) {
        LOG("coop P2：actor creator 未就绪（creator=%#llx heap=%#llx）", (unsigned long long)creator, (unsigned long long)heap);
        g_p2_state = 2; return;
    }
    uint64_t pv = ld64(main + A_PARAMS_VT_SLOT) + 0x10, sv = ld64(main + A_SAFESTRING_VT_SLOT) + 0x10;
    if (!in_window(pv, 8) || !in_window(sv, 8)) { LOG("coop P2：params / SafeString vtable 无效"); g_p2_state = 2; return; }
    st64(params, pv); st64(params + 8, 0);
    fn4_t params_init = (fn4_t)(uintptr_t)(main + A_PARAMS_INIT);
    params_init(params + 0x10, 0, 0, 0);
    LOG("coop P2：params init 完成");
    st64(key, sv); st64(key + 8, main + A_KEY_POS);
    memcpy((void *)(uintptr_t)vpos, pos, 12);
    fn6_t params_add = (fn6_t)(uintptr_t)(main + A_PARAMS_ADD);
    params_add(params + 0x10, vpos, key, 12, 4, 0);
    LOG("coop P2：@P 参数写入完成");
    fn6_t create_now = (fn6_t)(uintptr_t)(main + A_CREATE_NOW);
    uint64_t actor = create_now(creator, name, heap, params, 0, 0);   // w4=0：同步创建（参考 spawn_now 的 sync 路径）
    if (!in_window(actor, 0x400)) {
        LOG("coop P2：游戏拒绝了 %s（actor=%#llx pos=(%.2f, %.2f, %.2f)）", (char *)(uintptr_t)name,
            (unsigned long long)actor, pos[0], pos[1], pos[2]);
        g_p2_state = 2; return;
    }
    uint64_t model = ld64(actor + ACTOR_MODEL);
    float mtx[3] = {0, 0, 0};
    if (in_window(actor + 0x398, 0x30)) {
        mtx[0] = *(volatile float *)(uintptr_t)(actor + 0x398 + 0x0c);
        mtx[1] = *(volatile float *)(uintptr_t)(actor + 0x398 + 0x1c);
        mtx[2] = *(volatile float *)(uintptr_t)(actor + 0x398 + 0x2c);
    }
    // NPC 的模型默认可见；材质组放开只对 Link 的 HideMaterialGroup 有意义，P2 只验证「创建 + 站位」。
    LOG("coop P2：创建完成 actor=%#llx model=%#llx mtx=(%.2f, %.2f, %.2f)", (unsigned long long)actor,
        (unsigned long long)model, mtx[0], mtx[1], mtx[2]);
    if (in_window(model, 8) && in_window(ld64(main + A_MATERIAL_GROUPS_ARG), 8)) {
        fn4_t groups = (fn4_t)(uintptr_t)(main + A_MATERIAL_GROUPS);
        groups(ld64(main + A_MATERIAL_GROUPS_ARG), model, 0, 1);   // x1 是 model 指针（参考 show_body）
        LOG("coop P2：材质组已放开");
    }
    LOG("coop P2：替身 %s actor=%#llx pos=(%.2f, %.2f, %.2f) creator=%#llx heap=%#llx",
        (char *)(uintptr_t)name, (unsigned long long)actor, pos[0], pos[1], pos[2],
        (unsigned long long)creator, (unsigned long long)heap);
    g_p2_state = 1;
    g_p2_actor = actor;
    g_p2_frame = g_frames;
}

// 本机真实位置（参考 control_cells.c control_cell_player_pos 的三条链，终点是游戏每帧回写的 vec3）：
// pinfo+0x60→+0x578→+0x80→+0x410、pinfo+0x10→+0xe8→+0x750/+0x758→+0x78，再 +0x1c0。
// 终点要和 PlayerInfo+0x88 相差 ≤1 m（x/z）才认；S2A_COOP_TP=peer 或 x,y,z 时把本机传过去。
// 窗口范围内的读也会碰到未映射页：位置链的每一步都用 vm_read_overwrite 读，读不到就算链断了。
static int safe_read(uint64_t a, void *buf, size_t n) {
    vm_size_t got = 0;
    return vm_read_overwrite(mach_task_self(), (vm_address_t)a, (vm_size_t)n, (vm_address_t)(uintptr_t)buf, &got) == KERN_SUCCESS
           && got == n;
}
static int safe64(uint64_t a, uint64_t *v) { return safe_read(a, v, sizeof *v); }

static int player_pos_addrs(uint64_t pinfo, uint64_t *out, int max) {
    const uint64_t chains[6][4] = {
        {0x60, 0x578, 0x80, 0x410},
        {0x10, 0xe8, 0x750, 0x78},
        {0x10, 0xe8, 0x758, 0x78},
        {0x10, 0xe8, 0x748, 0x78},   // 数组槽位每次启动会 ±8（参考注释）
        {0x10, 0xe8, 0x760, 0x78},
        {0x10, 0xe8, 0x740, 0x78},
    };
    float px = *(volatile float *)(uintptr_t)(pinfo + 0x88), pz = *(volatile float *)(uintptr_t)(pinfo + 0x90);
    int n = 0;
    for (int i = 0; i < 6; i++) {
        uint64_t p = pinfo;
        int ok = 1;
        for (int k = 0; k < 4; k++) {
            uint64_t q;
            if (!in_window(p + chains[i][k], 8) || !safe64(p + chains[i][k], &q)) { ok = 0; break; }
            p = q;
        }
        float v[3];
        if (!ok || !safe_read(p + 0x1c0, v, sizeof v)) continue;
        if (fabsf(v[0] - px) <= 1.0f && fabsf(v[2] - pz) <= 1.0f && n < max) out[n++] = p + 0x1c0;
    }
    return n;
}

// 参考 control_tp.c：写「位置拷贝」没用，真位置要用探测找出来——给候选写 +0.05，等 3 帧看 pinfo+0x88.x 是否跟着动
// （游戏每帧回写的拷贝不动，真位置会动）。找到后记住地址，传送时写它。
static int g_seek_state;      // 0 未开始、1 探测中、2 找到、3 放弃
static int g_seek_k, g_seek_wait;
static uint64_t g_seek_addr;
static float g_seek_orig, g_seek_pinfox;

static void seek_tick(uint64_t pinfo, const uint64_t *a, int na) {
    float curx = *(volatile float *)(uintptr_t)(pinfo + 0x88);
    if (g_seek_state == 1) {
        if (g_frames - g_seek_wait < 3) return;
        float nowx = *(volatile float *)(uintptr_t)(pinfo + 0x88);
        float d = nowx - g_seek_pinfox;
        if (fabsf(d - 0.05f) < 0.02f) {
            g_seek_addr = a[g_seek_k];
            g_seek_state = 2;
            LOG("coop 传送：找到真位置 %#llx（候选 %d，dx=%.3f）", (unsigned long long)g_seek_addr, g_seek_k, d);
        } else {
            *(volatile float *)(uintptr_t)a[g_seek_k] = g_seek_orig;   // 还原
            g_seek_k++;
            g_seek_state = g_seek_k < na ? 0 : 3;
            if (g_seek_state == 3) LOG("coop 传送：%d 个候选都不是真位置", na);
        }
        return;
    }
    if (g_seek_state == 0 && g_seek_k < na) {
        float *c = (float *)(uintptr_t)a[g_seek_k];
        g_seek_orig = c[0];
        g_seek_pinfox = curx;
        c[0] = g_seek_orig + 0.05f;
        g_seek_wait = g_frames;
        g_seek_state = 1;
    }
}

static void teleport_tick(uint64_t pinfo) {
    const char *tp = getenv("S2A_COOP_TP");
    if (!tp || !*tp) return;
    static int done;
    if (done && getenv("S2A_COOP_TP_ONCE")) return;   // 只落位一次：之后交给游戏物理 */
    float t[3];
    if (!strcmp(tp, "peer")) {
        float rem[3], ryaw = 0;
        if (!s2a_coop_net_remote(rem, &ryaw)) return;
        t[0] = rem[0] + 2.0f, t[1] = rem[1], t[2] = rem[2];   // 站到对端旁边 2 m
    } else if (sscanf(tp, "%f,%f,%f", &t[0], &t[1], &t[2]) != 3) return;
    uint64_t a[6];
    static int logged;
    int na = player_pos_addrs(pinfo, a, 6);
    int via_matrix = getenv("S2A_COOP_TP_MATRIX") != NULL;
    if (via_matrix) {
        uint64_t pa = ld64(pinfo + 0x60);
        if (in_window(pa + ACTOR_MTX2, 0x30)) { a[0] = pa + ACTOR_MTX; na = 1; }
    }
    if (!na) {
        static int dbg;
        if (++logged % 120 == 1) {
            float px = *(volatile float *)(uintptr_t)(pinfo + 0x88), pz = *(volatile float *)(uintptr_t)(pinfo + 0x90);
            LOG("coop 传送：位置链没找到（pos=%.1f,%.1f，第 %d 帧）", px, pz, g_frames);
            const uint64_t chains[6][4] = {{0x60, 0x578, 0x80, 0x410}, {0x10, 0xe8, 0x750, 0x78}, {0x10, 0xe8, 0x758, 0x78}, {0x10, 0xe8, 0x748, 0x78}, {0x10, 0xe8, 0x760, 0x78}, {0x10, 0xe8, 0x740, 0x78}};
            for (int i = 0; i < 6 && dbg < 6; i++, dbg++) {
                uint64_t p2 = pinfo; int ok = 1;
                for (int k = 0; k < 4; k++) { if (!in_window(p2 + chains[i][k], 8)) { ok = 0; break; } p2 = ld64(p2 + chains[i][k]); }
                float vx = 0, vz = 0;
                if (ok && in_window(p2 + 0x1c0, 12)) { vx = *(volatile float *)(uintptr_t)(p2 + 0x1c0); vz = *(volatile float *)(uintptr_t)(p2 + 0x1c8); }
                LOG("coop 传送链 %d：ok=%d end=%#llx v=(%.1f, %.1f)", i, ok, (unsigned long long)p2, vx, vz);
            }
        }
        return;
    }
    if (getenv("S2A_COOP_TP_SEEK")) {   // 参考 control_tp.c：先探测真位置，再写它
        seek_tick(pinfo, a, na);
        if (g_seek_state == 3) return;
        if (g_seek_state == 2) {
            memcpy((void *)(uintptr_t)g_seek_addr, t, sizeof t);
            if (++logged % 60 == 1)
                LOG("coop 传送（探测）：本机写到 (%0.1f, %0.1f, %0.1f)（%s）", t[0], t[1], t[2], tp);
        }
        return;
    }
    // 渐进靠近：每帧最多走 speed*dt（世界流式跟得上），到得足够近才直接落位
    static struct timespec last;
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    double dt = last.tv_sec ? (now.tv_sec - last.tv_sec) + (now.tv_nsec - last.tv_nsec) / 1e9 : 0;
    last = now;
    const char *sp = getenv("S2A_COOP_TP_SPEED");
    double speed = sp && *sp ? atof(sp) : 8.0;
    float *cur = (float *)(uintptr_t)a[0];
    float d[3] = {t[0] - cur[0], t[1] - cur[1], t[2] - cur[2]};
    float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    const char *once = getenv("S2A_COOP_TP_ONCE");
    if (once && *once) {
        // 游戏每帧把自己的位置写回：单次写会被覆盖，连写 ~1.5 秒（45 帧）才落得下来
        static int burst;
        const char *bf = getenv("S2A_COOP_TP_FRAMES");
        int lim = bf && *bf ? atoi(bf) : 45;
        if (burst < lim) {
            const char *only_first = getenv("S2A_COOP_TP_FIRST");
            int cnt = only_first && *only_first ? 1 : na;
            for (int i = 0; i < cnt; i++) {
                if (via_matrix) write_mtx(a[i], t, 0.0f), write_mtx(a[i] + 0x38, t, 0.0f);   // +0x398 与 +0x3d0
                else memcpy((void *)(uintptr_t)a[i], t, sizeof t);
            }
            burst++;
        } else done = 1;
    } else if (dist > 0.05f) {
        double step = speed * (dt > 0 && dt < 1 ? dt : 0.033);
        if (dist <= step || dist < 1.0f) { for (int k = 0; k < na; k++) memcpy((void *)(uintptr_t)a[k], t, sizeof t); }
        else for (int j = 0; j < 3; j++) cur[j] += (float)(d[j] / dist * step);
    }
    if (++logged % 60 == 1)
        LOG("coop 传送：本机 (%.1f, %.1f, %.1f) → 目标 (%.1f, %.1f, %.1f) 距离 %.1f m（%s %.0f m/s）",
            cur[0], cur[1], cur[2], t[0], t[1], t[2], dist, tp, speed);
}

// 本机上半身瞄准（参考 coop/aim.inc local_aim）：look 对象 = *(*(player+0x5a0))；瞄准中 o+0xe4 bit1 与 o+0x9c bit4
// 同时成立。目标点 o+0x18；胸 = 矩阵平移 + 1.2 m；pitch/yaw 用躯干的前 / 右基。
static void local_aim(uint64_t pinfo) {
    uint64_t pa = ld64(pinfo + 0x60);
    if (!in_window(pa, 0x600)) return;
    uint64_t h = ld64(pa + 0x5a0), o = in_window(h, 8) ? ld64(h) : 0;
    if (!in_window(o, 0x100)) {
        static int bad;
        if (++bad == 60) LOG("coop P3：look 对象读不到（h=%#llx o=%#llx）", (unsigned long long)h, (unsigned long long)o);
        s2a_coop_net_set_aim(0, 0, 0);
        return;
    }
    uint32_t f = *(volatile uint32_t *)(uintptr_t)(o + 0xe4);
    uint16_t fl = *(volatile uint16_t *)(uintptr_t)(o + 0x9c);
    static int once;
    if (++once == 60) LOG("coop P3：look 对象 o=%#llx f=%#x fl=%#x（每帧读）", (unsigned long long)o, f, fl);
    if (!(f & 2) || !(fl & 0x10)) { s2a_coop_net_set_aim(0, 0, 0); return; }
    float t[3];
    memcpy(t, (const void *)(uintptr_t)(o + 0x18), sizeof t);
    const float *m = (const float *)(uintptr_t)(pa + ACTOR_MTX);
    float fwd[3] = {m[2], 0, m[10]}, len = sqrtf(m[2] * m[2] + m[10] * m[10]);
    if (!(len > 1e-3f)) { s2a_coop_net_set_aim(0, 0, 0); return; }
    fwd[0] /= len, fwd[2] /= len;
    float rgt[3] = {fwd[2], 0, -fwd[0]};
    float chest[3] = {m[3], m[7] + 1.2f, m[11]};
    float d[3] = {t[0] - chest[0], t[1] - chest[1], t[2] - chest[2]};
    float hh = sqrtf(d[0] * d[0] + d[2] * d[2]);
    if (!(hh + fabsf(d[1]) > 0.1f)) { s2a_coop_net_set_aim(0, 0, 0); return; }
    int pitch = (int)lrintf(atan2f(d[1], hh) * 57.2957795f);
    int yaw = (int)lrintf(atan2f(d[0] * rgt[0] + d[2] * rgt[2], d[0] * fwd[0] + d[2] * fwd[2]) * 57.2957795f);
    int flags = 1 | ((f & 0x80) ? 0 : 2) | ((f & 0x40) ? 0 : 4);
    if (f & 0x40) yaw /= 2;   // 骑马：无 yaw 标志，游戏只按目标方位的一半翻上半身
    static int last = -1;
    if (flags != last) LOG("coop P3：本机瞄准 flags=%d pitch=%d yaw=%d（look f=%#x fl=%#x）", flags, pitch, yaw, f, fl);
    last = flags;
    s2a_coop_net_set_aim(pitch, yaw, flags);
}

static s2a_coop_track g_local_track;
static s2a_coop_anim_seq g_anim_seq;
static s2a_coop_equip g_equip;
static uint64_t g_equip_page;

static uint64_t coop_scratch(uint64_t main) {
    (void)main;
    if (g_equip_page) return g_equip_page;
    void *p = mmap(NULL, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p != MAP_FAILED) g_equip_page = (uint64_t)(uintptr_t)p;
    else if (getenv("S2A_COOP_EQUIP_LOG")) LOG("coop equip: scratch mmap failed errno=%d", errno);
    return g_equip_page;
}

static int actor_name_ok(const char *n) {
    for (int i = 0; i < 32; i++) {
        char c = n[i];
        if (!c) return i > 0;
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return 0;
    }
    return 0;
}

#include "cloth.inc"

// 装备句柄槽 1..6：1..3 护甲（头/上身/下身），其余是武器/盾/弓等；按名字分类。
static int equip_slot_name(uint64_t main, uint64_t pa, int slot, char out[32]) {
    out[0] = 0;
    int dbg = getenv("S2A_COOP_EQUIP_LOG") != NULL;
    if (!in_window(pa + 0x2500, 8)) { if (dbg) LOG("coop equip slot %d: pa out of window", slot); return 0; }
    uint64_t equip = ld64(pa + 0x2500);
    if (!in_window(equip + (uint64_t)slot * 0x10, 0x10)) {
        if (dbg) LOG("coop equip slot %d: equip=%#llx out of window", slot, (unsigned long long)equip);
        return 0;
    }
    uint64_t buf = coop_scratch(main);
    if (!buf) return 0;
    uint64_t it = 0;
    int ok = 0;
    if (!buf) { if (getenv("S2A_COOP_EQUIP_LOG")) LOG("coop equip slot %d: no scratch page", slot); return 0; }
    memset((void *)(uintptr_t)buf, 0, 0x20);
    typedef uint64_t (*fn2_t)(uint64_t, uint64_t);
    fn2_t get = (fn2_t)(uintptr_t)(main + A_EQUIP_GET);   // A_EQUIP_GET
    get(equip + (uint64_t)slot * 0x10, buf);
    it = ld64(buf + 8);
    if (it && in_window(it, 0x100) && *(volatile uint8_t *)(uintptr_t)(it + 0x64) != 3) {
        const char *nm = (const char *)(uintptr_t)(it + 0x1c);
        if (in_window(it + 0x1c, 1)) {
            snprintf(out, 32, "%.31s", nm);
            ok = actor_name_ok(out);
            // 本机只采集原生染色值。队友识别色仅在远端护甲替身上使用。
            if (ok && slot <= 3 && !strncmp(out, "Armor_", 6) && strncmp(out, "Armor_Default", 13) &&
                in_window(it, 0x85c) && strlen(out) < S2A_COOP_ARMOR_STAIN)
                s2a_coop_armor_set_dye(out, (int)ld32(it + 0x858));
        }
    }
    if (getenv("S2A_COOP_EQUIP_LOG"))
        LOG("coop equip slot %d: equip=%#llx it=%#llx raw='%s' ok=%d", slot, (unsigned long long)equip,
            (unsigned long long)it, out[0] ? out : "-", ok);
    void (*rel)(uint64_t) = (void (*)(uint64_t))(uintptr_t)(main + A_HANDLE_RELEASE);   // A_HANDLE_RELEASE
    rel(buf);
    return ok;
}

static void equip_gear(s2a_coop_gear *g, const char *name, int bone, const float rel[12]) {
    snprintf(g->name, sizeof g->name, "%s", name);
    g->bone = (uint8_t)bone;
    memcpy(g->rel, rel, 12 * sizeof(float));
}

// 装备读法（参考 SavageWind-Coop runtime/coop/avatar.inc local_look）：武器/盾/弓/伞/希卡石不在
// pa+0x2500 的装备槽里，而是挂在玩家骨骼旁的独立 actor（Weapon_Sword_* 等）。走 proc unit 环形链表扫
// actor，取最近的一块身体骨骼，发送 gear 相对该骨骼的 3×4 矩阵（bone * rel = 世界矩阵）。
// 参考实现：walk_actors（enemies.inc）、gear_kind/gear_seen/bone_matrix（avatar.inc）。
#define A_ACTOR_TYPE 0x56b6d0ull
#define PROC_UNIT 0x68ull
#define PROC_ID 0x60ull
#define PROC_STATE 0x64ull
#define UNIT_NODE 0x10ull
#define UNIT_ID 0x40ull
#define UNIT_ACTOR 0x48ull
#define GEAR_COUNT 6
static const char *const GEAR_BONE_NAME[8] = {"", "Weapon_R", "Weapon_L", "Pod_A", "Pod_B", "Spine_2", "Skl_Root", "Arm_2_R"};

static void mtx_mul(const float a[12], const float b[12], float o[12]) {
    for (int r = 0; r < 3; r++) {
        for (int k = 0; k < 4; k++)
            o[r * 4 + k] = a[r * 4] * b[k] + a[r * 4 + 1] * b[4 + k] + a[r * 4 + 2] * b[8 + k];
        o[r * 4 + 3] += a[r * 4 + 3];
    }
}
static int mtx_inv(const float m[12], float o[12]) {
    float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    float A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g, det = a * A + b * B + c * C;
    if (!isfinite(det) || fabsf(det) < 1e-6f) return 0;
    float r = 1 / det;
    o[0] = A * r, o[1] = -(b * i - c * h) * r, o[2] = (b * f - c * e) * r;
    o[4] = B * r, o[5] = (a * i - c * g) * r, o[6] = -(a * f - c * d) * r;
    o[8] = C * r, o[9] = -(a * h - b * g) * r, o[10] = (a * e - b * d) * r;
    for (int k = 0; k < 3; k++)
        o[k * 4 + 3] = -(o[k * 4] * m[3] + o[k * 4 + 1] * m[7] + o[k * 4 + 2] * m[11]);
    return 1;
}

// 骨骼世界矩阵：A_BONE_MTX(actor, Matrix34f *out, SafeString *bone)（参考 bone_matrix）。
static int read_bone_matrix(uint64_t main, uint64_t actor, const char *bone, float out[12]) {
    uint64_t m = coop_scratch(main);
    if (!m || !in_window(actor, 0x400) || !in_window(actor + 0x4e0, 8) || !ld64(actor + 0x4e0)) return 0;
    uint64_t ss = m + 0x200, str = m + 0x240, mat = m + 0x280;
    memset((void *)(uintptr_t)str, 0, 0x40);
    snprintf((char *)(uintptr_t)str, 0x30, "%s", bone);
    st64(ss, ld64(main + A_SAFESTRING_VT_SLOT) + 0x10);
    st64(ss + 8, str);
    memset((void *)(uintptr_t)mat, 0, 48);
    fn3_t f = (fn3_t)(uintptr_t)(main + A_BONE_MTX);
    if (!(f(actor, mat, ss) & 1)) return 0;
    memcpy(out, (const void *)(uintptr_t)mat, 48);
    for (int k = 0; k < 12; k++) if (!isfinite(out[k]) || fabsf(out[k]) > 100000.0f) return 0;
    return 1;
}

static int gear_kind(const char *n) {
    if (!strncmp(n, "Weapon_Sword_", 13) || !strncmp(n, "Weapon_Lsword_", 14) || !strncmp(n, "Weapon_Spear_", 13)) return 0;
    if (!strncmp(n, "Weapon_Shield_", 14)) return 1;
    if (!strncmp(n, "Weapon_Bow_", 11)) return 2;
    if (!strcmp(n, "PlayerStole2")) return 3;
    if (!strcmp(n, "Item_Conductor")) return 5;   // 希卡石
    return -1;
}
static float gear_near_m(int k, const char *n) {
    if (k == 3) return 2.5f;   // 滑翔伞原点在头顶上方
    if (k == 5) return 0.9f;   // 希卡石挂在腰间
    if (k == 0 && (!strncmp(n, "Weapon_Spear_", 13) || !strncmp(n, "Weapon_Lsword_", 14))) return 1.25f;   // 背上的长柄/双手武器
    return 0.6f;
}

typedef struct {
    uint64_t main;
    float bone[8][12];
    int have[8];
    float best[GEAR_COUNT];
    s2a_coop_gear gear[GEAR_COUNT];
    uint64_t box;          // pa+0x88：举在手上的对象（CarryBox 或物体本身）
    float box_m[12];
    int have_box;
    int held_n;
    s2a_coop_held held[S2A_COOP_HELD_ITEMS];
} gear_scan;

// 行优先 3×4 矩阵的旋转部分 → 四元数 x y z w（参考 coop/coop_common.h mtx_quat）。
static void mtx_quat(const float m[12], float q[4]) {
    float r00 = m[0], r01 = m[1], r02 = m[2], r10 = m[4], r11 = m[5], r12 = m[6], r20 = m[8], r21 = m[9], r22 = m[10];
    float tr = r00 + r11 + r22;
    if (tr > 0) {
        float sc = sqrtf(tr + 1.0f) * 2;
        q[3] = 0.25f * sc, q[0] = (r21 - r12) / sc, q[1] = (r02 - r20) / sc, q[2] = (r10 - r01) / sc;
    } else if (r00 > r11 && r00 > r22) {
        float sc = sqrtf(1.0f + r00 - r11 - r22) * 2;
        q[3] = (r21 - r12) / sc, q[0] = 0.25f * sc, q[1] = (r01 + r10) / sc, q[2] = (r02 + r20) / sc;
    } else if (r11 > r22) {
        float sc = sqrtf(1.0f + r11 - r00 - r22) * 2;
        q[3] = (r02 - r20) / sc, q[0] = (r01 + r10) / sc, q[1] = 0.25f * sc, q[2] = (r12 + r21) / sc;
    } else {
        float sc = sqrtf(1.0f + r22 - r00 - r11) * 2;
        q[3] = (r10 - r01) / sc, q[0] = (r02 + r20) / sc, q[1] = (r12 + r21) / sc, q[2] = 0.25f * sc;
    }
    float n = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!(n > 0.5f && n < 2.0f)) { q[0] = q[1] = q[2] = 0, q[3] = 1; return; }
    for (int k = 0; k < 4; k++) q[k] /= n;
}

static int held_item_name(const char *n) {
    if (!strcmp(n, "Item_Conductor")) return 0;
    return !strncmp(n, "Item_", 5) || !strncmp(n, "Animal_", 7) || !strncmp(n, "BeeHome", 7) || !strncmp(n, "Obj_", 4);
}

static void held_item_seen(uint64_t a, const char *name, gear_scan *sc) {
    if (!sc->have_box || a == sc->box || sc->held_n >= (int)S2A_COOP_HELD_ITEMS) return;
    if (!in_window(a + ACTOR_MTX, 12 * sizeof(float))) return;
    float gm[12];
    memcpy(gm, (const void *)(uintptr_t)(a + ACTOR_MTX), sizeof gm);
    float dx = gm[3] - sc->box_m[3], dy = gm[7] - sc->box_m[7], dz = gm[11] - sc->box_m[11];
    if (dx * dx + dy * dy + dz * dz > 0.8f * 0.8f) return;
    float inv[12], rel[12];
    if (!mtx_inv(sc->box_m, inv)) return;
    mtx_mul(inv, gm, rel);
    for (int i = 0; i < 3; i++) if (!isfinite(rel[3 + i * 4]) || fabsf(rel[3 + i * 4]) > 5.0f) return;
    s2a_coop_held *h = &sc->held[sc->held_n];
    memset(h, 0, sizeof *h);
    snprintf(h->name, sizeof h->name, "%.23s", name);
    for (int i = 0; i < 3; i++) h->pos[i] = rel[3 + i * 4];
    float q[4];
    mtx_quat(rel, q);
    for (int k = 0; k < 4; k++) h->rot[k] = (int16_t)lrintf(q[k] * 32767.0f);
    sc->held_n++;
}

static void gear_actor(uint64_t a, const char *name, gear_scan *sc) {
    int k = gear_kind(name);
    if (k < 0) return;
    float gm[12], d;
    memcpy(gm, (const void *)(uintptr_t)(a + ACTOR_MTX), sizeof gm);
    int b = 0;
    d = 1e9f;
    for (int i = 1; i <= 5; i++) {
        if (!sc->have[i]) continue;
        float dx = gm[3] - sc->bone[i][3], dy = gm[7] - sc->bone[i][7], dz = gm[11] - sc->bone[i][11];
        float di = sqrtf(dx * dx + dy * dy + dz * dz);
        if (di < d) d = di, b = i;
    }
    if (!b || d >= gear_near_m(k, name) || d >= sc->best[k]) return;
    // 背上的武器/盾/弓在玩家身上挂在 Pod_A/Pod_B；PC 替身的 Pod 骨骼不随动作摆，改跟胸口（参考 back_bone）。
    if ((k == 0 || k == 1 || k == 2) && (b == 3 || b == 4)) b = 5;
    // 希卡石不在手上时跟根骨（参考 SLATESWAY）。
    if (k == 5 && b != 1 && b != 2) b = 6;
    if (!sc->have[b]) return;
    float inv[12], rel[12];
    if (!mtx_inv(sc->bone[b], inv)) return;
    mtx_mul(inv, gm, rel);
    for (int i = 0; i < 12; i++) if (!isfinite(rel[i]) || fabsf(rel[i]) > 100.0f) return;
    sc->best[k] = d;
    equip_gear(&sc->gear[k], name, b, rel);
}

// 扫描挂在玩家附近、跟随身体的装备 actor（每 500 ms 一次，和槽位读取同一节拍）。
static int scan_gear(uint64_t main, uint64_t pa, s2a_coop_equip *eq) {
    if (!in_window(pa + PROC_UNIT, 8)) return 0;
    uint64_t start = ld64(pa + PROC_UNIT);
    if (!in_window(start, 0x60)) return 0;
    gear_scan sc;
    memset(&sc, 0, sizeof sc);
    sc.main = main;
    for (int k = 0; k < GEAR_COUNT; k++) sc.best[k] = 1e9f;
    for (int b = 1; b <= 6; b++) sc.have[b] = read_bone_matrix(main, pa, GEAR_BONE_NAME[b], sc.bone[b]);
    // 举在手上的对象（参考 local_look 的 carried = pa+0x88）：CarryBox（从背包拿的苹果等）或物体本身。
    if (in_window(pa + 0x88, 8)) {
        uint64_t c = ld64(pa + 0x88);
        if (c && in_window(c, 0x400) && *(volatile uint8_t *)(uintptr_t)(c + PROC_STATE) != 3) {
            char cn[40] = "";
            snprintf(cn, sizeof cn, "%.39s", (const char *)(uintptr_t)(c + 0x1c));
            if (actor_name_ok(cn) &&
                ((in_window(c + ACTOR_MODEL, 8) ? ld64(c + ACTOR_MODEL) : 0) || !strcmp(cn, "CarryBox")) &&
                in_window(c + ACTOR_MTX, 12 * sizeof(float)) && sc.have[5]) {
                float inv[12], rel[12];
                memcpy(sc.box_m, (const void *)(uintptr_t)(c + ACTOR_MTX), sizeof sc.box_m);
                if (mtx_inv(sc.bone[5], inv)) {
                    mtx_mul(inv, sc.box_m, rel);
                    int ok = 1;
                    for (int i = 0; i < 12; i++) ok = ok && isfinite(rel[i]) && fabsf(rel[i]) <= 100.0f;
                    if (ok) {
                        sc.box = c;
                        sc.have_box = 1;
                        equip_gear(&sc.gear[4], cn, 5, rel);
                    }
                }
            }
        }
    }
    uint64_t atype = ((uint64_t (*)(void))(uintptr_t)(main + A_ACTOR_TYPE))();
    uint64_t unit_vt = ld64(start), u = start;
    int seen = 0;
    for (unsigned step = 0; step < 16384 && in_window(u, 0x60); step++) {
        uint64_t next = ld64(u + UNIT_NODE + 8);
        uint64_t a = ld64(u) == unit_vt ? ld64(u + UNIT_ACTOR) : 0;
        if (a && a != pa && in_window(a, 0x400) && ld32(u + UNIT_ID) == ld32(a + PROC_ID) &&
            *(volatile uint8_t *)(uintptr_t)(a + PROC_STATE) != 3) {
            seen++;
            char name[64];
            snprintf(name, sizeof name, "%.63s", (const char *)(uintptr_t)(a + 0x1c));
            if (gear_kind(name) >= 0 || (sc.have_box && held_item_name(name) && sc.held_n < (int)S2A_COOP_HELD_ITEMS)) {
                uint64_t vt = ld64(a), isa = in_window(vt, 0x18) ? ld64(vt + 0x10) : 0;
                if (isa >= main && isa < main + 0x3000000ull) {
                    fn3_t isf = (fn3_t)(uintptr_t)isa;
                    if (isf(a, atype, 0) & 1) {
                        if (gear_kind(name) >= 0) gear_actor(a, name, &sc);
                        else held_item_seen(a, name, &sc);
                    }
                }
            }
        }
        if (!in_window(next, 8)) break;
        u = next - UNIT_NODE;
        if (u == start) break;
    }
    for (int k = 0; k < GEAR_COUNT; k++)
        if (sc.gear[k].name[0]) eq->gear[k] = sc.gear[k];
    if (sc.held_n > 0) memcpy(eq->held, sc.held, (size_t)sc.held_n * sizeof sc.held[0]);
    memcpy(eq->weapon, eq->gear[0].name, sizeof eq->weapon);
    if (getenv("S2A_COOP_EQUIP_LOG"))
        LOG("coop gear scan: seen=%d bones=%d%d%d%d%d%d w=%s s=%s b=%s g=%s slate=%s carried=%s held=%d(%s)", seen,
            sc.have[1], sc.have[2], sc.have[3], sc.have[4], sc.have[5], sc.have[6],
            eq->gear[0].name[0] ? eq->gear[0].name : "-", eq->gear[1].name[0] ? eq->gear[1].name : "-",
            eq->gear[2].name[0] ? eq->gear[2].name : "-", eq->gear[3].name[0] ? eq->gear[3].name : "-",
            eq->gear[5].name[0] ? eq->gear[5].name : "-", eq->gear[4].name[0] ? eq->gear[4].name : "-",
            sc.held_n, sc.held_n ? sc.held[0].name : "-");
    return 1;
}

static void read_equipment(uint64_t main, uint64_t pa, s2a_coop_equip *eq) {
    s2a_coop_equip next;
    memset(&next, 0, sizeof next);
    for (int slot = 1; slot <= 6; slot++) {
        char nm[32] = {0};
        if (!equip_slot_name(main, pa, slot, nm)) continue;
        if (!strncmp(nm, "Armor_", 6)) {
            if (!strncmp(nm, "Armor_Default", 13)) continue;
            if (slot >= 1 && slot <= 3) memcpy(next.armor[slot - 1], nm, sizeof nm);
        }
    }
    scan_gear(main, pa, &next);
    memcpy(next.weapon, next.gear[0].name, sizeof next.weapon);
    if (memcmp(&next, eq, sizeof next) != 0) {
        *eq = next;
        s2a_coop_net_set_equip(eq);
        static int logged;
        if (getenv("S2A_COOP_EQUIP_LOG") || logged < 3) {
            logged++;
            LOG("coop equip: w=%s s=%s b=%s armor=%s/%s/%s",
                eq->weapon[0] ? eq->weapon : "-", eq->gear[1].name[0] ? eq->gear[1].name : "-",
                eq->gear[2].name[0] ? eq->gear[2].name : "-",
                eq->armor[0][0] ? eq->armor[0] : "-", eq->armor[1][0] ? eq->armor[1] : "-",
                eq->armor[2][0] ? eq->armor[2] : "-");
        }
    }
}

// 读取 AS 控制器每个槽 / 层的当前 AS 名（参考 as_list），main_as 取 0 槽 0 层。
static void read_as_list(uint64_t main, uint64_t actor, char *all, size_t cap, char *main_as, size_t main_cap) {
    all[0] = 0;
    if (main_as && main_cap) main_as[0] = 0;
    uint64_t as = ld64(actor + ACTOR_AS);
    if (!in_window(as + 0xb8, 4)) return;
    int slots = (int)ld32(as + 0xb8);
    if (slots > 8) slots = 8;
    uint64_t tab = ld64(as + 0xc0);
    if (!in_window(tab, 0x50)) return;
    fn3_t f = (fn3_t)(uintptr_t)(main + A_CURRENT_AS);
    size_t o = 0;
    for (int s = 0; s < slots; s++) {
        uint64_t slot = tab + (uint64_t)s * 0x50;
        if (!in_window(slot, 0x24)) break;
        int layers = (int)ld32(slot + 0x20);
        if (layers > 4) layers = 4;
        for (int l = 0; l < layers; l++) {
            uint64_t obj = f(as, (uint64_t)s, (uint64_t)l);
            if (!in_window(obj, 0x10)) continue;
            uint64_t name = ld64(obj + 8);
            if (!in_window(name, 1)) continue;
            const char *nm = (const char *)(uintptr_t)name;
            if (s == 0 && l == 0 && main_as && main_cap) snprintf(main_as, main_cap, "%s", nm);
            if (o + 8 < cap) o += (size_t)snprintf(all + o, cap - o, "%d.%d=%s ", s, l, nm);
        }
    }
}

static uint64_t coop_mono_ns(void) {
    struct timespec ts;
    return clock_gettime(CLOCK_MONOTONIC, &ts) ? 0 : (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

// ---- V3 动作树（SWCA）的输入表读写（参考 SavageWind-Coop runtime/coop/astree.inc） ----
#define ASIN_KINDS 67
#define ASIN_MAP 0xf0ull
static uint64_t asin_holder(uint64_t actor) {
    if (!in_window(actor, 0x570)) return 0;
    uint64_t h = ld64(actor + ACTOR_AS);
    if (!in_window(h, 0xf8)) return 0;
    uint64_t slots = ld64(h + 0xe8);
    return in_window(slots, 8) ? h : 0;
}
static uint64_t asin_slot(uint64_t h, int kind) {
    if (!h || kind < 0 || kind >= ASIN_KINDS) return 0;
    int8_t m = *(volatile int8_t *)(uintptr_t)(h + ASIN_MAP + (uint64_t)kind);
    if (m < 0) return 0;
    uint32_t n = ld32(h + 0xe0);
    uint64_t arr = ld64(h + 0xe8);
    uint64_t slot = arr + (uint64_t)((uint32_t)m < n ? (uint32_t)m : 0) * 8;
    return in_window(slot, 8) ? slot : 0;
}
static const char *asin_str(uint64_t slot) {
    uint64_t o = slot ? ld64(slot) : 0;
    if (!in_window(o, 0x18)) return "";
    uint64_t p = ld64(o + 8);
    return in_window(p, 1) ? (const char *)(uintptr_t)p : "";
}
static void asin_set_str(uint64_t slot, const char *s) {
    uint64_t o = slot ? ld64(slot) : 0;
    if (!in_window(o, 0x18)) return;
    uint64_t p = ld64(o + 8);
    int cap = (int)ld32(o + 0x10);
    if (!in_window(p, 1) || cap <= 0) return;
    size_t n = strlen(s);
    if (n > (size_t)cap - 1) n = (size_t)cap - 1;
    if (!in_window(p, n + 1)) return;
    memcpy((void *)(uintptr_t)p, s, n);
    *(volatile char *)(uintptr_t)(p + n) = 0;
}
static uint64_t as_layer_rec(uint64_t actor, int s, int l) {
    if (!in_window(actor + ACTOR_AS, 8)) return 0;
    uint64_t as = ld64(actor + ACTOR_AS);
    if (!in_window(as, 0xc0)) return 0;
    int slots = (int)ld32(as + 0xb8);
    if (s < 0 || s >= slots) return 0;
    uint64_t sl = ld64(as + 0xc0);
    if (!in_window(sl + (uint64_t)s * 0x50, 0x50)) return 0;
    sl += (uint64_t)s * 0x50;
    int layers = (int)ld32(sl + 0x20);
    if (l < 0 || l >= layers) return 0;
    uint64_t arr = ld64(sl + 0x28);
    if (!in_window(arr, 8)) return 0;
    uint64_t rec = arr + (uint64_t)l * 0x98;
    return in_window(rec, 0x20) ? rec : 0;
}
static const char *as_layer_name(uint64_t rec) {
    if (!rec || !ld64(rec + 0x18)) return "";
    uint64_t res = ld64(rec);
    if (!in_window(res, 0x18)) return "";
    uint64_t n = ld64(res + 0x10);
    return in_window(n, 1) ? (const char *)(uintptr_t)n : "";
}
// 层实例的时间对象（参考 astree.inc as_layer_time）：instance vfunc +200 (inst, res, 0x14a4d3c(res))。
// +4 当前帧、+0x14 结束帧；0 = 没有实例或取不到。
static uint64_t as_layer_time(uint64_t main, uint64_t rec) {
    uint64_t inst = rec ? ld64(rec + 0x18) : 0, res = rec ? ld64(rec) : 0;
    if (!in_window(inst, 8) || !in_window(res, 0x18)) return 0;
    uint64_t vt = ld64(inst);
    if (!in_window(vt, 0xd0)) return 0;
    uint64_t fn = ld64(vt + 200);
    if (!(fn >= main && fn < main + 0x3000000ull)) return 0;
    uint64_t (*ctx_fn)(uint64_t) = (uint64_t (*)(uint64_t))(uintptr_t)(main + A_AS_RES_CTX);
    uint64_t ctx = ctx_fn(res);
    uint64_t (*t_fn)(uint64_t, uint64_t, uint64_t) = (uint64_t (*)(uint64_t, uint64_t, uint64_t))(uintptr_t)fn;
    uint64_t t = t_fn(inst, res, ctx);
    return in_window(t, 8) ? t : 0;
}

// 动作树的 ELink 效果集属性（协议 39，18 个；参考 coop/avatarfx.inc fx_fill / fx_write）。
static const char *const FX_PROP_NAMES[S2A_COOP_FX_PROPS] = {
    "サブマテリアル", "パラセイル中の高度", "マテリアル", "モデル表示状態", "上昇気流", "受けている風の上向きの強さ",
    "受ける風の強さ", "地面の濡れ具合", "垂直速度", "壁登り角度", "水マテリアル", "水平速度", "深さ(Rea)", "滝の中",
    "濡れ具合", "状態", "盾サーフィン時の盾角度", "速度",
};
static const int FX_TYPE_FLOAT = 2;
typedef struct { uint64_t ui; int idx[S2A_COOP_FX_PROPS]; int type[S2A_COOP_FX_PROPS]; int found; } fx_prop_map;
#define XL_ELINK_OFF 0x48ull
static uint64_t fx_user(uint64_t actor) {
    if (!in_window(actor + 0x568, 8)) return 0;
    uint64_t lh = ld64(actor + 0x568), ui = in_window(lh, 0x50) ? ld64(lh + XL_ELINK_OFF) : 0;
    if (!in_window(ui, 0x78)) return 0;
    uint64_t tb = ld64(ui + 0x30), vals = ld64(ui + 0x70);
    return in_window(tb, 0x50) && in_window(vals, 4) ? ui : 0;
}
static int fx_map_get(uint64_t actor, fx_prop_map *m, const char *who) {
    uint64_t ui = fx_user(actor);
    if (!ui) return 0;
    if (m->ui == ui) return m->found > 0;
    memset(m, 0, sizeof *m);
    m->ui = ui;
    uint64_t tb = ld64(ui + 0x30), defs = ld64(tb + 0x48);
    unsigned n = ld32(tb + 0x44) & 0xffff;
    for (int i = 0; i < (int)S2A_COOP_FX_PROPS; i++) m->idx[i] = -1;
    if (in_window(defs, 8)) {
        for (unsigned j = 0; j < n && j < 256; j++) {
            uint64_t d = ld64(defs + (uint64_t)j * 8);
            if (!in_window(d, 0x64)) continue;
            uint64_t nm = ld64(d + 0x10);
            if (!in_window(nm, 1)) continue;
            for (int i = 0; i < (int)S2A_COOP_FX_PROPS; i++)
                if (m->idx[i] < 0 && !strcmp((const char *)(uintptr_t)nm, FX_PROP_NAMES[i])) {
                    m->idx[i] = (int)j, m->type[i] = (int)ld32(d + 0x60), m->found++;
                    break;
                }
        }
    }
    LOG("coop fx: %s 效果集 %#llx 找到 %d/%u 个属性（共 %u 个定义）", who, (unsigned long long)ui, m->found,
        (unsigned)S2A_COOP_FX_PROPS, n);
    return m->found > 0;
}
static void fx_fill(uint64_t pa, s2a_coop_as_tree *t) {
    static fx_prop_map m;
    if (!fx_map_get(pa, &m, "player")) return;
    uint64_t vals = ld64(m.ui + 0x70);
    for (unsigned i = 0; i < S2A_COOP_FX_PROPS; i++) {
        int k = m.idx[i];
        if (k < 0) continue;
        uint32_t v = ld32(vals + (uint64_t)k * 4);
        if (m.type[i] == FX_TYPE_FLOAT) {
            float f;
            memcpy(&f, &v, 4);
            if (!isfinite(f) || fabsf(f) > 1000000.0f) v = 0;
        } else if ((int32_t)v < -100000 || (int32_t)v > 100000) {
            v = 0;
        }
        t->fx[i] = v;
        t->fx_mask |= 1u << i;
    }
    if (t->fx_mask) t->flags |= S2A_COOP_ASTREE_FX;
}
static void fx_write(uint64_t actor, const s2a_coop_as_tree *t) {
    if (!(t->flags & S2A_COOP_ASTREE_FX) || !t->fx_mask) return;
    static fx_prop_map m;
    if (!fx_map_get(actor, &m, "avatar")) return;
    uint64_t vals = ld64(m.ui + 0x70), dirty = 0;
    for (unsigned i = 0; i < S2A_COOP_FX_PROPS; i++) {
        int k = m.idx[i];
        if (k < 0 || !((t->fx_mask >> i) & 1u)) continue;
        uint32_t v = t->fx[i];
        if (m.type[i] == FX_TYPE_FLOAT) {
            float f;
            memcpy(&f, &v, 4);
            if (!isfinite(f)) continue;
        }
        if (ld32(vals + (uint64_t)k * 4) != v) {
            *(volatile uint32_t *)(uintptr_t)(vals + (uint64_t)k * 4) = v;
            dirty |= 1ull << (k & 63);
        }
    }
    if (dirty) st64(m.ui + 0x68, ld64(m.ui + 0x68) | dirty);
}

// PauseMenuPlayer actor（进食动画在菜单里的那个 Link）：按 proc unit 环形链表找。
static int proc_alive(uint64_t a) {
    if (!a || !in_window(a, 0x400)) return 0;
    uint64_t u = ld64(a + PROC_UNIT);
    if (!in_window(u, 0x50)) return 0;
    return ld32(u + UNIT_ID) == ld32(a + PROC_ID) && ld64(u + UNIT_ACTOR) == a &&
           *(volatile uint8_t *)(uintptr_t)(a + PROC_STATE) != 3;
}
static uint64_t find_actor_name(uint64_t pa, const char *want) {
    uint64_t start = in_window(pa + PROC_UNIT, 8) ? ld64(pa + PROC_UNIT) : 0;
    if (!in_window(start, 0x60)) return 0;
    uint64_t unit_vt = ld64(start), u = start;
    for (unsigned step = 0; step < 8192 && in_window(u, 0x60); step++) {
        uint64_t next = ld64(u + UNIT_NODE + 8);
        uint64_t a = ld64(u) == unit_vt ? ld64(u + UNIT_ACTOR) : 0;
        if (proc_alive(a) && in_window(a + 0x1c, 64)) {
            const char *n = (const char *)(uintptr_t)(a + 0x1c);
            if (!strncmp(n, want, 63) && memchr(n, 0, 64)) return a;
        }
        if (!in_window(next, 8)) break;
        u = next - UNIT_NODE;
        if (u == start) break;
    }
    return 0;
}

// 进食（协议 81）：菜单 Link（PauseMenuPlayer）的 UseItem 选择器决定 EatFood/EatDish/... 的 case；
// 每次新一次使用递增 eat_seq，菜单关闭/停止进食后 eat=0。
static const char *const EAT_CASE[8] = {"", "EatFood", "EatCookingDish", "EatCookingSkewer", "EatBizarre",
                                       "EatTooHard", "Drink", "UseFairy"};
static const char *const EAT_BODY[8] = {"", "CoopEatFood", "CoopEatDish", "CoopEatSkewer", "CoopEatBizarre",
                                        "CoopEatHard", "CoopEatDrink", "CoopEatFairy"};
static const char *const EAT_FACE[8] = {"", "CoopXFaceEatFood", "CoopXFaceEatDish", "CoopXFaceEatSkewer",
                                        "CoopXFaceEatBizarre", "CoopXFaceEatHard", "CoopXFaceEatDrink",
                                        "CoopXFaceEatFairy"};
static struct {
    uint64_t actor, scan_ns;
    uint8_t seq, kind;
    int eating;
    float frame;
} g_eat_tx;
static void eat_publish(uint64_t main, uint64_t pa, s2a_coop_as_tree *t, int paused) {
    t->eat = 0;
    t->eat_seq = g_eat_tx.seq;
    if (!paused) {
        if (g_eat_tx.eating) LOG("coop eat: 菜单关闭（停止进食）");
        g_eat_tx.eating = 0;
        return;
    }
    if (!proc_alive(g_eat_tx.actor)) g_eat_tx.actor = 0;
    uint64_t now = coop_mono_ns();
    if (!g_eat_tx.actor) {
        if (g_eat_tx.scan_ns && now < g_eat_tx.scan_ns) { g_eat_tx.eating = 0; return; }
        g_eat_tx.scan_ns = now + 500000000ull;
        g_eat_tx.actor = find_actor_name(pa, "PauseMenuPlayer");
        if (!g_eat_tx.actor) { g_eat_tx.eating = 0; return; }
        LOG("coop eat: 找到菜单 Link %#llx", (unsigned long long)g_eat_tx.actor);
    }
    uint64_t a = g_eat_tx.actor, use = 0;
    for (int sl = 0; sl < (int)S2A_COOP_AS_SLOTS && !use; sl++)
        for (int la = 0; la < (int)S2A_COOP_AS_LAYERS; la++) {
            uint64_t rec = as_layer_rec(a, sl, la);
            if (!strcmp(as_layer_name(rec), "UseItem")) { use = rec; break; }
        }
    if (!use) {
        if (g_eat_tx.eating) LOG("coop eat: 菜单 Link 停止进食");
        g_eat_tx.eating = 0;
        return;
    }
    const char *cs = asin_str(asin_slot(asin_holder(a), 62));
    int kind = 0;
    for (int k = 1; k <= 7; k++) if (!strcmp(cs, EAT_CASE[k])) kind = k;
    if (!kind) kind = 1;
    float fr = -1;
    uint64_t tm = as_layer_time(main, use);
    if (tm) memcpy(&fr, (const void *)(uintptr_t)(tm + 4), 4);
    if (!isfinite(fr)) fr = -1;
    if (!g_eat_tx.eating || kind != g_eat_tx.kind || (fr >= 0 && g_eat_tx.frame > fr + 2.0f)) {
        g_eat_tx.seq++;
        g_eat_tx.kind = (uint8_t)kind;
        LOG("coop eat: 菜单 Link 进食 %s（第 %u 次）", EAT_CASE[kind], g_eat_tx.seq);
    }
    g_eat_tx.eating = 1;
    g_eat_tx.frame = fr;
    t->eat = (uint8_t)kind;
    t->eat_seq = g_eat_tx.seq;
}

// 冠军能力（协议 89）：玩家计数器 / 计时器变化 → 持久效果位 + 2-bit 使用计数（champ 字段）。
static uint64_t elink_live_effect(uint64_t h) {
    if (!h || !in_window(h, 0x18)) return 0;
    uint64_t fx = ld64(h);
    if (!in_window(fx, 0x198)) return 0;
    return ld32(fx + 0x20) == ld32(h + 8) ? fx : 0;
}
static const unsigned CHAMP_HELD_OFF[4] = {0x2350, 0x2360, 0x2370, 0x2380};
static struct {
    uint64_t pa, rev_start_ns;
    int frames;
    int32_t urb_n, dar_n, rev_n;
    float urb_t, dar_t, rev_t, mip_t;
    uint8_t launch;
    uint8_t use[4], break_lv;
} g_champ_tx;
static float read_f32(uint64_t a, int *ok) {
    *ok = 0;
    if (!in_window(a, 4)) return 0;
    float f;
    memcpy(&f, (const void *)(uintptr_t)a, 4);
    if (!isfinite(f)) return 0;
    *ok = 1;
    return f;
}
static int champ_counted(int32_t n0, int32_t n1, float t0, float t1) {
    return (n0 > 0 && n1 == n0 - 1) || (isfinite(t0) && isfinite(t1) && t1 > t0 + 30.0f);
}
static void champ_publish(uint64_t pa, s2a_coop_as_tree *t) {
    t->champ = 0;
    if (!(t->flags & S2A_COOP_ASTREE_VALID) || !in_window(pa + 0x1cd0, 8) || !in_window(pa + 0x1e20, 4) ||
        !in_window(pa + 0x2390, 8)) return;
    int ok1 = 0, ok2 = 0, ok3 = 0, ok4 = 0;
    int32_t urb_n = (int32_t)ld32(pa + 0x1cd0), dar_n = (int32_t)ld32(pa + 0x1cd4), rev_n = (int32_t)ld32(pa + 0x1ccc);
    float urb_t = read_f32(pa + 0x1e10, &ok1), dar_t = read_f32(pa + 0x1e04, &ok2),
          rev_t = read_f32(pa + 0x1df8, &ok3), mip_t = read_f32(pa + 0x1e1c, &ok4);
    uint8_t launch = *(volatile uint8_t *)(uintptr_t)(pa + 0x1cbe);
    uint64_t now = coop_mono_ns();
    if (pa != g_champ_tx.pa) {
        g_champ_tx.pa = pa;
        g_champ_tx.frames = 0;
        g_champ_tx.rev_start_ns = 0;
    }
    if (g_champ_tx.frames++ > 120) {
        if (champ_counted(g_champ_tx.urb_n, urb_n, g_champ_tx.urb_t, urb_t)) g_champ_tx.use[0] = (uint8_t)((g_champ_tx.use[0] + 1) & 3);
        if (champ_counted(g_champ_tx.dar_n, dar_n, g_champ_tx.dar_t, dar_t)) {
            g_champ_tx.use[3] = (uint8_t)((g_champ_tx.use[3] + 1) & 3);
            g_champ_tx.break_lv = (uint8_t)(g_champ_tx.dar_n >= 1 && g_champ_tx.dar_n <= 3 ? g_champ_tx.dar_n : 1);
        }
        if (ok4 && isfinite(g_champ_tx.mip_t) && mip_t > g_champ_tx.mip_t + 30.0f)
            g_champ_tx.use[1] = (uint8_t)((g_champ_tx.use[1] + 1) & 3);
        if (champ_counted(g_champ_tx.rev_n, rev_n, g_champ_tx.rev_t, rev_t)) g_champ_tx.rev_start_ns = now;
        if (g_champ_tx.rev_start_ns && ((launch && !g_champ_tx.launch) || now - g_champ_tx.rev_start_ns > 2000000000ull)) {
            g_champ_tx.rev_start_ns = 0;
            g_champ_tx.use[2] = (uint8_t)((g_champ_tx.use[2] + 1) & 3);
        }
    }
    g_champ_tx.urb_n = urb_n, g_champ_tx.dar_n = dar_n, g_champ_tx.rev_n = rev_n;
    g_champ_tx.urb_t = ok1 ? urb_t : 0, g_champ_tx.dar_t = ok2 ? dar_t : 0,
    g_champ_tx.rev_t = ok3 ? rev_t : 0, g_champ_tx.mip_t = ok4 ? mip_t : 0;
    g_champ_tx.launch = launch;
    uint16_t v = 0;
    for (int i = 0; i < 4; i++)
        if (elink_live_effect(pa + CHAMP_HELD_OFF[i])) v |= (uint16_t)(1u << i);
    if (v & 0x2u) {
        if (dar_n >= 1 && dar_n <= 3) v |= (uint16_t)((unsigned)dar_n << 4);
        else v &= (uint16_t)~0x2u;
    }
    v |= (uint16_t)((g_champ_tx.break_lv & 3) << 6);
    for (int k = 0; k < 4; k++) v |= (uint16_t)((g_champ_tx.use[k] & 3) << (8 + 2 * k));
    unsigned n = (v & 0x30u) >> 4;
    if (((v & 0x2u) ? n < 1 : n != 0)) v = 0;
    t->champ = v;
}

static const char *tree_family_idle(const char *n) {
    if (!strncmp(n, "WaterDive", 9)) return "Fall";
    if (!strncmp(n, "Swim", 4)) return "SwimWait";
    if (!strncmp(n, "Climb", 5) || !strncmp(n, "WallOff", 7)) return "ClimbWait";
    if (!strncmp(n, "Ladder", 6)) return "LadderWait";
    if (!strncmp(n, "Squat", 5)) return "SquatWait";
    if (!strncmp(n, "Jump", 4) || strstr(n, "Fall") || !strncmp(n, "SkyDive", 7) || !strncmp(n, "Parashawl", 9)) return "Fall";
    return "Wait";
}
// 游戏暂停（菜单/背包/地图：pause_state != 0，1.9.0 地址 main+A_PAUSE_STATE）时发 idle 姿态（参考 astree_settle）；
// 菜单打开时还在播的一次性 AS 在恢复后改发本家族 idle（NORESUME），避免接收端重新播一遍。
static int tree_local_paused(uint64_t main) {
    return in_window(main + A_PAUSE_STATE, 4) && ld32(main + A_PAUSE_STATE) != 0;
}
static void tree_pause_publish(uint64_t main, s2a_coop_as_tree *t) {
    static int was_paused;
    static uint16_t nores_as;
    static uint8_t nores_seq;
    int paused = tree_local_paused(main) && (t->flags & S2A_COOP_ASTREE_VALID);
    if (paused != was_paused) LOG("coop tree: 游戏%s", paused ? "暂停（菜单/地图）：发送 idle 姿态" : "恢复运行");
    if (paused && !was_paused) {
        const char *n0 = t->as[0] ? s2a_coop_astree_name(t->as[0]) : "";
        bool oneshot = n0[0] && strcmp(tree_family_idle(n0), n0) && !strstr(n0, "Wait") && !strstr(n0, "Move") &&
                       strncmp(n0, "Climb", 5) && strncmp(n0, "Swim", 4) && strncmp(n0, "Ladder", 6) &&
                       !strstr(n0, "Fall") && strncmp(n0, "Parashawl", 9) && strncmp(n0, "Horse", 5) &&
                       strncmp(n0, "Squat", 5);
        nores_as = oneshot ? t->as[0] : 0;
        nores_seq = t->seq[0];
    }
    if (!paused && nores_as) {
        if (t->as[0] != nores_as || t->seq[0] != nores_seq) {
            nores_as = 0;
        } else {
            const char *idle = tree_family_idle(s2a_coop_astree_name(nores_as));
            int ii = s2a_coop_astree_index_name(idle);
            if (ii) {
                LOG("coop tree: %s 在菜单后仍在播：改发 %s（NORESUME）", s2a_coop_astree_name(nores_as), idle);
                for (int l = 0; l < 2; l++) t->as[l * 3] = (uint16_t)ii, t->seq[l * 3] = 0;
                if (t->as[2 * 3] == nores_as) t->as[2 * 3] = 0, t->seq[2 * 3] = 0;
            }
        }
    }
    was_paused = paused;
    if (!paused) return;
    const char *n0 = t->as[0] ? s2a_coop_astree_name(t->as[0]) : "";
    const char *idle = "Wait";
    if (!n0[0] || !strncmp(n0, "Wait", 4) || !strncmp(n0, "Dead", 4) || !strncmp(n0, "Die", 3) ||
        !strncmp(n0, "Horse", 5) || !strncmp(n0, "Parashawl", 9) || !strcmp(n0, "Fall") ||
        !strcmp(n0, "SwimWait") || !strcmp(n0, "ClimbWait")) idle = n0;
    else if (!strncmp(n0, "Swim", 4) || !strncmp(n0, "WaterDive", 9)) idle = "SwimWait";
    else if (!strncmp(n0, "Climb", 5) || !strncmp(n0, "WallOff", 7)) idle = "ClimbWait";
    else if (!strncmp(n0, "Ladder", 6)) idle = "LadderWait";
    else if (!strncmp(n0, "Squat", 5)) idle = "SquatWait";
    else if (!strncmp(n0, "Jump", 4) || strstr(n0, "Fall") || !strncmp(n0, "SkyDive", 7)) idle = "Fall";
    uint16_t body = (n0[0] && !strcmp(idle, n0)) ? t->as[0] : (uint16_t)s2a_coop_astree_index_name(idle);
    if (!body) return;
    if (!strcmp(idle, "Wait")) {   // 菜单姿态：举起希卡石（参考 PAUSE_PAD / SLATEPOSE）
        uint16_t pad = (uint16_t)s2a_coop_astree_index_name("ItemScopeReady");
        if (pad) body = pad;
    }
    uint16_t face_keep[3];
    for (int l = 0; l < 3; l++) face_keep[l] = t->as[3 * 3 + l];
    uint16_t skin = t->as[4 * 3];
    for (int i = 0; i < (int)S2A_COOP_ASTREE_N; i++) t->as[i] = 0;
    t->as[0] = t->as[3] = body;
    t->as[9] = (uint16_t)s2a_coop_astree_index_name("FaceDefault");
    if (face_keep[0]) for (int l = 0; l < 3; l++) t->as[9 + l] = face_keep[l];
    t->as[12] = skin;
    for (int i = 0; i < 5; i++) t->f[i] = 0;
    memset(t->vel, 0, sizeof t->vel);
}

// 本机玩家 → 动作树（eat/champ 留 0，fx 由 fx_fill 填）。
static int local_astree_build(uint64_t main, uint64_t pa, s2a_coop_as_tree *t) {
    uint64_t h = asin_holder(pa);
    if (!h) return 0;
    memset(t, 0, sizeof *t);
    t->normal[1] = 1.0f;
    for (unsigned i = 0; i < S2A_COOP_ASIN_FLOATS; i++) {
        uint64_t sl = asin_slot(h, s2a_coop_astree_float_kinds[i]);
        float f = 0;
        if (sl) memcpy(&f, (const void *)(uintptr_t)sl, 4);
        t->f[i] = isfinite(f) && fabsf(f) <= 100000.0f ? f : 0;
    }
    uint64_t sl = asin_slot(h, 21), v = sl ? ld64(sl) : 0;
    if (in_window(v, 12)) {
        float n[3];
        memcpy(n, (const void *)(uintptr_t)v, 12);
        if (isfinite(n[0]) && isfinite(n[1]) && isfinite(n[2]) && fabsf(n[0]) <= 2 && fabsf(n[1]) <= 2 && fabsf(n[2]) <= 2)
            memcpy(t->normal, n, 12);
    }
    sl = asin_slot(h, 66), v = sl ? ld64(sl) : 0;
    if (in_window(v, 8)) t->bools = ld64(v);
    int ci = (sl = asin_slot(h, 42)) ? (int)ld32(sl) : 0;
    int co = (sl = asin_slot(h, 43)) ? (int)ld32(sl) : 0;
    t->charge = (int16_t)(ci < -1000 ? -1000 : ci > 1000 ? 1000 : ci);
    t->combo = (int16_t)(co < -1000 ? -1000 : co > 1000 ? 1000 : co);
    static char last_str[S2A_COOP_ASIN_STRS][48];
    static uint8_t str_idx[S2A_COOP_ASIN_STRS];
    for (unsigned i = 0; i < S2A_COOP_ASIN_STRS; i++) {
        const char *s = asin_str(asin_slot(h, s2a_coop_astree_str_kinds[i]));
        if (strncmp(s, last_str[i], sizeof last_str[i])) {
            snprintf(last_str[i], sizeof last_str[i], "%.47s", s);
            str_idx[i] = (uint8_t)s2a_coop_astree_index_string(last_str[i]);
        }
        t->str[i] = str_idx[i];
    }
    if (in_window(pa + 0x400, 12)) {
        float vel[3];
        memcpy(vel, (const void *)(uintptr_t)(pa + 0x400), 12);
        for (int i = 0; i < 3; i++) t->vel[i] = isfinite(vel[i]) && fabsf(vel[i]) <= 20.0f ? vel[i] : 0;
    }
    static char last_as[S2A_COOP_ASTREE_N][64];
    static uint16_t as_idx[S2A_COOP_ASTREE_N];
    static uint8_t seq[S2A_COOP_ASTREE_N];
    static uint64_t inst_last[S2A_COOP_ASTREE_N], time_last[S2A_COOP_ASTREE_N];
    static float frame_last[S2A_COOP_ASTREE_N];
    for (unsigned i = 0; i < S2A_COOP_ASTREE_N; i++) {
        uint64_t rec = as_layer_rec(pa, (int)(i / S2A_COOP_AS_LAYERS), (int)(i % S2A_COOP_AS_LAYERS));
        const char *n = as_layer_name(rec);
        uint64_t inst = rec ? ld64(rec + 0x18) : 0;
        uint64_t tm = 0;
        float fr = -1;
        if (inst && as_idx[i] && (tm = as_layer_time(main, rec)) != 0) {
            memcpy(&fr, (const void *)(uintptr_t)(tm + 4), 4);
            if (!isfinite(fr)) fr = -1;
        }
        if (strncmp(n, last_as[i], sizeof last_as[i])) {
            snprintf(last_as[i], sizeof last_as[i], "%.63s", n);
            as_idx[i] = (uint16_t)s2a_coop_astree_index_name(last_as[i]);
        } else if (as_idx[i] && inst && ((inst != inst_last[i] && inst_last[i]) ||
                   (tm && time_last[i] && tm != time_last[i] && fr >= 0 && fr <= 1.6f && frame_last[i] > fr + 0.5f))) {
            if (++seq[i] == 0) seq[i] = 1;
        }
        inst_last[i] = inst, time_last[i] = tm, frame_last[i] = fr;
        t->as[i] = as_idx[i];
        t->seq[i] = seq[i];
    }
    // 骑射的身体扭转帧（层 0.1 AimHorseLower*）与旋转蓄力等级（player+0x1f94）
    {
        uint64_t rec = as_layer_rec(pa, 0, 1);
        const char *an = as_layer_name(rec);
        if (!strncmp(an, "AimHorseLower", 13)) {
            uint64_t tm = as_layer_time(main, rec);
            float fr = -1;
            if (tm) memcpy(&fr, (const void *)(uintptr_t)(tm + 4), 4);
            unsigned v = isfinite(fr) && fr >= 0 && fr < 1000 ? 1 + (unsigned)(fr * 64 + 0.5f) : 0;
            t->horse_aim[0] = (uint8_t)v, t->horse_aim[1] = (uint8_t)(v >> 8);
        }
        const char *cn = as_layer_name(as_layer_rec(pa, 0, 0));
        if (!strncmp(cn, "CutCharge", 9) && in_window(pa + 0x1f94, 4)) {
            int lv = (int)ld32(pa + 0x1f94);
            t->charge_lv = (uint8_t)(lv >= 0 && lv <= 2 ? lv : 0);
        }
    }
    t->flags = S2A_COOP_ASTREE_VALID;
    tree_pause_publish(main, t);
    eat_publish(main, pa, t, tree_local_paused(main));
    champ_publish(pa, t);
    return 1;
}

static void astree_write_inputs(uint64_t actor, const s2a_coop_as_tree *t) {
    uint64_t h = asin_holder(actor);
    if (!h) return;
    for (unsigned i = 0; i < S2A_COOP_ASIN_FLOATS; i++) {
        uint64_t sl = asin_slot(h, s2a_coop_astree_float_kinds[i]);
        if (sl) memcpy((void *)(uintptr_t)sl, &t->f[i], 4);
    }
    uint64_t sl = asin_slot(h, 21), v = sl ? ld64(sl) : 0;
    if (in_window(v, 12)) memcpy((void *)(uintptr_t)v, t->normal, 12);
    sl = asin_slot(h, 66), v = sl ? ld64(sl) : 0;
    if (in_window(v, 8)) st64(v, t->bools);
    if ((sl = asin_slot(h, 42))) *(volatile int32_t *)(uintptr_t)sl = t->charge;
    if ((sl = asin_slot(h, 43))) *(volatile int32_t *)(uintptr_t)sl = t->combo;
    for (unsigned i = 0; i < S2A_COOP_ASIN_STRS; i++)
        if (t->str[i] < S2A_COOP_AS_STRING_COUNT) {
            sl = asin_slot(h, s2a_coop_astree_str_kinds[i]);
            if (sl) asin_set_str(sl, s2a_coop_astree_string(t->str[i]));
        }
    if (in_window(actor + 0x400, 12)) memcpy((void *)(uintptr_t)(actor + 0x400), t->vel, 12);
}

// 对端替身的本体 / 装备 / 护甲替身（V2/V3）：装备 actor 名按参考 avatar.inc gear_puppet/armor_puppet；
// 武器/盾/弓/希卡石按对端发来的骨骼 + 相对矩阵摆到本体骨骼上；护甲替身跟本体同矩阵、同动作并隐藏本体被挡住的部分。
typedef struct { uint64_t holder; uint32_t id; uint64_t generation; } pose_identity;
typedef struct {
    uint64_t actor;
    char name[48];
    int frames;
    bool pose_ready;
    float upper_saved, lower_saved;
    pose_identity pose;
} av_pup;
static av_pup g_gear_pup[6], g_armor_pup[3], g_held_pup[S2A_COOP_HELD_ITEMS];
static float g_upper_saved, g_lower_saved;
static pose_identity g_body_pose;
typedef struct {
    const char *weapon;
    bool turn;
} grip_input;
static grip_input g_grip;
static uint64_t g_pup_gap_ns;
static char g_outfit_key[256];

static int av_pup_alive(uint64_t a) {
    return a && in_window(a, 0x400) && *(volatile uint8_t *)(uintptr_t)(a + PROC_STATE) != 3;
}
static void av_pup_drop(uint64_t main, av_pup *p) {
    if (p->actor && av_pup_alive(p->actor)) {
        fn2_t del = (fn2_t)(uintptr_t)(main + A_DELETE_ACTOR);
        del(p->actor, 0);
    }
    *p = (av_pup){0};
}
static uint64_t create_actor_now(uint64_t main, const char *name, const float pos[3]) {
    uint64_t m = g_p2_mem;
    if (!m) return 0;
    uint64_t params = m + 0x40, key = m + 0x140, vpos = m + 0x160, nm = m + 0x180;
    snprintf((char *)(uintptr_t)nm, 0x100, "%s", name);
    uint64_t cslot = ld64(main + A_CREATOR_SLOT), creator = in_window(cslot, 8) ? ld64(cslot) : 0;
    uint64_t h = ld64(main + A_HEAPS_SLOT);
    h = in_window(h, 8) ? ld64(h) : 0;
    uint64_t heap = in_window(h, 0x30) ? ld64(h + 0x28) : 0;
    uint64_t pv = ld64(main + A_PARAMS_VT_SLOT) + 0x10, sv = ld64(main + A_SAFESTRING_VT_SLOT) + 0x10;
    if (!in_window(creator, 8) || !in_window(heap, 8) || !in_window(pv, 8) || !in_window(sv, 8)) return 0;
    st64(params, pv);
    st64(params + 8, 0);
    fn4_t params_init = (fn4_t)(uintptr_t)(main + A_PARAMS_INIT);
    params_init(params + 0x10, 0, 0, 0);
    st64(key, sv);
    st64(key + 8, main + A_KEY_POS);
    memcpy((void *)(uintptr_t)vpos, pos, 12);
    fn6_t params_add = (fn6_t)(uintptr_t)(main + A_PARAMS_ADD);
    params_add(params + 0x10, vpos, key, 12, 4, 0);
    fn6_t create_now = (fn6_t)(uintptr_t)(main + A_CREATE_NOW);
    return create_now(creator, nm, heap, params, 0, 0);
}
static void outfit_apply(uint64_t main) {
    uint64_t mc = in_window(g_p2_actor + ACTOR_MODEL, 8) ? ld64(g_p2_actor + ACTOR_MODEL) : 0;
    if (!in_window(mc, 8) || !in_window(ld64(main + A_MATERIAL_GROUPS_ARG), 8)) return;
    fn4_t groups = (fn4_t)(uintptr_t)(main + A_MATERIAL_GROUPS);
    groups(ld64(main + A_MATERIAL_GROUPS_ARG), mc, 0, 1);
    char key[256];
    size_t o = 0;
    key[0] = 0;
    for (int i = 0; i < 3; i++) {
        av_pup *p = &g_armor_pup[i];
        if (!p->actor || !av_pup_alive(p->actor)) continue;
        uint64_t am = ld64(p->actor + ACTOR_MODEL);
        if (!in_window(am, 8)) continue;
        groups(ld64(main + A_MATERIAL_GROUPS_ARG), mc, am, 0);
        if (o + 1 < sizeof key) o += (size_t)snprintf(key + o, sizeof key - o, "%s%s", o ? "," : "", p->name);
    }
    if (strcmp(key, g_outfit_key)) {
        snprintf(g_outfit_key, sizeof g_outfit_key, "%s", key);
        LOG("coop avatar outfit hide: %s", key[0] ? key : "-");
    }
}
// 四元数 x y z w + 位置 → 行优先 3×4 矩阵（参考 coop/coop_common.h quat_mtx）。
static void quat_to_mtx(const float q[4], const float p[3], float m[12]) {
    float x = q[0], y = q[1], z = q[2], w = q[3];
    float r[12] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), p[0],
                   2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), p[1],
                   2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), p[2]};
    memcpy(m, r, sizeof r);
}
static bool avatar_as_ready(uint64_t actor) {
    // 1.9.0 同步创建返回时已有 AS 槽表，但 PROC_STATE 仍为 0。此时播放的实例在
    // 首次更新时会被清掉。本体和每件护甲分别等自己的初始化结束。
    if (!av_pup_alive(actor) || !*(volatile uint8_t *)(uintptr_t)(actor + PROC_STATE)) return false;
    return asin_holder(actor) && as_layer_rec(actor, 0, 0) && as_layer_rec(actor, 1, 0);
}
static bool armor_animating(int i) {
    return g_armor_pup[i].pose_ready && av_pup_alive(g_armor_pup[i].actor);
}

static bool pose_layer_is(uint64_t actor, int slot, int layer, const char *expected) {
    const char *name = as_layer_name(as_layer_rec(actor, slot, layer));
    size_t n = strlen(expected) + 1;
    return in_window((uintptr_t)name, n) && !memcmp(name, expected, n);
}

static bool bow_layers(uint64_t actor) {
    uint64_t rec = as_layer_rec(actor, 0, 1);
    return pose_layer_is(actor, 1, 1, "BowCharge") && pose_layer_is(actor, 0, 0, "WaitAttention") &&
           (g_grip.turn ? pose_layer_is(actor, 0, 1, "TurnAttention") : rec && !ld64(rec + 0x18));
}

// 1.9.0 通用骨骼修饰器（aim.inc）。动画结束后由游戏应用，每个 actor 有自己的链表。
// 使用装载器参数页的 [0x1000,0x4000)，名字和 SafeString 与节点同寿命。
#ifndef A_BMOD_CTOR
#define A_BMOD_CTOR 0x10966ccull
#define A_BMOD_NAME 0x1096be4ull
#define A_BMOD_ADD  0x1533770ull
#define A_BMOD_DEL  0x1096e48ull
#endif
typedef struct {
    uint64_t actor, node;
    pose_identity pose;
} bow_binding;
static bow_binding g_bow[4];
static unsigned g_bow_used;

static bool bow_owner(uint64_t actor, const pose_identity *pose) {
    return pose->generation == g_generation && avatar_as_ready(actor) &&
           ld32(actor + PROC_ID) == pose->id && asin_holder(actor) == pose->holder;
}

// 同址换人或场景已回收，不能对新对象摘链。仅中和自己的节点，旧链可能仍持有它。
static void bow_abandon(bow_binding *b) {
    if (!b->actor) return;
    const float identity[12] = {1,0,0,0, 0,1,0,0, 0,0,1,0};
    memcpy((void *)(uintptr_t)(b->node + 0x68), identity, sizeof identity);
    *b = (bow_binding){0};
}

static void bow_remove(uint64_t main, bow_binding *b) {
    if (!b->actor) return;
    if (bow_owner(b->actor, &b->pose)) {
        ((fn2_t)(uintptr_t)(main + A_BMOD_DEL))(b->node, b->actor + 0x4d8);
        b->actor = 0;
    } else bow_abandon(b);
}

static void bow_clear(uint64_t main) {
    for (int i = 0; i < 4; i++) bow_remove(main, &g_bow[i]);
}

static bool bow_bind(uint64_t main, bow_binding *b, uint64_t actor, const pose_identity *pose) {
    if (b->actor && (b->actor != actor || !bow_owner(actor, &b->pose))) bow_remove(main, b);
    if (!bow_owner(actor, pose) || !bow_layers(actor)) {
        bow_remove(main, b);
        return false;
    }
    if (b->actor) return true;
    if (!b->node) {
        if (!g_p2_mem || g_bow_used >= 0x3000 / 0x140) return false;
        uint64_t n = g_p2_mem + 0x1000 + 0x140 * g_bow_used;
        if (!in_window(n, 0x140)) return false;
        ++g_bow_used;
        memset((void *)(uintptr_t)n, 0, 0x140);
        ((void (*)(uint64_t))(uintptr_t)(main + A_BMOD_CTOR))(n);
        memcpy((void *)(uintptr_t)(n + 0x110), "Spine_1", sizeof "Spine_1");
        st64(n + 0x100, ld64(main + A_SAFESTRING_VT_SLOT) + 0x10);
        st64(n + 0x108, n + 0x110);
        ((fn2_t)(uintptr_t)(main + A_BMOD_NAME))(n, n + 0x100);
        b->node = n;
    }
    ((fn3_t)(uintptr_t)(main + A_BMOD_ADD))(actor, b->node, 0);
    if (!*(volatile uint8_t *)(uintptr_t)(b->node + 8)) return false;
    b->actor = actor;
    b->pose = *pose;
    return true;
}

// SWCO 传从躯干指向目标的整度角。1.9.0 站立满弓发端各 38 包，目标 0° / -9° 时
// look 节点俯仰中位 0.902° / -6.762°，偏航符号与目标相反。两点线性估计，仅在这两档量过。
// look 的 D 对应前一帧节点的 Ry(yaw) Rx(-pitch)。通用节点右乘，需换到 Spine_1 局部基。
static bool bow_rotation(uint64_t main, int pitch, int yaw, int flags, float out[12]) {
    float bone[12], inv[12], basis[12], raw[12];
    if (!read_bone_matrix(main, g_p2_actor, "Spine_1", bone) ||
        !mtx_inv((const float *)(uintptr_t)(g_p2_actor + ACTOR_MTX), inv)) return false;
    mtx_mul(inv, bone, basis);
    if (g_bow[0].actor) {
        // 读回已经含上帧的修饰。先撤销，避免反馈到下一帧。
        if (!mtx_inv((const float *)(uintptr_t)(g_bow[0].node + 0x68), inv)) return false;
        mtx_mul(basis, inv, raw);
    } else memcpy(raw, basis, sizeof raw);
    if (!mtx_inv(raw, inv)) return false;
    const float rad = 0.01745329252f;
    float p = flags & 2 ? fmaxf(-70, fminf(50, 0.8515f * pitch + 0.902f)) * rad : 0;
    // 转身时目标在相邻整度间摆动。用两档的共同边界估算这一包，稳定或跨档即用原值。
    // 1.9.0 五局发端的十段满弓，逐段对照前帧 look 节点，偏航均方根误差均降低。
    float heading = (float)yaw;
    int previous;
    if ((flags & 4) && g_grip.turn && g_bow[0].actor == g_p2_actor &&
        s2a_coop_net_remote_prev_yaw(&previous) && abs(previous - yaw) == 1)
        heading = 0.5f * (previous + yaw);
    float y = flags & 4 ? fmaxf(-45, fminf(45, -heading)) * rad : 0;
    float cp = cosf(p), sp = sinf(p), cy = cosf(y), sy = sinf(y);
    float turn[12] = {cy,-sy*sp,sy*cp,0, 0,cp,sp,0, -sy,-cy*sp,cy*cp,0};
    float tmp[12], local[12], q[4];
    mtx_mul(inv, turn, tmp);
    mtx_mul(tmp, raw, local);
    mtx_quat(local, q);
    quat_to_mtx(q, (float[3]){0}, out);   // 只转方向，骨骼原点与缩放不动
    return true;
}

static void bow_tick(uint64_t main) {
    int pitch, yaw, flags;
    float d[12];
    if (!g_pose_started || !g_grip.weapon || strcmp(g_grip.weapon, "WeaponBow") ||
        !s2a_coop_net_remote_aim(&pitch, &yaw, &flags) || !(flags & 1) || !(flags & 6) ||
        !bow_owner(g_p2_actor, &g_body_pose) || !bow_layers(g_p2_actor) ||
        !bow_rotation(main, pitch, yaw, flags, d) ||
        !bow_bind(main, &g_bow[0], g_p2_actor, &g_body_pose)) {
        bow_clear(main);
        return;
    }
    memcpy((void *)(uintptr_t)(g_bow[0].node + 0x68), d, sizeof d);
    for (int i = 0; i < 3; i++) {
        bow_binding *b = &g_bow[1 + i];
        av_pup *a = &g_armor_pup[i];
        if (armor_animating(i) && bow_bind(main, b, a->actor, &a->pose))
            memcpy((void *)(uintptr_t)(b->node + 0x68), d, sizeof d);
        else bow_remove(main, b);
    }
}

// 1.9.0 的 NPC 输入更新会清空 Weapon。只在原函数返回后补当前持握动作的
// kind 44，不重播动作。身份在首次起姿时记录，不能随帧重新认领同址的其他 actor。
static void npc_inputs_updated(uint64_t generation, uint64_t actor) {
    pthread_mutex_lock(&g_frame_lock);
    if (generation == g_active && !g_in_frame && g_grip.weapon && g_pose_started && actor) {
        const pose_identity *pose = actor == g_p2_actor ? &g_body_pose : NULL;
        for (int i = 0; !pose && i < 3; i++)
            if (g_armor_pup[i].actor == actor && g_armor_pup[i].pose_ready)
                pose = &g_armor_pup[i].pose;
        if (pose && avatar_as_ready(actor) && ld32(actor + PROC_ID) == pose->id &&
            asin_holder(actor) == pose->holder) {
            bool match;
            if (!strcmp(g_grip.weapon, "WeaponBow")) {
                match = bow_layers(actor);
            } else {
                match = pose_layer_is(actor, 1, 1, "MoveUpper");
            }
            if (match)
                asin_set_str(asin_slot(pose->holder, 44), g_grip.weapon);
        }
    }
    pthread_mutex_unlock(&g_frame_lock);
}

static void armor_start_pose(uint64_t main, av_pup *p, const s2a_coop_as_tree *tree);
static void pose_weights(uint64_t actor, const char *upper, bool turn, float *upper_saved, float *lower_saved);

static void avatar_puppets_tick(uint64_t main, const s2a_coop_as_tree *tree, const char *upper_as) {
    g_grip = (grip_input){0};
    if (!g_p2_actor || !av_pup_alive(g_p2_actor)) {
        bow_clear(main);
        for (int k = 0; k < 6; k++) av_pup_drop(main, &g_gear_pup[k]);
        for (int i = 0; i < 3; i++) av_pup_drop(main, &g_armor_pup[i]);
        for (int i = 0; i < (int)S2A_COOP_HELD_ITEMS; i++) av_pup_drop(main, &g_held_pup[i]);
        return;
    }
    s2a_coop_equip eq;
    if (!s2a_coop_net_remote_equip(&eq)) {
        bow_clear(main);
        return;
    }
    // 装备只判定手持。变体取本帧 SWCA，即使 AS 序号没变也不沿用上一把。
    // 满弓转身跨周期时 0.1 短暂为空，玩家仍用 WeaponBow 的 36 帧 WaitAttention。
    // 此时只恢复 0.0 的权重。中断 Weapon 回写会切到 48 帧的空手动作。
    if (tree && upper_as && !strcmp(upper_as, "BowCharge") && eq.gear[2].bone == 2 &&
        !strcmp(s2a_coop_astree_string(tree->str[0]), "WeaponBow") &&
        !strcmp(s2a_coop_astree_name(tree->as[0]), "WaitAttention") &&
        (!tree->as[1] || !strcmp(s2a_coop_astree_name(tree->as[1]), "TurnAttention"))) {
        g_grip = (grip_input){"WeaponBow", tree->as[1] != 0};
    } else if (tree && upper_as && !strcmp(upper_as, "MoveUpper") && (eq.gear[0].bone == 1 || eq.gear[0].bone == 7)) {
        const char *weapon = s2a_coop_astree_string(tree->str[0]);
        if (!strcmp(weapon, "WeaponSmallSword") || !strcmp(weapon, "WeaponLargeSword") || !strcmp(weapon, "WeaponSpear"))
            g_grip.weapon = weapon;
    }
    int anim = 0, seq = 0, upper = 0, useq = 0, face = 0;
    s2a_coop_net_remote_anim(&anim, &seq, &upper, &useq, &face);
    const float *am = (const float *)(uintptr_t)(g_p2_actor + ACTOR_MTX);
    float apos[3] = {am[3], am[7], am[11]};
    int gap = 0;
    for (int i = 0; i < 3; i++) {
        av_pup *p = &g_armor_pup[i];
        char want[48];
        if (eq.armor[i][0] && !strncmp(eq.armor[i], "Armor_", 6)) snprintf(want, sizeof want, "Dm_CoopA_%.31s", eq.armor[i]);
        else {
            static const char *const def[3] = {"Dm_CoopA_Armor_Default_Head", "Dm_CoopA_Armor_Default_Upper",
                                               "Dm_CoopA_Armor_Default_Lower"};
            snprintf(want, sizeof want, "%s", def[i]);
        }
        if (p->actor && strcmp(p->name, want)) {
            bow_remove(main, &g_bow[1 + i]);
            av_pup_drop(main, p);
        }
        if (!want[0]) continue;
        if (!p->actor) {
            if (gap || (g_pup_gap_ns && coop_mono_ns() - g_pup_gap_ns < 150000000ull)) continue;
            uint64_t a = create_actor_now(main, want, apos);
            if (!a) continue;
            g_pup_gap_ns = coop_mono_ns(), gap = 1;
            p->actor = a, p->frames = 0;
            snprintf(p->name, sizeof p->name, "%s", want);
            LOG("coop avatar armor %s actor=%#llx", want, (unsigned long long)a);
        }
        if (p->actor) {
            memcpy((void *)(uintptr_t)(p->actor + ACTOR_MTX), (const void *)(uintptr_t)(g_p2_actor + ACTOR_MTX), 48);
            memcpy((void *)(uintptr_t)(p->actor + ACTOR_MTX2), (const void *)(uintptr_t)(g_p2_actor + ACTOR_MTX2), 48);
            p->frames++;
            if (!p->pose_ready) armor_start_pose(main, p, tree);
            if (p->frames == 6 || p->frames == 120) outfit_apply(main);
            if (p->frames >= 6 && (p->frames == 6 || p->frames % 15 == 0)) {
                int writes = cloth_peer_actor(main, p->actor);
                if (p->frames == 6 || p->frames % 300 == 0) {
                    int id = s2a_coop_net_host_mode() ? s2a_coop_net_peer_id() : 0;
                    LOG("coop cloth: remote=%d slot=%d materials=%d", id, i+1, writes);
                }
            }
        }
    }
    bow_tick(main);
    pose_weights(g_p2_actor, upper_as, g_grip.turn, &g_upper_saved, &g_lower_saved);
    for (int i = 0; i < 3; i++)
        if (armor_animating(i))
            pose_weights(g_armor_pup[i].actor, upper_as, g_grip.turn,
                         &g_armor_pup[i].upper_saved, &g_armor_pup[i].lower_saved);
    for (int k = 0; k < 6; k++) {
        if (k == 4) continue;   // 持物/搬运物暂不做
        av_pup *p = &g_gear_pup[k];
        char want[48];
        want[0] = 0;
        if (eq.gear[k].name[0] && eq.gear[k].bone > 0 && eq.gear[k].bone < 8) {
            if (k == 3) {
                if (anim == COOP_ANIM_GLIDE || anim == COOP_ANIM_PARA_ON || anim == COOP_ANIM_PARA_OFF)
                    snprintf(want, sizeof want, "Dm_CoopGlider");
            } else if (k == 5) snprintf(want, sizeof want, "Dm_CoopW_Slate");
            else if (!strncmp(eq.gear[k].name, "Weapon_", 7) && eq.gear[k].name[7])
                snprintf(want, sizeof want, "Dm_CoopW_%.31s", eq.gear[k].name + 7);
        }
        if (p->actor && strcmp(p->name, want)) av_pup_drop(main, p);
        if (!want[0]) continue;
        if (!p->actor) {
            if (gap || (g_pup_gap_ns && coop_mono_ns() - g_pup_gap_ns < 150000000ull)) continue;
            uint64_t a = create_actor_now(main, want, apos);
            if (!a && k == 0) {
                snprintf(want, sizeof want, "Dm_CoopSword");
                a = create_actor_now(main, want, apos);
            }
            if (!a) continue;
            g_pup_gap_ns = coop_mono_ns(), gap = 1;
            p->actor = a, p->frames = 0;
            snprintf(p->name, sizeof p->name, "%s", want);
            LOG("coop avatar gear [%d] %s actor=%#llx", k, want, (unsigned long long)a);
        }
        if (p->actor) {
            p->frames++;
            float b[12], m[12];
            if (read_bone_matrix(main, g_p2_actor, GEAR_BONE_NAME[eq.gear[k].bone], b)) {
                mtx_mul(b, eq.gear[k].rel, m);
                int ok = 1;
                for (int i = 0; i < 12; i++) ok = ok && isfinite(m[i]) && fabsf(m[i]) < 100000.0f;
                if (ok) {
                    memcpy((void *)(uintptr_t)(p->actor + ACTOR_MTX), m, 48);
                    memcpy((void *)(uintptr_t)(p->actor + ACTOR_MTX2), m, 48);
                }
            }
        }
    }
    // 手上举着的物品（协议 49，held[]）：对端 gear[4] = CarryBox 时，按 box 空间的位置 / 朝向摆替身
    {
        int box_ok = !strcmp(eq.gear[4].name, "CarryBox") && eq.gear[4].bone > 0 && eq.gear[4].bone < 8;
        float bm[12];
        int bm_ok = 0;
        if (box_ok) {
            float b[12];
            if (read_bone_matrix(main, g_p2_actor, GEAR_BONE_NAME[eq.gear[4].bone], b)) {
                mtx_mul(b, eq.gear[4].rel, bm);
                bm_ok = 1;
            }
        }
        for (int i = 0; i < (int)S2A_COOP_HELD_ITEMS; i++) {
            av_pup *p = &g_held_pup[i];
            char want[48];
            want[0] = 0;
            if (box_ok && eq.held[i].name[0]) snprintf(want, sizeof want, "Dm_CoopW_%.31s", eq.held[i].name);
            if (p->actor && strcmp(p->name, want)) av_pup_drop(main, p);
            if (!want[0]) continue;
            if (!p->actor) {
                if (gap || (g_pup_gap_ns && coop_mono_ns() - g_pup_gap_ns < 150000000ull)) continue;
                uint64_t a = create_actor_now(main, want, apos);
                if (!a) continue;
                g_pup_gap_ns = coop_mono_ns(), gap = 1;
                p->actor = a, p->frames = 0;
                snprintf(p->name, sizeof p->name, "%s", want);
                LOG("coop avatar held [%d] %s actor=%#llx", i, want, (unsigned long long)a);
            }
            if (p->actor && bm_ok) {
                float q[4] = {0, 0, 0, 1}, rel[12], m[12];
                int16_t *hr = eq.held[i].rot;
                if (hr[0] || hr[1] || hr[2] || hr[3]) {
                    float n = 0;
                    for (int k = 0; k < 4; k++) q[k] = hr[k] / 32767.0f, n += q[k] * q[k];
                    n = sqrtf(n);
                    if (n > 0.1f) for (int k = 0; k < 4; k++) q[k] /= n;
                    else q[0] = q[1] = q[2] = 0, q[3] = 1;
                }
                quat_to_mtx(q, eq.held[i].pos, rel);
                mtx_mul(bm, rel, m);
                int ok = 1;
                for (int k = 0; k < 12; k++) ok = ok && isfinite(m[k]) && fabsf(m[k]) < 100000.0f;
                if (ok) {
                    memcpy((void *)(uintptr_t)(p->actor + ACTOR_MTX), m, 48);
                    memcpy((void *)(uintptr_t)(p->actor + ACTOR_MTX2), m, 48);
                }
            }
        }
    }
}

// 对端替身的动作 / 表情（V3 分类播放）：按收到的 anim / anim_upper / face 播 overlay 的 Coop* AS。
// 槽 0 是下身/全身，槽 1 是上身（没有上身动作时跟槽 0 同相启动），槽 3 是表情（只给本体）。
static void avatar_play_slot_all(uint64_t main, const char *name, int slot) {
    if (!name || !*name) return;
    play_as(main, g_p2_actor, name, slot, 0);
    if (slot == 3) return;
    for (int i = 0; i < 3; i++)
        if (armor_animating(i))
            play_as(main, g_armor_pup[i].actor, name, slot, 0);
}
static void stop_as(uint64_t main, uint64_t actor, int slot, int layer) {
    uint64_t as = in_window(actor + ACTOR_AS, 8) ? ld64(actor + ACTOR_AS) : 0;
    if (!in_window(as, 8)) return;
    fn4_t f = (fn4_t)(uintptr_t)(main + A_STOP_AS);
    f(as, (uint64_t)slot, (uint64_t)layer, 1);
}
// 层相位同步（参考 astree.inc astree_phase_lock / A_AS_SYNC_LAYER）：dst 的 (sd,ld) 取 src 的 (ss,ls) 相位。
static void as_sync_layer(uint64_t main, uint64_t dst, uint64_t src, int sd, int ss, int ld, int ls) {
    uint64_t asd = in_window(dst + ACTOR_AS, 8) ? ld64(dst + ACTOR_AS) : 0;
    uint64_t ass = in_window(src + ACTOR_AS, 8) ? ld64(src + ACTOR_AS) : 0;
    if (!in_window(asd, 8) || !in_window(ass, 8)) return;
    fn6_t f = (fn6_t)(uintptr_t)(main + A_AS_SYNC_LAYER);
    f(asd, ass, (uint64_t)sd, (uint64_t)ss, (uint64_t)ld, (uint64_t)ls);
}

// 护甲逐件创建。即使动作和序号不再变化，新件也要单独取得本体正在播放的各层和相位。
// 读取播放实例可同时覆盖进食、动作结束后的待机和分类回退，不重启已经在播放的本体。
static void armor_start_pose(uint64_t main, av_pup *p, const s2a_coop_as_tree *tree) {
    if (!g_pose_started || !avatar_as_ready(p->actor) || !*as_layer_name(as_layer_rec(g_p2_actor, 0, 0))) return;
    if (tree) astree_write_inputs(p->actor, tree);
    for (int s = 0; s < (int)S2A_COOP_AS_SLOTS; s++) {
        if (s == 3) continue;   // 表情只给本体
        for (int l = 0; l < (int)S2A_COOP_AS_LAYERS; l++) {
            const char *name = as_layer_name(as_layer_rec(g_p2_actor, s, l));
            if (!*name || !as_layer_rec(p->actor, s, l)) continue;
            play_as_blend(main, p->actor, name, s, l, false);
            if (!strcmp(name, as_layer_name(as_layer_rec(p->actor, s, l))))
                as_sync_layer(main, p->actor, g_p2_actor, s, s, l, l);
        }
    }
    p->pose = (pose_identity){asin_holder(p->actor), ld32(p->actor + PROC_ID), g_generation};
    p->pose_ready = true;
}

static int astree_upper_loop(const char *n) {
    size_t k = strlen(n);
    return k > 5 && !strcmp(n + k - 5, "Upper") &&
           (!strncmp(n, "Move", 4) || !strncmp(n, "Wait", 4) || !strncmp(n, "Squat", 5));
}

#define AS_REC_WEIGHT 0x10ull
// 1.9.0 持剑待机和拉弓时玩家的 1.0 权重为 0。替身即使已播放 1.1，权重仍为 1 的
// Wait 会遮住持握姿势。逐件检查实际播放层，只恢复本对象上由我们改成 0 的值。
static void base_layer_weight(uint64_t actor, int slot_index, const char *overlay, float *saved) {
    if (!overlay && !*saved) return;
    uint64_t base = as_layer_rec(actor, slot_index, 0);
    if (!base) return;
    bool show = overlay && *as_layer_name(base) && pose_layer_is(actor, slot_index, 1, overlay);
    void *slot = (void *)(uintptr_t)(base + AS_REC_WEIGHT);
    float weight;
    memcpy(&weight, slot, sizeof weight);
    if (show) {
        if (weight != 0) {
            *saved = weight;
            weight = 0;
            memcpy(slot, &weight, sizeof weight);
        }
    } else if (*saved) {
        if (weight == 0) memcpy(slot, saved, sizeof weight);
        *saved = 0;
    }
}

// 1.9.0 站立拉弓且正在转身时玩家 0.0 WaitAttention 和 1.0 的权重都为 0。
// WeaponBow 选中弓的变体后仍须去掉 0.0 的混合，逐件检查 0.1 和 1.1 的实际播放状态。
static void pose_weights(uint64_t actor, const char *upper, bool turn, float *upper_saved, float *lower_saved) {
    base_layer_weight(actor, 1, upper, upper_saved);
    if (!turn && !*lower_saved) return;
    bool drawing = turn && pose_layer_is(actor, 1, 1, "BowCharge") && pose_layer_is(actor, 0, 0, "WaitAttention");
    base_layer_weight(actor, 0, drawing ? "TurnAttention" : NULL, lower_saved);
}

// 在替身上写入 WeaponSmallSword 后，下一次更新读回的 Weapon 为空，WaitUpper
// 因而仍是空手。按实际挂点选联机资源中独立的持握动作，背上的武器不参与。
static const char *armed_idle_as(void) {
    s2a_coop_equip eq;
    if (!s2a_coop_net_remote_equip(&eq)) return NULL;
    const s2a_coop_gear *weapon = &eq.gear[0], *bow = &eq.gear[2];
    if (weapon->bone == 1 || weapon->bone == 7) {
        if (!strncmp(weapon->name, "Weapon_Lsword_", 14)) return "CoopArmLsword";
        if (!strncmp(weapon->name, "Weapon_Spear_", 13)) return "CoopArmSpear";
        if (!strncmp(weapon->name, "Weapon_Sword_", 13)) return "CoopArmSword";
    }
    return bow->bone == 2 && !strncmp(bow->name, "Weapon_Bow_", 11) ? "CoopArmBow" : NULL;
}

#define UPPER_LAYER (S2A_COOP_AS_LAYERS + 1)
static const char *tree_upper_as(const s2a_coop_as_tree *tree) {
    const char *name = s2a_coop_astree_name(tree->as[UPPER_LAYER]);
    if (!strcmp(name, "WaitUpper")) return armed_idle_as();
    if (!strcmp(name, "MoveUpper")) return armed_idle_as() ? name : NULL;
    if (!strcmp(name, "WaitAttentionUpper") || !strcmp(name, "MoveAttentionUpper") ||
        !strncmp(name, "Bow", 3)) return name;
    return NULL;
}

static void astree_phase_lock(uint64_t main) {
    if (!g_p2_actor) return;
    const char *n00 = as_layer_name(as_layer_rec(g_p2_actor, 0, 0));
    const char *n10 = as_layer_name(as_layer_rec(g_p2_actor, 1, 0));
    const char *n11 = as_layer_name(as_layer_rec(g_p2_actor, 1, 1));
    if (n00[0] && !strcmp(n00, n10)) as_sync_layer(main, g_p2_actor, g_p2_actor, 1, 0, 0, 0);
    if (n00[0] && n11[0] && astree_upper_loop(n11)) as_sync_layer(main, g_p2_actor, g_p2_actor, 1, 0, 1, 0);
    for (int k = 0; k < 3; k++) {
        if (!armor_animating(k)) continue;
        for (int sl = 0; sl < (int)S2A_COOP_AS_SLOTS; sl++)
            for (int la = 0; la < (int)S2A_COOP_AS_LAYERS; la++) {
                const char *na = as_layer_name(as_layer_rec(g_p2_actor, sl, la));
                const char *np = as_layer_name(as_layer_rec(g_armor_pup[k].actor, sl, la));
                if (na[0] && !strcmp(na, np))
                    as_sync_layer(main, g_armor_pup[k].actor, g_p2_actor, sl, sl, la, la);
            }
    }
}

// 树模式细节（参考 astree.inc astree_horse_aim / charge_fx）：
//  - charge_lv 在蓄力保持中上升时，触发替身 Weapon_R 上的 "ChargeLvUp"（XLink 事件 0x159f00c）；
//  - 骑射 AimHorseLower* 在层 0.1：用对端帧号设置层帧，并把 0.0/0.1 权重改成 0/1，结束后恢复。
typedef void (*fn5f_t)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, float);
static void as_set_frame(uint64_t main, uint64_t actor, int slot, int layer, float frame) {
    uint64_t as = in_window(actor + ACTOR_AS, 8) ? ld64(actor + ACTOR_AS) : 0;
    if (!in_window(as, 8)) return;
    uint64_t arg = ld64(main + A_AS_SET_FRAME_ARG);
    if (!in_window(arg, 8)) return;
    fn5f_t f = (fn5f_t)(uintptr_t)(main + A_AS_SET_FRAME);
    f(as, (uint64_t)slot, (uint64_t)layer, arg, 0, frame);
}
// mode：0 = ELink（效果集，+0x48），1 = SLink（声音集，+0x50）；handle != 0 时游戏会往它写效果句柄（0x20 字节）。
static int xl_event_h(uint64_t main, uint64_t actor, const char *key, int mode, uint64_t handle) {
    uint64_t m = g_p2_mem;
    if (!m || !in_window(actor + 0x568, 8)) return 0;
    uint64_t lh = ld64(actor + 0x568);
    uint64_t ui = in_window(lh, 0x58) ? ld64(lh + (mode == 1 ? 0x50 : 0x48)) : 0;
    if (!in_window(ui, 0x78)) return 0;
    uint64_t kp = m + 0x280;
    snprintf((char *)(uintptr_t)kp, 0x40, "%s", key);
    fn4_t f = (fn4_t)(uintptr_t)(main + A_XLINK_EVENT);
    f(actor, kp, (uint64_t)mode, handle);
    return 1;
}
static int xl_event(uint64_t main, uint64_t actor, const char *key) { return xl_event_h(main, actor, key, 0, 0); }
static void avatar_horse_aim(uint64_t main, const s2a_coop_as_tree *t) {
    static int set;
    static float w01_was = 1.0f;
    static uint64_t set_actor;
    if (set_actor != g_p2_actor) set = 0, set_actor = g_p2_actor;
    if (!g_p2_actor) return;
    uint64_t r0 = as_layer_rec(g_p2_actor, 0, 0), r1 = as_layer_rec(g_p2_actor, 0, 1);
    if (!r0 || !r1) return;
    unsigned v = (unsigned)t->horse_aim[0] | (unsigned)t->horse_aim[1] << 8;
    bool aim = v && !strncmp(as_layer_name(r1), "AimHorseLower", 13);
    float zero = 0.0f, one = 1.0f;
    if (aim) {
        if (!set) {
            memcpy(&w01_was, (const void *)(uintptr_t)(r1 + AS_REC_WEIGHT), 4);
            set = 1;
            LOG("coop avatar horse aim %s frame %.1f", as_layer_name(r1), (v - 1) / 64.0f);
        }
        memcpy((void *)(uintptr_t)(r0 + AS_REC_WEIGHT), &zero, 4);
        memcpy((void *)(uintptr_t)(r1 + AS_REC_WEIGHT), &one, 4);
        as_set_frame(main, g_p2_actor, 0, 1, (float)(v - 1) / 64.0f);
    } else if (set) {
        memcpy((void *)(uintptr_t)(r0 + AS_REC_WEIGHT), &one, 4);
        memcpy((void *)(uintptr_t)(r1 + AS_REC_WEIGHT), &w01_was, 4);
        set = 0;
        LOG("coop avatar horse aim over");
    }
}
static int g_tree_charge_armed, g_tree_charge_last;
static void avatar_charge_fx(uint64_t main, const s2a_coop_as_tree *t) {
    if (!g_p2_actor) return;
    const char *as = as_layer_name(as_layer_rec(g_p2_actor, 0, 0));
    bool holding = !strncmp(as, "CutChargeWait", 13) || !strncmp(as, "CutChargeMove", 13);
    if (holding && t->charge_lv == 0) g_tree_charge_armed = 1;
    if (g_tree_charge_armed && t->charge_lv > g_tree_charge_last &&
        (holding || !strcmp(as, "CutCharge") || !strcmp(as, "CutChargeF"))) {
        int ok = xl_event(main, g_p2_actor, "ChargeLvUp");
        LOG("coop avatar charge level %d -> %d: ChargeLvUp %s", g_tree_charge_last, t->charge_lv, ok ? "fired" : "no effect set");
    }
    g_tree_charge_last = t->charge_lv;
}

// 进食接收（参考 eat.inc eat_frame）：对端菜单 Link 进食 → 替身播 CoopEat<case>（0.0 + 1.0）和
// CoopXFaceEat<case>（3.0），停 1.1；片段结束 / 对端停止 / 8 秒后回到动作树。
static struct { int active, had; uint8_t seq, kind; uint64_t start_ns; } g_eat_rx;
static void avatar_stop_layer_all(uint64_t main, int slot, int layer) {
    stop_as(main, g_p2_actor, slot, layer);
    for (int k = 0; k < 3; k++)
        if (armor_animating(k))
            stop_as(main, g_armor_pup[k].actor, slot, layer);
}
static int avatar_eat_tick(uint64_t main, const s2a_coop_as_tree *t, int *resync) {
    uint64_t now = coop_mono_ns();
    *resync = 0;
    if (t->eat && t->eat <= 7 && (!g_eat_rx.had || t->eat_seq != g_eat_rx.seq || t->eat != g_eat_rx.kind)) {
        g_eat_rx.had = 1, g_eat_rx.seq = t->eat_seq, g_eat_rx.kind = t->eat;
        g_eat_rx.active = 1, g_eat_rx.start_ns = now;
        const char *b = EAT_BODY[t->eat], *f = EAT_FACE[t->eat];
        avatar_play_slot_all(main, b, 0);
        avatar_play_slot_all(main, b, 1);
        avatar_stop_layer_all(main, 1, 1);
        avatar_play_slot_all(main, f, 3);
        LOG("coop eat: 对端进食 %s：替身播 %s + %s（第 %u 次）", EAT_CASE[t->eat], b, f, t->eat_seq);
        return 1;
    }
    if (!g_eat_rx.active) return 0;
    const char *n0 = as_layer_name(as_layer_rec(g_p2_actor, 0, 0));
    double el = (double)(now - g_eat_rx.start_ns) / 1e9;
    const char *why = NULL;
    if (el > 0.2 && strcmp(n0, EAT_BODY[g_eat_rx.kind])) why = n0[0] ? "被替换" : "片段结束";
    else if (!t->eat && el > 0.3) why = "对端菜单 Link 停止";
    else if (el > 8.0) why = "8 秒";
    if (!why) return 1;
    g_eat_rx.active = 0;
    *resync = 1;
    LOG("coop eat: 替身 %s 结束（%.1f 秒，%s）：回到动作树", EAT_BODY[g_eat_rx.kind], el, why);
    return 0;
}

// 冠军能力接收（参考 champ.inc champ_frame）：持久效果键（Kago_Shield / Kago_ShieldCount_N / Kago_Range /
// Kago_Ready）随对端位保持；2-bit 使用计数变化触发一次性键（Kago_Lightning / Kago_Heal / Kago_Wind /
// Kago_ShieldBrokenCount_N）。
static int g_champ_on[4];
static uint64_t g_champ_retry[4];
static uint8_t g_champ_count;
static int g_champ_init;
static uint16_t g_champ_use_was;
static uint64_t g_champ_actor;
static uint64_t champ_handle(int i) { return g_p2_mem ? g_p2_mem + 0x800 + (uint64_t)i * 0x20 : 0; }
static void fx_kill_handle(uint64_t main, uint64_t h) {
    if (!elink_live_effect(h)) return;
    void (*f)(uint64_t) = (void (*)(uint64_t))(uintptr_t)(main + A_FX_KILL);
    f(h);
}
static void avatar_champ_reset(uint64_t main) {
    for (int i = 0; i < 4; i++) {
        if (g_champ_on[i]) fx_kill_handle(main, champ_handle(i));
        g_champ_on[i] = 0;
        g_champ_retry[i] = 0;
    }
    g_champ_count = 0;
    g_champ_init = 0;
    g_champ_use_was = 0;
    g_champ_actor = 0;
}
static const char *champ_held_key(int i, unsigned n, char *buf, size_t cap) {
    static const char *const keys[4] = {"Kago_Shield", NULL, "Kago_Range", "Kago_Ready"};
    if (i != 1) return keys[i];
    snprintf(buf, cap, "Kago_ShieldCount_%02u", n >= 1 && n <= 3 ? n : 1);
    return buf;
}
static void avatar_champ_frame(uint64_t main, const s2a_coop_as_tree *t) {
    if (!g_p2_actor || !in_window(g_p2_actor + 0x568, 8)) { avatar_champ_reset(main); return; }
    if (g_champ_actor != g_p2_actor) { avatar_champ_reset(main); g_champ_actor = g_p2_actor; }
    uint16_t v = t->champ;
    uint64_t now = coop_mono_ns();
    unsigned n = (v & 0x30u) >> 4;
    for (int i = 0; i < 4; i++) {
        uint64_t h = champ_handle(i);
        if (!h) continue;
        bool want = (v >> i) & 1u, live = g_champ_on[i] && elink_live_effect(h);
        if (!want) {
            if (g_champ_on[i]) {
                fx_kill_handle(main, h);
                LOG("coop champ: 对端 %s 关闭", i == 1 ? "ShieldCount" : i == 0 ? "Shield" : i == 2 ? "Range" : "Ready");
            }
            g_champ_on[i] = 0;
            continue;
        }
        bool recount = i == 1 && live && g_champ_count != n;
        if ((live && !recount) || now < g_champ_retry[i]) continue;
        if (live) fx_kill_handle(main, h);
        g_champ_retry[i] = now + 500000000ull;
        char buf[32];
        const char *key = champ_held_key(i, n, buf, sizeof buf);
        memset((void *)(uintptr_t)h, 0, 0x20);
        bool fired = xl_event_h(main, g_p2_actor, key, 0, h);
        g_champ_on[i] = fired && elink_live_effect(h) != 0;
        if (!g_champ_on[i]) g_champ_retry[i] = now + 10000000000ull;
        if (i == 1) g_champ_count = (uint8_t)n;
        LOG("coop champ: 对端 %s → 替身：%s", key, g_champ_on[i] ? "playing" : fired ? "fired, no live effect" : "not fired");
    }
    uint16_t uses = v >> 8;
    if (!g_champ_init) { g_champ_init = 1; g_champ_use_was = uses; return; }
    if (uses == g_champ_use_was) return;
    static const char *const snames[4] = {"Urbosa's Fury", "Mipha's Grace", "Revali's Gale", "Daruk's shield hit"};
    for (int k = 0; k < 4; k++) {
        if (!(((uses ^ g_champ_use_was) >> (2 * k)) & 3)) continue;
        char buf[40];
        const char *key = k == 0 ? "Kago_Lightning" : k == 1 ? "Kago_Heal" : k == 2 ? "Kago_Wind" : buf;
        if (k == 3) {
            unsigned lv = (v & 0xc0u) >> 6;
            snprintf(buf, sizeof buf, "Kago_ShieldBrokenCount_%02u", lv >= 1 && lv <= 3 ? lv : 1);
        }
        uint64_t h = champ_handle(4);
        if (h) memset((void *)(uintptr_t)h, 0, 0x20);
        bool fired = h && xl_event_h(main, g_p2_actor, key, 0, h), live = fired && elink_live_effect(h) != 0;
        xl_event_h(main, g_p2_actor, key, 1, 0);
        LOG("coop champ: 对端使用 %s：替身 %s %s", snames[k], key, live ? "playing" : fired ? "fired, no live effect" : "not fired");
    }
    g_champ_use_was = uses;
}

// 一次性动作在替身上结束后（0.0 / 1.0 层没有播放实例），参考 astree_ended_guard：
// 先重播最多两次（同一 AS + seq 下），之后改播本家族 idle，直到对端换成别的 AS / seq。
static struct { uint16_t as; uint8_t seq; int replays, ended_frames, idle; } g_end_guard;
static void avatar_ended_guard(uint64_t main, const s2a_coop_as_tree *t) {
    if (!g_p2_actor || !t->as[0]) return;
    if (g_end_guard.as != t->as[0] || g_end_guard.seq != t->seq[0]) {
        memset(&g_end_guard, 0, sizeof g_end_guard);
        g_end_guard.as = t->as[0];
        g_end_guard.seq = t->seq[0];
    }
    if (g_end_guard.idle) return;
    uint64_t r0 = as_layer_rec(g_p2_actor, 0, 0), r1 = as_layer_rec(g_p2_actor, 1, 0);
    bool ended0 = r0 && ld64(r0 + 0x18) == 0;
    bool ended1 = t->as[3] && r1 && ld64(r1 + 0x18) == 0;
    if (!ended0 && !ended1) { g_end_guard.ended_frames = 0; return; }
    if (++g_end_guard.ended_frames < 3) return;
    g_end_guard.ended_frames = 0;
    const char *n = s2a_coop_astree_name(t->as[0]);
    if (g_end_guard.replays < 2 && strncmp(n, "WaterDive", 9)) {
        g_end_guard.replays++;
        avatar_play_slot_all(main, n, 0);
        if (t->as[3]) avatar_play_slot_all(main, s2a_coop_astree_name(t->as[3]), 1);
        LOG("coop tree: %s 在替身上已结束但仍在发送：重播（第 %d 次）", n, g_end_guard.replays);
        return;
    }
    const char *idle = tree_family_idle(n);
    if (!strcmp(idle, n)) return;
    g_end_guard.idle = 1;
    LOG("coop tree: %s 再次结束：替身保持 %s 直到下一状态", n, idle);
    avatar_play_slot_all(main, idle, 0);
    avatar_play_slot_all(main, idle, 1);
}

// 树模式接收：把对端动作树写进替身的输入表，并按表里的 AS 名逐槽/层播放（槽 0..4，层 0..2）。
// 返回 1 表示本帧由树模式接管；树失效或没有 VALID 标志时回退分类路径。
static int avatar_tree_apply(uint64_t main, const s2a_coop_as_tree *t, int *active, const char **upper) {
    static uint32_t last_as[S2A_COOP_ASTREE_N];
    static const char *last_upper;
    static uint8_t last_seq[S2A_COOP_ASTREE_N];
    static uint64_t last_actor;
    static int have;
    static unsigned said;
    if (!*active || last_actor != g_p2_actor) {
        memset(last_as, 0, sizeof last_as);
        memset(last_seq, 0, sizeof last_seq);
        have = 0;
        last_actor = g_p2_actor;
    }
    astree_write_inputs(g_p2_actor, t);
    fx_write(g_p2_actor, t);
    avatar_horse_aim(main, t);
    avatar_charge_fx(main, t);
    for (int i = 0; i < 3; i++)
        if (armor_animating(i))
            astree_write_inputs(g_armor_pup[i].actor, t);
    avatar_champ_frame(main, t);
    {
        int eat_resync = 0;
        if (avatar_eat_tick(main, t, &eat_resync)) {
            astree_phase_lock(main);
            return 1;
        }
        if (eat_resync) {
            memset(last_as, 0, sizeof last_as);
            memset(last_seq, 0, sizeof last_seq);
            have = 0;
        }
    }
    // 装备和动作树分包到达。即使序号不变，持握动作变化也要单独更新 1.1。
    *upper = tree_upper_as(t);
    bool changed = have && strcmp(last_upper ? last_upper : "", *upper ? *upper : "");
    last_upper = *upper;
    for (unsigned i = 0; i < S2A_COOP_ASTREE_N; i++) {
        uint16_t a = t->as[i];
        uint8_t sq = t->seq[i];
        if (!have || a != last_as[i] || (a && sq != last_seq[i]) || (i == UPPER_LAYER && changed)) {
            const char *nm = a ? s2a_coop_astree_name(a) : "";
            int s = (int)(i / S2A_COOP_AS_LAYERS), l = (int)(i % S2A_COOP_AS_LAYERS);
            if (!a && have && last_as[i]) {
                stop_as(main, g_p2_actor, s, l);
                for (int k = 0; k < 3; k++)
                    if (armor_animating(k))
                        stop_as(main, g_armor_pup[k].actor, s, l);
            } else if (nm && *nm) {
                char alias[80];
                const char *play = (i == UPPER_LAYER && *upper) ? *upper : nm;
                if (!strncmp(nm, "Face", 4) || !strncmp(nm, "Voice", 5)) {
                    snprintf(alias, sizeof alias, "CoopX%.70s", nm);
                    play = alias;
                }
                play_as(main, g_p2_actor, play, s, l);
                for (int k = 0; k < 3; k++)
                    if (armor_animating(k))
                        play_as(main, g_armor_pup[k].actor, play, s, l);
                if (getenv("S2A_COOP_TREE_LOG") || said++ < 60)
                    LOG("coop avatar tree %d.%d %s (as %u seq %u)", s, l, play, a, sq);
            }
            last_as[i] = a;
            last_seq[i] = sq;
        }
    }
    avatar_ended_guard(main, t);
    astree_phase_lock(main);
    have = 1;
    *active = 1;
    return 1;
}

static void avatar_face_tick(uint64_t main, int face) {
    static int last_face = -1;
    static char face_as[40];
    const char *fa = (face <= 0 || face >= COOP_FACE_COUNT) ? "FaceDemoCommon" : s2a_coop_face_as(face);
    if (!strcmp(fa, "FaceDefault") || !strcmp(fa, "FaceMove") || !strcmp(fa, "FaceHorseWaitAddSearch") ||
        !strcmp(fa, "FaceSelfCameraPose")) fa = "FaceDemoCommon";
    if (!g_pose_started || face != last_face || strcmp(fa, face_as) != 0) {
        play_as(main, g_p2_actor, fa, 3, 0);
        last_face = face;
        snprintf(face_as, sizeof face_as, "%s", fa);
        LOG("coop avatar face %s (%d)", fa, face);
    }
}

// 本帧采用的树同时交给稍后创建的护甲，分类路径不带过期输入。
static bool avatar_anim_tick(uint64_t main, s2a_coop_as_tree *tr, const char **upper_as) {
    *upper_as = NULL;
    static int last_anim = -1, last_seq, last_upper, last_useq;
    static char as0[48], as1[48];
    static int tree_active;
    if (!g_pose_started) {
        if (!avatar_as_ready(g_p2_actor)) return false;
        g_body_pose = (pose_identity){asin_holder(g_p2_actor), ld32(g_p2_actor + PROC_ID), g_generation};
        memset(&g_end_guard, 0, sizeof g_end_guard);
        last_anim = -1, last_seq = 0, last_upper = 0, last_useq = 0;
        as0[0] = as1[0] = 0;
        tree_active = 0;
    }
    int anim = 0, seq = 0, upper = 0, useq = 0, face = 0;
    if (!s2a_coop_net_remote_anim(&anim, &seq, &upper, &useq, &face)) return false;
    // V3 动作树：收到且新鲜、带 VALID 标志 → 树模式；否则回退分类路径（1 秒没收到 SWCA 也回退）。
    int tage = -1;
    int tree_use = 0;
    if (s2a_coop_astree_ready() && s2a_coop_net_remote_astree(tr, &tage) && tage >= 0 && tage < 1000 &&
        (tr->flags & S2A_COOP_ASTREE_VALID) && tr->as[0]) {
        const char *n0 = s2a_coop_astree_name(tr->as[0]);
        if (strncmp(n0, "Dead", 4) && strncmp(n0, "Die", 3)) tree_use = 1;
    }
    if (tree_use && avatar_tree_apply(main, tr, &tree_active, upper_as)) {
        avatar_face_tick(main, face);
        g_pose_started = true;
        return true;
    }
    if (tree_active) {   // 树失效：回到分类路径，强制重播当前分类状态
        tree_active = 0;
        avatar_stop_layer_all(main, 1, 1);
        avatar_horse_aim(main, &(s2a_coop_as_tree){0});
        g_tree_charge_armed = 0, g_tree_charge_last = 0;
        avatar_champ_reset(main);
        g_eat_rx.active = 0;
        memset(&g_end_guard, 0, sizeof g_end_guard);
        last_anim = -1, last_seq = -1, last_useq = -1;
        as0[0] = as1[0] = 0;
    }
    const char *as = s2a_coop_anim_as(anim);
    int action = s2a_coop_anim_is_action(anim);
    bool upper_on = upper > 0 && upper < COOP_ANIM_UPPER_COUNT && s2a_coop_anim_upper_as(upper)[0];
    const char *held = !upper_on && anim == COOP_ANIM_WAIT ? armed_idle_as() : NULL;
    const char *asu = upper_on ? s2a_coop_anim_upper_as(upper) : (held ? held : as);
    upper_on = upper_on || held;
    int uaction = s2a_coop_anim_upper_is_action(upper);
    int play0 = anim != last_anim || strcmp(as, as0) != 0 || (action && seq != last_seq);
    int play1 = strcmp(asu, as1) != 0 || (uaction && useq != last_useq) || (!upper_on && play0);
    if (!upper_on && play1) play0 = 1;
    if (play0) {
        int log0 = action || anim != last_anim || strcmp(as, as0) != 0;
        avatar_play_slot_all(main, as, 0);
        last_anim = anim, last_seq = seq;
        snprintf(as0, sizeof as0, "%s", as);
        if (log0) LOG("coop avatar slot0 %s (anim %d seq %d)", as, anim, seq);
    }
    if (play1) {
        avatar_play_slot_all(main, asu, 1);
        last_upper = upper, last_useq = useq;
        snprintf(as1, sizeof as1, "%s", asu);
        if (uaction) LOG("coop avatar slot1 %s (upper %d seq %d)", asu, upper, useq);
    }
    avatar_face_tick(main, face);
    g_pose_started = true;
    return false;
}

// F3：本机受击对象（player actor + 0x840；参考 pvp.inc player_hit_ex）。缺省按 coop.ini 的 pvp 开关写入。
static uint64_t g_hit_restore_r;
static int g_hit_restore_frames;
static void pvp_hit_restore_tick(void) {
    if (g_hit_restore_frames <= 0) return;
    if (--g_hit_restore_frames > 0) return;
    if (in_window(g_hit_restore_r + 0x218, 2)) {
        uint16_t v = *(volatile uint16_t *)(uintptr_t)(g_hit_restore_r + 0x216);
        *(volatile uint16_t *)(uintptr_t)(g_hit_restore_r + 0x216) = (uint16_t)(v & ~0x40u);
    }
    g_hit_restore_r = 0;
}
static int pvp_hit_apply(uint64_t pa, const s2a_coop_pvp_hit *h, const float dir[3]) {
    uint64_t r = in_window(pa + 0x840, 8) ? ld64(pa + 0x840) : 0;
    if (!in_window(r, 0x220)) return 0;
    *(volatile uint32_t *)(uintptr_t)(r + 0x40) = (uint32_t)h->level;
    *(volatile uint32_t *)(uintptr_t)(r + 0x44) = (uint32_t)h->damage;
    *(volatile uint32_t *)(uintptr_t)(r + 0x48) = (uint32_t)h->power_field;
    *(volatile uint32_t *)(uintptr_t)(r + 0x50) = 0;
    *(volatile uint32_t *)(uintptr_t)(r + 0x54) = (uint32_t)h->kind;
    *(volatile uint32_t *)(uintptr_t)(r + 0x5c) = (uint32_t)h->aimed;
    *(volatile uint32_t *)(uintptr_t)(r + 0x6c) = 0;
    *(volatile uint32_t *)(uintptr_t)(r + 0x7c) = 2;
    *(volatile uint32_t *)(uintptr_t)(r + 0x8c) = (uint32_t)h->flags;
    if (h->aimed == 7 && dir) {
        memcpy((void *)(uintptr_t)(r + 0xcc), dir, 12);
        uint16_t v = *(volatile uint16_t *)(uintptr_t)(r + 0x216);
        *(volatile uint16_t *)(uintptr_t)(r + 0x216) = (uint16_t)(v | 0x40u);
        g_hit_restore_r = r;
        g_hit_restore_frames = 30;
    }
    return h->damage;
}
// 联机里本机受击写回（F3）：以前只有开发环境变量 S2A_COOP_PVP_HIT=1 才开——玩家从启动器起的局永远打不到对方。
//   现在缺省开：玩家联机就是为了一起玩，挨打要真掉血。要关（对照局 / 排查）在启动设置里把 pvp 关掉，或 S2A_COOP_PVP_HIT=0。
static int pvp_hit_enabled(void) {
    const char *v = getenv("S2A_COOP_PVP_HIT");
    if (v && *v) return strcmp(v, "0") != 0;
    return coop_feature_on(COOP_F_PVP);
}

// 盾牌格挡火花（参考 pvp.inc guard_fx）：ReactionMgr 的命中特效部件发 Hit_Guard，并按位置写事件矩阵。
#define G_REACTION_MGR 0x1e3f2b0ull
static uint64_t g_guardfx_logged;
static void pvp_guard_fx(uint64_t main, uint64_t pa, const float from[3]) {
    if (!g_p2_mem || !in_window(pa + ACTOR_MTX, 48)) return;
    uint64_t mgr = in_window(main + G_REACTION_MGR, 8) ? ld64(main + G_REACTION_MGR) : 0;
    uint64_t part = in_window(mgr + 0xa0, 8) ? ld64(mgr + 0xa0) : 0;
    uint64_t act = in_window(part + 0x38, 8) ? ld64(part + 0x38) : 0;
    if (!in_window(act + 0x568, 8) || !fx_user(act)) return;
    uint64_t h = g_p2_mem + 0x900;
    memset((void *)(uintptr_t)h, 0, 0x40);
    if (!xl_event_h(main, act, "Hit_Guard", 0, h)) return;
    uint64_t ev = ld64(h);
    uint32_t id = ld32(h + 8);
    if (!in_window(ev, 0x194) || ld32(ev + 0x20) != id) return;
    const float *pm = (const float *)(uintptr_t)(pa + ACTOR_MTX);
    float at[3] = {pm[3], pm[7] + 1.0f, pm[11]};
    float dx = from[0] - at[0], dz = from[2] - at[2], d = sqrtf(dx * dx + dz * dz);
    if (d > 0.01f) at[0] += dx / d * 0.5f, at[2] += dz / d * 0.5f;
    float m[12];
    memcpy(m, pm, 48);
    m[3] = at[0], m[7] = at[1], m[11] = at[2];
    memcpy((void *)(uintptr_t)(ev + 0xc0), m, 48);
    float one = 1.0f;
    memcpy((void *)(uintptr_t)(ev + 0xb4), &one, 4);
    memcpy((void *)(uintptr_t)(ev + 0xb8), &one, 4);
    memcpy((void *)(uintptr_t)(ev + 0xbc), &one, 4);
    *(volatile uint32_t *)(uintptr_t)(ev + 0x180) = ld32(ev + 0x180) | 8u;
    if (g_guardfx_logged++ < 20) LOG("coop guard fx: Hit_Guard 火花 (%.2f, %.2f, %.2f)", at[0], at[1], at[2]);
}

// F2 友伤近战几何：只记录模式（不调用游戏受击）。替身刀段 × 本机受击胶囊，日志记接触 / 格挡 / 未消耗。
static struct {
    s2a_coop_pvp_rx rx;
    float prev_mtx[12];
    int have_prev;
    uint64_t actor;
    int hits, blocks;
} g_pvp_rec;
// 过场/事件进行中：事件管理器有活动事件（mgr+0x1d2b8 非 0，与 W6 story_tick 同一处）时不结算玩家受击。
static int in_cutscene(uint64_t main) {
    uint64_t mgr = in_window(main + A_EVENT_MGR, 8) ? ld64(main + A_EVENT_MGR) : 0;
    return mgr && in_window(mgr + 0x1d2b8, 8) && ld64(mgr + 0x1d2b8) != 0;
}

// 与动画暂停使用同一已核对站点。参考 liveworld.inc 的 0x02 为菜单/地图，0x04 为武器轮盘。
// 房规只影响菜单中的受击，不能让其他暂停原因或过场重新开放伤害。
static int hit_protected(uint64_t main, s2a_coop_host_rules rules) {
    if (in_cutscene(main)) return 1;
    if (!in_window(main + A_PAUSE_STATE, 4)) return 0;
    uint32_t pause = ld32(main + A_PAUSE_STATE);
    return pause && ((pause & ~0x06u) || !rules.liveworld || !rules.lwhits_on);
}

static void pvp_record_tick(uint64_t main, uint64_t pa, const float pos[3]) {
    if (!g_p2_actor || !pa) return;
    if (g_pvp_rec.actor != g_p2_actor) {
        g_pvp_rec.actor = g_p2_actor;
        s2a_coop_pvp_reset(&g_pvp_rec.rx, 1);
        g_pvp_rec.have_prev = 0;
    }
    s2a_coop_host_rules rules = s2a_coop_pvp_host_rules(s2a_coop_net_host_revive_hi());
    if (!g_duel_on && !rules.damage_on) { g_pvp_rec.rx.have_prev = 0; return; }
    int anim = 0, seq = 0, upper = 0, useq = 0, face = 0;
    if (!s2a_coop_net_remote_anim(&anim, &seq, &upper, &useq, &face)) return;
    s2a_coop_equip eq;
    if (!s2a_coop_net_remote_equip(&eq)) return;
    s2a_coop_pvp_sample s;
    memset(&s, 0, sizeof s);
    int age = s2a_coop_net_remote_age_ms();
    s.now_ns = coop_mono_ns();
    s.load_gen = 1;
    s.pose_ok = age >= 0 && age < 500 && g_frames >= g_p2_frame + 6 && av_pup_alive(g_p2_actor);
    s.anim = anim;
    s.anim_seq = (uint8_t)seq;
    s.weapon_name = eq.gear[0].name;
    s.weapon_bone = eq.gear[0].bone;
    memcpy(s.gear_rel, eq.gear[0].rel, sizeof s.gear_rel);
    memcpy(s.actor_mtx, (const void *)(uintptr_t)(g_p2_actor + ACTOR_MTX), sizeof s.actor_mtx);
    if (g_pvp_rec.have_prev) {
        memcpy(s.prev_actor_mtx, g_pvp_rec.prev_mtx, sizeof s.prev_actor_mtx);
        s.have_prev_actor = 1;
    }
    const char *wbone = eq.gear[0].bone == 7 ? "Arm_2_R" : "Weapon_R";
    if (!read_bone_matrix(main, g_p2_actor, wbone, s.weapon_bone_mtx)) s.pose_ok = 0;
    s.attacker_pos[0] = s.actor_mtx[3], s.attacker_pos[1] = s.actor_mtx[7], s.attacker_pos[2] = s.actor_mtx[11];
    memcpy(s.victim_pos, pos, sizeof s.victim_pos);
    char as0[64], all[256];
    as0[0] = all[0] = 0;
    if (pa && in_window(pa + ACTOR_AS, 8)) read_as_list(main, pa, all, sizeof all, as0, sizeof as0);
    uint32_t life = in_window(pa + 0x848, 4) ? ld32(pa + 0x848) : 0;
    float p2 = pos[0] * pos[0] + pos[1] * pos[1] + pos[2] * pos[2];
    s.victim_ok = p2 > 1.0f && life > 0 && as0[0] && strncmp(as0, "Dead", 4) && strncmp(as0, "Die", 3) &&
                  strncmp(as0, "Demo", 4) && !hit_protected(main, rules);
    s.victim_guarding = s2a_coop_pvp_guarding(all);
    if (in_window(pa + ACTOR_MTX, sizeof s.victim_mtx)) memcpy(s.victim_mtx, (const void *)(uintptr_t)(pa + ACTOR_MTX), sizeof s.victim_mtx);
    int r = s2a_coop_pvp_feed(&g_pvp_rec.rx, &s);
    // C2 决斗：这份采样是「远端替身打我、我当受击者」，所以攻击者是远端席位、受害者是本机。
    // 决斗里改走 RXD1 并由这里直接返回：既不再走普通友伤，也不重复结算同一剑。
    if (g_duel_on && r > 0) {
        static uint32_t duel_inst;
        uint64_t dnow = coop_mono_ns() / 1000000ull;
        uint32_t inst = ++duel_inst;
        int host = g_duel.role == S2A_DUEL_ENTRY_HOST;
        int attacker = host ? 1 : 0;   // 房主眼里攻击者是访客；访客眼里攻击者是房主
        int target = host ? 0 : 1;
        int ok = host ? s2a_coop_duel_entry_contact(&g_duel, attacker, target, r == 2, inst, dnow)
                      : s2a_coop_duel_entry_report_contact(&g_duel, attacker, target, r == 2, inst, dnow);
        LOG("coop 决斗：玩家 %d%s玩家 %d 的剑 #%u（%s）", attacker, r == 2 ? "被格挡于" : "命中", target, inst,
            ok ? "已上报" : "未上报");
        return;
    }
    if (getenv("S2A_COOP_PVP_TRACE") && s2a_coop_pvp_attack_anim(anim)) {
        const float *av = s.actor_mtx, *bs = g_pvp_rec.rx.last_base, *tp = g_pvp_rec.rx.last_tip;
        LOG("coop pvp trace: %s bone=%u anim=%d seq=%u pose=%d best=%.2f ok=%d guard=%d done=%u cur=%u r=%d "
            "av=(%.2f,%.2f,%.2f) me=(%.2f,%.2f,%.2f) base=(%.2f,%.2f,%.2f) tip=(%.2f,%.2f,%.2f) d=%.2f",
            s.weapon_name, (unsigned)s.weapon_bone, anim, (unsigned)s.anim_seq, s.pose_ok, g_pvp_rec.rx.last_best,
            s.victim_ok, s.victim_guarding, (unsigned)g_pvp_rec.rx.seq_done, (unsigned)g_pvp_rec.rx.seq_cur, r,
            av[3], av[7], av[11], pos[0], pos[1], pos[2], bs[0], bs[1], bs[2], tp[0], tp[1], tp[2],
            sqrtf((av[3] - pos[0]) * (av[3] - pos[0]) + (av[7] - pos[1]) * (av[7] - pos[1]) + (av[11] - pos[2]) * (av[11] - pos[2])));
    }
    if (r == 1) {
        g_pvp_rec.hits++;
        int power = s2a_coop_pvp_weapon_power(s.weapon_name);
        uint32_t life = in_window(pa + 0x848, 4) ? ld32(pa + 0x848) : 0;
        float away[3] = {pos[0] - s.attacker_pos[0], 0.0f, pos[2] - s.attacker_pos[2]};
        int have_dir = isfinite(away[0]) && isfinite(away[2]) && away[0] * away[0] + away[2] * away[2] > 1e-4f;
        int big = s2a_coop_pvp_big_hit(anim, s.weapon_name);
        s2a_coop_pvp_hit hf = s2a_coop_pvp_hit_fields(power, (int)life, big, have_dir);
        if (pvp_hit_enabled()) {
            int got = pvp_hit_apply(pa, &hf, have_dir ? away : NULL);
            LOG("coop pvp hit: %s（anim %d seq %u，威力 %d，big %d）→ 写入受击对象 %d（扣 %d，生命 %u→%u）",
                s.weapon_name, anim, (unsigned)s.anim_seq, power, big, got, got, life, life > (uint32_t)got ? life - (uint32_t)got : 0);
        } else {
            LOG("coop pvp record: 命中 %s（anim %d seq %u，威力 %d，将扣 %d），累计 %d 次（只记录，不扣血）",
                s.weapon_name, anim, (unsigned)s.anim_seq, power, hf.damage, g_pvp_rec.hits);
        }
    } else if (r == 2) {
        g_pvp_rec.blocks++;
        LOG("coop pvp record: 格挡 %s（anim %d seq %u），累计 %d 次", s.weapon_name, anim, (unsigned)s.anim_seq, g_pvp_rec.blocks);
        pvp_guard_fx(main, pa, s.attacker_pos);
    }
    if (in_window(g_p2_actor + ACTOR_MTX, sizeof g_pvp_rec.prev_mtx)) {
        memcpy(g_pvp_rec.prev_mtx, (const void *)(uintptr_t)(g_p2_actor + ACTOR_MTX), sizeof g_pvp_rec.prev_mtx);
        g_pvp_rec.have_prev = 1;
    }
}

// F4 接收：AREA_FX 事件（参考 pvp.inc pvp_areafx_ev / arrows.inc arrows_ev / drops.inc drops_throw_ev）。
// 同区校验用本机区域 CRC（area_tick）与对端 state.area。支持玩家箭 / 敌箭（kind 1/4）、炸弹（2）、投掷（3）；
// 敌弹（5）暂未接入。
static int pvp_victim_now(uint64_t main, uint64_t pa, const float pos[3], uint32_t *life_out,
                          int *guarding_out, float vmtx[12]) {
    char as0[64], all[256];
    as0[0] = all[0] = 0;
    if (pa && in_window(pa + ACTOR_AS, 8)) read_as_list(main, pa, all, sizeof all, as0, sizeof as0);
    uint32_t life = in_window(pa + 0x848, 4) ? ld32(pa + 0x848) : 0;
    float p2 = pos[0] * pos[0] + pos[1] * pos[1] + pos[2] * pos[2];
    int ok = p2 > 1.0f && life > 0 && as0[0] && strncmp(as0, "Dead", 4) && strncmp(as0, "Die", 3) && strncmp(as0, "Demo", 4);
    if (life_out) *life_out = life;
    if (guarding_out) *guarding_out = s2a_coop_pvp_guarding(all);
    if (vmtx) {
        memset(vmtx, 0, 48);
        if (in_window(pa + ACTOR_MTX, 48)) memcpy(vmtx, (const void *)(uintptr_t)(pa + ACTOR_MTX), 48);
    }
    return ok && !hit_protected(main, s2a_coop_pvp_host_rules(s2a_coop_net_host_revive_hi()));
}
static int elem_native_start(uint64_t main, uint64_t pa, int arrow_kind, int foe);
static void elem_poll_tick(uint64_t main, uint64_t pa);
static void botw_duel_tick(void);
static void pvp_areafx_tick(uint64_t main, uint64_t pa, const float pos[3]) {
    s2a_coop_area_fx e;
    int same = s2a_coop_net_same_area();
    while (s2a_coop_net_take_areafx(&e)) {
        s2a_coop_host_rules rules = s2a_coop_pvp_host_rules(s2a_coop_net_host_revive_hi());
        int foe = e.kind == S2A_COOP_AREAFX_FOE_ARROW || e.kind == S2A_COOP_AREAFX_FOE_SHOT;
        if (g_duel_on && !foe) continue;   // 决斗只由 RXD1 结算玩家接触
        if (e.kind != S2A_COOP_AREAFX_ARROW && e.kind != S2A_COOP_AREAFX_FOE_ARROW &&
            e.kind != S2A_COOP_AREAFX_BOMB && e.kind != S2A_COOP_AREAFX_THROW &&
            e.kind != S2A_COOP_AREAFX_FOE_SHOT) {
            LOG("coop pvp areafx: 忽略 kind=%u（暂未接入）", e.kind);
            continue;
        }
        if (e.kind == S2A_COOP_AREAFX_BOMB && !same) {   // 爆炸在别的区域：不生效也不显示
            LOG("coop pvp bomb: 跨区忽略 pos=(%.1f,%.1f,%.1f)", e.pos[0], e.pos[1], e.pos[2]);
            continue;
        }
        if (e.kind != S2A_COOP_AREAFX_BOMB && !foe && !rules.damage_on) {
            LOG("coop pvp areafx: 友伤关闭，忽略事件 kind=%u", e.kind);
            continue;
        }
        uint32_t life = 0;
        int guarding = 0;
        float vmtx[12];
        int victim_ok = pvp_victim_now(main, pa, pos, &life, &guarding, vmtx);
        int have_dir = isfinite(e.dir[0]) && isfinite(e.dir[2]) && e.dir[0] * e.dir[0] + e.dir[2] * e.dir[2] > 1e-4f;

        if (e.kind == S2A_COOP_AREAFX_FOE_SHOT) {
            static const char *const shot_cls[5] = {"石头", "火", "冰", "电", "炸弹"};
            int cls = e.flags & S2A_COOP_SHOT_CLASS;
            int knock = (e.flags & S2A_COOP_SHOT_KNOCK) != 0;
            float bx = pos[0] - e.pos[0], by = pos[1] + 0.9f - e.pos[1], bz = pos[2] - e.pos[2];
            float dist = sqrtf(bx * bx + by * by + bz * bz);
            if (!same || dist >= 3.0f || !victim_ok) {
                LOG("coop pvp shot: 敌弹（%s）忽略（同区=%d 距 %.1f m 可受击=%d）", cls < 5 ? shot_cls[cls] : "?",
                    same, dist, victim_ok);
                continue;
            }
            float from[3] = {e.pos[0] - e.dir[0] * 2.0f, e.pos[1], e.pos[2] - e.dir[2] * 2.0f};
            if (s2a_coop_pvp_guard_blocks(guarding, vmtx, from, pos)) {
                LOG("coop pvp shot: 敌弹（%s）被盾格挡", cls < 5 ? shot_cls[cls] : "?");
                pvp_guard_fx(main, pa, from);
                continue;
            }
            int dmg = e.damage;
            if (dmg > (int)life) dmg = (int)life;   // 敌伤允许致命
            if (dmg < 0) dmg = 0;
            int level = knock ? 2 : 1;
            s2a_coop_pvp_hit hf = {level, dmg, dmg > 0 ? dmg : 1, knock ? 0x15 : 0x11, knock ? 0x10 : 0x14,
                                   have_dir ? 7 : 2};
            float dir[3] = {e.dir[0], 0.0f, e.dir[2]};
            if (pvp_hit_enabled()) {
                int got = pvp_hit_apply(pa, &hf, have_dir ? dir : NULL);
                LOG("coop pvp shot: 敌弹（%s%s）命中 → 写入受击对象 %d（扣 %d，生命 %u→%u；元素状态未接入）",
                    cls < 5 ? shot_cls[cls] : "?", knock ? "，击倒" : "", got, got, life,
                    life > (uint32_t)got ? life - (uint32_t)got : 0);
            } else {
                LOG("coop pvp shot: 敌弹（%s）命中（将扣 %d，只记录）", cls < 5 ? shot_cls[cls] : "?", dmg);
            }
            if (cls == S2A_COOP_SHOT_FIRE || cls == S2A_COOP_SHOT_ICE || cls == S2A_COOP_SHOT_SHOCK) {
                int ak = cls == S2A_COOP_SHOT_FIRE ? S2A_COOP_ARROW_FIRE
                         : cls == S2A_COOP_SHOT_ICE ? S2A_COOP_ARROW_ICE : S2A_COOP_ARROW_SHOCK;
                elem_native_start(main, pa, ak, 1);
            }
        } else if (e.kind == S2A_COOP_AREAFX_BOMB) {
            int raw = s2a_coop_pvp_bomb_damage(&e, same, victim_ok, pos);
            if (raw < 0) {
                LOG("coop pvp bomb: 忽略（跨区/超半径/不可受击）pos=(%.1f,%.1f,%.1f) r=%.1f", e.pos[0], e.pos[1], e.pos[2], e.radius);
                continue;
            }
            int dmg = raw > S2A_COOP_PVP_DMG_MAX ? S2A_COOP_PVP_DMG_MAX : raw;
            if (!rules.damage_on) dmg = 0;   // 友伤关：仍有爆炸反应，伤害 0（参考 pvp_areafx_ev）
            if (dmg > (int)life - 1) dmg = (int)life - 1;
            if (dmg < 0) dmg = 0;
            float dir[3] = {pos[0] - e.pos[0], 0.0f, pos[2] - e.pos[2]};
            if (!(dir[0] * dir[0] + dir[2] * dir[2] > 1e-4f)) dir[0] = 0, dir[2] = 1;
            s2a_coop_pvp_hit hf = {2, dmg, dmg > 0 ? dmg : 1, 0x15, 0x10, 7};
            if (pvp_hit_enabled()) {
                int got = pvp_hit_apply(pa, &hf, dir);
                LOG("coop pvp bomb: 爆炸命中（衰减 %d，半径 %.1f）→ 写入受击对象 %d（扣 %d，生命 %u→%u）",
                    raw, e.radius, got, got, life, life > (uint32_t)got ? life - (uint32_t)got : 0);
            } else {
                LOG("coop pvp bomb: 爆炸命中（衰减 %d，将扣 %d，只记录）", raw, dmg);
            }
        } else if (e.kind == S2A_COOP_AREAFX_THROW) {
            int r = s2a_coop_pvp_throw_hit(&e, same, victim_ok, guarding, vmtx, pos);
            if (r == 1) {
                int dmg = e.damage > S2A_COOP_PVP_DMG_MAX ? S2A_COOP_PVP_DMG_MAX : e.damage;
                if (dmg > (int)life - 1) dmg = (int)life - 1;
                if (dmg < 0) dmg = 0;
                float dir[3] = {e.dir[0], 0.0f, e.dir[2]};
                s2a_coop_pvp_hit hf = {1, dmg, dmg > 0 ? dmg : 1, 0x11, 0x14, have_dir ? 7 : 2};
                if (pvp_hit_enabled()) {
                    int got = pvp_hit_apply(pa, &hf, have_dir ? dir : NULL);
                    LOG("coop pvp throw: 投掷武器命中（威力 %d）→ 写入受击对象 %d（扣 %d，生命 %u→%u）", e.damage, got,
                        got, life, life > (uint32_t)got ? life - (uint32_t)got : 0);
                } else {
                    LOG("coop pvp throw: 投掷武器命中（将扣 %d，只记录）", dmg);
                }
            } else if (r == 2) {
                LOG("coop pvp throw: 投掷武器被盾格挡");
                float from[3] = {e.pos[0] - e.dir[0] * 2.0f, e.pos[1], e.pos[2] - e.dir[2] * 2.0f};
                pvp_guard_fx(main, pa, from);
            } else {
                LOG("coop pvp throw: 忽略（同区=%d/距离/不可受击不满足）pos=(%.2f,%.2f,%.2f)", same, e.pos[0], e.pos[1], e.pos[2]);
            }
        } else {
            int r = s2a_coop_pvp_arrow_hit(&e, same, victim_ok, guarding, vmtx, pos);
            if (r == 1) {
                s2a_coop_pvp_arrow_dmg ad = s2a_coop_pvp_arrow_damage(&e);
                int dmg = ad.damage;
                if (!foe && dmg > (int)life - 1) dmg = (int)life - 1;
                if (foe && dmg > (int)life) dmg = (int)life;
                if (dmg < 0) dmg = 0;
                float dir[3] = {e.dir[0], 0.0f, e.dir[2]};
                s2a_coop_pvp_hit hf = {ad.level, dmg, dmg > 0 ? dmg : 1, ad.kind, ad.flags, have_dir ? 7 : 2};
                if (pvp_hit_enabled()) {
                    int got = pvp_hit_apply(pa, &hf, have_dir ? dir : NULL);
                    LOG("coop pvp arrow: %s flags=%u 命中 → 写入受击对象 %d（扣 %d，生命 %u→%u）", foe ? "敌箭" : "玩家箭",
                        e.flags, got, got, life, life > (uint32_t)got ? life - (uint32_t)got : 0);
                } else {
                    LOG("coop pvp arrow: %s flags=%u 命中（将扣 %d，只记录，不扣血）", foe ? "敌箭" : "玩家箭", e.flags, dmg);
                }
                if (s2a_coop_pvp_elem_of_arrow(e.flags) >= 0) elem_native_start(main, pa, e.flags, foe);
            } else if (r == 2) {
                LOG("coop pvp arrow: %s flags=%u 被盾格挡", foe ? "敌箭" : "玩家箭", e.flags);
                float from[3] = {e.pos[0] - e.dir[0] * 2.0f, e.pos[1], e.pos[2] - e.dir[2] * 2.0f};
                pvp_guard_fx(main, pa, from);
            } else {
                LOG("coop pvp arrow: 忽略（同区=%d/距离/不可受击不满足）pos=(%.2f,%.2f,%.2f)", same, e.pos[0], e.pos[1], e.pos[2]);
            }
        }
    }
}

// F4 发送：本机箭矢 actor 飞近对端替身时发 COOP_EV_AREAFX（kind 1，参考 arrows.inc arrow_hit_send）。
// 扫本机 ProcUnit 表：箭 actor（NormalArrow / FireArrow / IceArrow / ElectricArrow / BombArrow_A / AncientArrow）
// 距本机 < 2.5 m 视为自己的箭（搭在弓上时记录威力）；拉弓中每帧扫、其他时候每 10 帧扫；速度 > 15 m/s 判为已射出；
// 每帧用上一帧到箭尖（+1.2 m）的线段与远端替身受击胶囊（足点 +0.25..1.50 m，半径 0.6 m）测交，
// 命中或停在替身旁（速度掉到 < 3 m/s 且水平距身体轴 < 1.0 m）→ AREAFX。炸弹/投掷/敌箭发送端暂未接。
static const char *const ARROW_NAMES[6] = {"NormalArrow", "BombArrow_A", "AncientArrow", "FireArrow", "IceArrow", "ElectricArrow"};
#define ARROW_OURS_M 2.5f
#define ARROW_FLY_MPS 15.0f
#define ARROW_BODY_R 0.6f
#define ARROW_STOP_R 1.0f
#define ARROW_LEN 1.2f
#define ARROW_FORGET_NS 3000000000ull
static int enemy_mine_near(const float p[3], float max_d, float src[3]);
static struct {
    uint64_t actor, unit;
    uint32_t id;
    int type, flew, done, power, fly_sent, fly_stopped, foe;
    float src[3];
    uint32_t fly_area;
    float prev[3], dir3[3], fly_dir[3], top_v;
    uint64_t last_ns, still_ns;
} g_arrows[8];
static uint32_t g_arrow_done_id[64];
static int g_arrow_done_n;
static uint64_t g_bow_ns;
static int arrow_id_done(uint32_t id) {
    if (!id) return 0;
    for (int i = 0; i < 64; i++) if (g_arrow_done_id[i] == id) return 1;
    return 0;
}
static void arrow_retire_slot(int i) {
    if (g_arrows[i].actor) {
        if (g_arrows[i].id) g_arrow_done_id[g_arrow_done_n++ % 64] = g_arrows[i].id;
        memset(&g_arrows[i], 0, sizeof g_arrows[i]);
    }
}
static int arrow_type_name(const char *n) {
    for (int i = 0; i < 6; i++) if (!strcmp(n, ARROW_NAMES[i])) return i;
    return -1;
}
static float arrow_bow_gravity(const char *bow) {
    if (!bow) return -9.8f;
    if (!strcmp(bow, "Weapon_Bow_014")) return -7.0f;   // Phrenic Bow
    if (!strcmp(bow, "Weapon_Bow_023")) return -2.8f;   // Ancient Bow
    if (!strcmp(bow, "Weapon_Bow_071") || !strcmp(bow, "Weapon_Bow_072")) return -5.0f;
    return -9.8f;
}
static void arrow_fly_stop_send(int i, const float pos[3]) {
    if (!g_arrows[i].fly_sent || g_arrows[i].fly_stopped) return;
    s2a_coop_arrow_fly e;
    memset(&e, 0, sizeof e);
    e.id = g_arrows[i].id;
    e.area = g_arrows[i].fly_area;
    e.kind = (uint8_t)g_arrows[i].type;
    e.flags = S2A_COOP_ARROW_FLY_STOP;
    memcpy(e.pos, pos, 12);
    int ok = s2a_coop_arrow_fly_ok(&e) && s2a_coop_net_send_event(S2A_COOP_EV_ARROW_FLY, &e, (int)sizeof e);
    g_arrows[i].fly_stopped = 1;
    static unsigned said;
    if (said++ < 30)
        LOG("coop arrows: 飞行 STOP %s id=%#x pos=(%.1f,%.1f,%.1f) → %s", ARROW_NAMES[g_arrows[i].type], e.id, e.pos[0],
            e.pos[1], e.pos[2], ok ? "已入队" : "入队失败");
}
static void pvp_arrows_tick(uint64_t main, uint64_t pa, const float me_foot[3]) {
    (void)main;
    static unsigned frame;
    frame++;
    uint64_t now = coop_mono_ns();
    const char *bow = g_equip.gear[2].name;
    int bow_power = bow[0] && !strncmp(bow, "Weapon_Bow_", 11) ? s2a_coop_pvp_weapon_power(bow) : 5;
    if (bow[0] && !strncmp(bow, "Weapon_Bow_", 11)) g_bow_ns = now;
    float me[3] = {me_foot[0], me_foot[1] + 1.0f, me_foot[2]};
    struct { float p[3]; char name[32]; } bows[16];
    int nbows = 0;
    int new_foe[8], nnew_foe = 0;
    if (pa && in_window(pa + PROC_UNIT, 8) && (now - g_bow_ns < 4000000000ull || frame % 10 == 0)) {
        uint64_t start = ld64(pa + PROC_UNIT), u = start;
        if (in_window(start, 0x60)) {
            uint64_t unit_vt = ld64(start);
            for (unsigned step = 0; step < 16384 && in_window(u, 0x60); step++) {
                uint64_t next = ld64(u + UNIT_NODE + 8);
                uint64_t a = ld64(u) == unit_vt ? ld64(u + UNIT_ACTOR) : 0;
                if (proc_alive(a) && in_window(a + 0x1c, 64) && in_window(a + ACTOR_MTX, 48)) {
                    const char *nm = (const char *)(uintptr_t)(a + 0x1c);
                    if (!strncmp(nm, "Weapon_Bow_", 11) && strnlen(nm, 32) < 32 && nbows < 16) {
                        const float *bm = (const float *)(uintptr_t)(a + ACTOR_MTX);
                        bows[nbows].p[0] = bm[3], bows[nbows].p[1] = bm[7], bows[nbows].p[2] = bm[11];
                        snprintf(bows[nbows].name, sizeof bows[nbows].name, "%.31s", nm);
                        nbows++;
                    }
                    if (strstr(nm, "Arrow") && strnlen(nm, 32) < 32) {
                        int ty = arrow_type_name(nm);
                        uint32_t id = ld32(a + PROC_ID);
                        if (ty >= 0 && !arrow_id_done(id)) {
                            int known = 0;
                            for (int i = 0; i < 8; i++) if (g_arrows[i].actor == a && g_arrows[i].id == id) known = 1;
                            const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
                            float p[3] = {m[3], m[7], m[11]};
                            float dx = p[0] - me[0], dy = p[1] - me[1], dz = p[2] - me[2];
                            if (!known && dx * dx + dy * dy + dz * dz < ARROW_OURS_M * ARROW_OURS_M) {
                                for (int i = 0; i < 8; i++)
                                    if (!g_arrows[i].actor) {
                                        memset(&g_arrows[i], 0, sizeof g_arrows[i]);
                                        g_arrows[i].actor = a;
                                        g_arrows[i].unit = ld64(a + PROC_UNIT);
                                        g_arrows[i].id = id;
                                        g_arrows[i].type = ty;
                                        g_arrows[i].power = bow_power < 0 ? 0 : bow_power > 400 ? 400 : bow_power;
                                        memcpy(g_arrows[i].prev, p, 12);
                                        g_arrows[i].last_ns = now;
                                        LOG("coop arrows: 弓上 %s（%s，威力 %d）", ARROW_NAMES[ty],
                                            bow[0] && !strncmp(bow, "Weapon_Bow_", 11) ? bow : "未知弓", g_arrows[i].power);
                                        break;
                                    }
                            } else if (!known) {
                                float esrc[3];
                                if (enemy_mine_near(p, 3.0f, esrc)) {
                                    for (int i = 0; i < 8; i++)
                                        if (!g_arrows[i].actor) {
                                            memset(&g_arrows[i], 0, sizeof g_arrows[i]);
                                            g_arrows[i].actor = a;
                                            g_arrows[i].unit = ld64(a + PROC_UNIT);
                                            g_arrows[i].id = id;
                                            g_arrows[i].type = ty;
                                            g_arrows[i].foe = 1;
                                            g_arrows[i].power = 4;   // 找不到敌人弓时的缺省（参考 ARROW_FOE_DMG）
                                            memcpy(g_arrows[i].src, esrc, 12);
                                            memcpy(g_arrows[i].prev, p, 12);
                                            g_arrows[i].last_ns = now;
                                            if (nnew_foe < 8) new_foe[nnew_foe++] = i;
                                            break;
                                        }
                                }
                            }
                        }
                    }
                }
                if (!in_window(next, 8)) break;
                u = next - UNIT_NODE;
                if (u == start) break;
            }
        }
    }
    for (int k = 0; k < nnew_foe; k++) {
        int i = new_foe[k];
        int bi = -1;
        float bd = 2.5f;
        for (int b = 0; b < nbows; b++) {
            float dx = bows[b].p[0] - g_arrows[i].prev[0], dy = bows[b].p[1] - g_arrows[i].prev[1],
                  dz = bows[b].p[2] - g_arrows[i].prev[2];
            float d = sqrtf(dx * dx + dy * dy + dz * dz);
            if (d < bd) bd = d, bi = b;
        }
        if (bi >= 0) g_arrows[i].power = s2a_coop_pvp_weapon_power(bows[bi].name);
        static unsigned foe_said;
        if (foe_said++ < 30)
            LOG("coop arrows: 敌箭 %s 已识别（来源敌人 %.1f m 内，威力 %d）", ARROW_NAMES[g_arrows[i].type], 3.0f,
                g_arrows[i].power);
    }
    int remote_ok = g_p2_actor && in_window(g_p2_actor + ACTOR_MTX, 48) && s2a_coop_net_remote_age_ms() >= 0 &&
                    s2a_coop_net_remote_age_ms() < 500;
    float target[3] = {0, 0, 0}, lo[3], hi[3];
    if (remote_ok) {
        const float *am = (const float *)(uintptr_t)(g_p2_actor + ACTOR_MTX);
        target[0] = am[3], target[1] = am[7], target[2] = am[11];
        lo[0] = target[0], lo[1] = target[1] + S2A_COOP_PVP_BODY_LO, lo[2] = target[2];
        hi[0] = target[0], hi[1] = target[1] + S2A_COOP_PVP_BODY_HI, hi[2] = target[2];
    }
    for (int i = 0; i < 8; i++) {
        if (!g_arrows[i].actor) continue;
        uint64_t a = g_arrows[i].actor;
        if (!proc_alive(a) || ld64(a + PROC_UNIT) != g_arrows[i].unit || ld32(a + PROC_ID) != g_arrows[i].id) {
            arrow_fly_stop_send(i, g_arrows[i].prev);
            arrow_retire_slot(i);
            continue;
        }
        float p[3];
        const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
        p[0] = m[3], p[1] = m[7], p[2] = m[11];
        if (!finite3h(p)) { arrow_fly_stop_send(i, g_arrows[i].prev); arrow_retire_slot(i); continue; }
        double dt = now > g_arrows[i].last_ns ? (double)(now - g_arrows[i].last_ns) / 1e9 : 0;
        if (dt < 0.001) continue;
        float dist = sqrtf((p[0]-g_arrows[i].prev[0])*(p[0]-g_arrows[i].prev[0]) + (p[1]-g_arrows[i].prev[1])*(p[1]-g_arrows[i].prev[1]) + (p[2]-g_arrows[i].prev[2])*(p[2]-g_arrows[i].prev[2]));
        float v = dt < 0.25 ? (float)(dist / dt) : 0;
        float prevp[3];
        memcpy(prevp, g_arrows[i].prev, 12);
        memcpy(g_arrows[i].prev, p, 12);
        g_arrows[i].last_ns = now;
        const float *orig = g_arrows[i].foe ? g_arrows[i].src : me;
        float dxm = p[0] - orig[0], dym = p[1] - orig[1], dzm = p[2] - orig[2];
        float from_me = sqrtf(dxm * dxm + dym * dym + dzm * dzm);
        if (v > ARROW_FLY_MPS && from_me > 1.5f) { g_arrows[i].flew = 1; g_arrows[i].still_ns = 0; }
        if (g_arrows[i].flew && v > 2 * ARROW_FLY_MPS && dist > 0.001f) {
            g_arrows[i].dir3[0] = (p[0] - prevp[0]) / dist;
            g_arrows[i].dir3[1] = (p[1] - prevp[1]) / dist;
            g_arrows[i].dir3[2] = (p[2] - prevp[2]) / dist;
        }
        if (g_arrows[i].flew && v > g_arrows[i].top_v) g_arrows[i].top_v = v;
        if (g_arrows[i].flew && v < 1.0f && !g_arrows[i].still_ns) {
            g_arrows[i].still_ns = now;
            arrow_fly_stop_send(i, p);
        }
        if (!g_arrows[i].foe && g_arrows[i].flew && !g_arrows[i].fly_sent && !g_arrows[i].done && g_arrows[i].id &&
            dt >= 0.004 && dt < 0.25 && v > ARROW_FLY_MPS) {
            float vel[3] = {(float)((p[0] - prevp[0]) / dt), (float)((p[1] - prevp[1]) / dt), (float)((p[2] - prevp[2]) / dt)};
            float spd = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
            if (finite3h(vel) && spd > 1.0f) {
                if (spd > 250.0f) { float sc = 250.0f / spd; vel[0] *= sc, vel[1] *= sc, vel[2] *= sc; }
                s2a_coop_arrow_fly e;
                memset(&e, 0, sizeof e);
                e.id = g_arrows[i].id;
                e.area = g_area_hash;
                e.kind = (uint8_t)g_arrows[i].type;
                e.flags = S2A_COOP_ARROW_FLY_SHOT;
                memcpy(e.pos, dist < 10.0f ? prevp : p, 12);
                memcpy(e.vel, vel, 12);
                e.gravity = arrow_bow_gravity(g_equip.gear[2].name);
                int ok = s2a_coop_arrow_fly_ok(&e) && s2a_coop_net_send_event(S2A_COOP_EV_ARROW_FLY, &e, (int)sizeof e);
                static unsigned shot_said;
                if (shot_said++ < 30)
                    LOG("coop arrows: 飞行 SHOT %s id=%#x vel=(%.1f,%.1f,%.1f) g=%.1f → %s", ARROW_NAMES[g_arrows[i].type],
                        e.id, e.vel[0], e.vel[1], e.vel[2], e.gravity, ok ? "已入队" : "入队失败");
                if (ok) { g_arrows[i].fly_sent = 1; g_arrows[i].fly_area = g_area_hash; }
            }
        }
        if (g_arrows[i].done || (g_arrows[i].flew && g_arrows[i].still_ns && now - g_arrows[i].still_ns > ARROW_FORGET_NS) ||
            (!g_arrows[i].flew && from_me > 4.0f)) {
            arrow_fly_stop_send(i, g_arrows[i].prev);
            arrow_retire_slot(i);
            continue;
        }
        if (!g_arrows[i].flew || g_arrows[i].done || !remote_ok) continue;
        float fl[3] = {p[0] - prevp[0], 0.0f, p[2] - prevp[2]};
        float fll = sqrtf(fl[0] * fl[0] + fl[2] * fl[2]);
        if (fll < 1e-4f) { fl[0] = g_arrows[i].dir3[0], fl[2] = g_arrows[i].dir3[2]; fll = sqrtf(fl[0]*fl[0] + fl[2]*fl[2]); }
        if (fll < 1e-4f) { fl[0] = 0; fl[2] = 1; fll = 1; }
        fl[0] /= fll; fl[2] /= fll;
        float to[3] = {target[0] - prevp[0], 0.0f, target[2] - prevp[2]};
        float tl = sqrtf(to[0] * to[0] + to[2] * to[2]);
        if (v > ARROW_FLY_MPS && tl > 1e-3f && (fl[0] * to[0] + fl[2] * to[2]) / tl > 0.3f) {
            g_arrows[i].fly_dir[0] = fl[0];
            g_arrows[i].fly_dir[2] = fl[2];
        }
        float tip[3] = {p[0] + g_arrows[i].dir3[0] * ARROW_LEN, p[1] + g_arrows[i].dir3[1] * ARROW_LEN,
                        p[2] + g_arrows[i].dir3[2] * ARROW_LEN};
        float d = s2a_coop_pvp_seg_seg(prevp, tip, lo, hi);
        float hx = p[0] - target[0], hz = p[2] - target[2], axis = sqrtf(hx * hx + hz * hz), up = p[1] - target[1];
        int through = v > 1.0f && d < ARROW_BODY_R;
        int stopped = g_arrows[i].top_v > 2 * ARROW_FLY_MPS && v < 3.0f && axis < ARROW_STOP_R && up > 0.3f && up < 2.1f;
        if (through || stopped) {
            int power = g_arrows[i].power;
            if (power < 0) power = 0;
            if (power > 400) power = 400;
            s2a_coop_area_fx e;
            memset(&e, 0, sizeof e);
            e.kind = g_arrows[i].foe ? S2A_COOP_AREAFX_FOE_ARROW : S2A_COOP_AREAFX_ARROW;
            e.flags = (uint8_t)g_arrows[i].type;
            e.damage = (int16_t)power;
            memcpy(e.pos, p, 12);
            float d0 = g_arrows[i].fly_dir[0] || g_arrows[i].fly_dir[2] ? g_arrows[i].fly_dir[0] : fl[0];
            float d2 = g_arrows[i].fly_dir[0] || g_arrows[i].fly_dir[2] ? g_arrows[i].fly_dir[2] : fl[2];
            e.dir[0] = d0, e.dir[2] = d2;
            e.radius = 0.0f;
            if (s2a_coop_areafx_ok(&e)) {
                arrow_fly_stop_send(i, p);
                int ok = s2a_coop_net_send_event(9, &e, (int)sizeof e);
                LOG("coop arrows: %s %s 命中替身（%s，d=%.2f m，轴距 %.2f m，威力 %d）→ AREAFX %s",
                    g_arrows[i].foe ? "敌箭" : "本机", ARROW_NAMES[g_arrows[i].type], through ? "穿身" : "停在身旁", d,
                    axis, power, ok ? "已入队发送" : "入队失败");
            }
            g_arrows[i].done = 1;
        }
    }
}


// F4 发送：敌方投掷物（参考 shots.inc，AREAFX kind 5）。敌弹按名字表识别，出现在本机运行的敌人 5 m 内、
// 不贴近本机 2 m 的；速度 >3 m/s 判飞行，与远端替身胶囊距离 ≤0.5+半径 命中 → 发 kind 5（flags=种类|击倒，
// 伤害取弹种表威力，无则 4）。火/冰/电的元素状态暂未接。
static const struct { const char *name; uint8_t cls, knock; float r; int16_t pw; } SHOT_KINDS[] = {
    {"Octarock_Bullet", 0, 0, 0.35f, 2}, {"Octarock_Bullet_L", 0, 0, 0.5f, 4},
    {"Octarock_SnowBullet", 0, 0, 0.35f, 2}, {"OctObj_Stone_01", 0, 0, 0.4f, 4},
    {"Rock_Weapon", 0, 0, 0.4f, 4}, {"Rock_Moriblin", 0, 0, 0.5f, 4},
    {"Giant_Rock_Weapon", 0, 1, 1.2f, 8}, {"Giant_Bomb_Weapon", 4, 1, 1.5f, 30},
    {"Lizalfos_IceBall", 2, 0, 0.5f, 4}, {"Lizalfos_ElectricWaterBall", 3, 0, 0.5f, 40},
    {"Lizalfos_Lava", 1, 0, 0.5f, 4}, {"Lizalfos_Water", 0, 0, 0.5f, 4},
    {"LizalfosFlame", 1, 0, 0.6f, 24}, {"LynelFlame", 1, 0, 0.8f, 4},
    {"FireRodLv1Fire", 1, 0, 0.6f, 4}, {"FireRodLv2Fire", 1, 0, 0.6f, 8},
    {"IceRodLv1Ice", 2, 0, 0.6f, 4}, {"IceRodLv2Ice", 2, 0, 0.6f, 8},
    {"ThunderRodLv1Thunder", 3, 0, 0.6f, 4}, {"ThunderRodLv2Thunder", 3, 0, 0.6f, 8},
    {"Wizzrobe_WeatherIceBall", 2, 1, 1.0f, 4},
};
#define SHOT_KIND_N ((int)(sizeof SHOT_KINDS / sizeof SHOT_KINDS[0]))
static int shot_kind_of(const char *n) {
    for (int i = 0; i < SHOT_KIND_N; i++) if (!strcmp(n, SHOT_KINDS[i].name)) return i;
    return -1;
}
static struct {
    uint64_t actor, unit;
    uint32_t id;
    int kind, flew, done;
    float prev[3], dir[3], top_v;
    uint64_t last_ns;
} g_shots[16];
static uint32_t g_shot_done_id[32];
static int g_shot_done_n;
static void pvp_shots_tick(uint64_t pa, const float me_foot[3]) {
    static unsigned frame;
    frame++;
    uint64_t now = coop_mono_ns();
    float me[3] = {me_foot[0], me_foot[1] + 1.0f, me_foot[2]};
    if (pa && in_window(pa + PROC_UNIT, 8) && frame % 10 == 1) {
        uint64_t start = ld64(pa + PROC_UNIT), u = start;
        if (in_window(start, 0x60)) {
            uint64_t unit_vt = ld64(start);
            for (unsigned step = 0; step < 16384 && in_window(u, 0x60); step++) {
                uint64_t next = ld64(u + UNIT_NODE + 8);
                uint64_t a = ld64(u) == unit_vt ? ld64(u + UNIT_ACTOR) : 0;
                if (proc_alive(a) && in_window(a + 0x1c, 64) && in_window(a + ACTOR_MTX, 48)) {
                    const char *nm = (const char *)(uintptr_t)(a + 0x1c);
                    if (strnlen(nm, 48) < 48) {
                        int kt = shot_kind_of(nm);
                        if (kt >= 0) {
                            uint32_t id = ld32(a + PROC_ID);
                            int known = 0, free_i = -1, done_id = 0;
                            for (int i = 0; i < 16; i++) {
                                if (g_shots[i].actor == a && g_shots[i].id == id) known = 1;
                                if (free_i < 0 && !g_shots[i].actor) free_i = i;
                            }
                            for (int i = 0; i < 32; i++) if (g_shot_done_id[i] == id) done_id = 1;
                            if (!known && !done_id && free_i >= 0) {
                                const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
                                float p[3] = {m[3], m[7], m[11]};
                                float dmx = p[0] - me[0], dmy = p[1] - me[1], dmz = p[2] - me[2];
                                if (dmx * dmx + dmy * dmy + dmz * dmz > 4.0f) {
                                    float src[3];
                                    if (enemy_mine_near(p, 5.0f, src)) {
                                        memset(&g_shots[free_i], 0, sizeof g_shots[free_i]);
                                        g_shots[free_i].actor = a;
                                        g_shots[free_i].unit = ld64(a + PROC_UNIT);
                                        g_shots[free_i].id = id;
                                        g_shots[free_i].kind = kt;
                                        memcpy(g_shots[free_i].prev, p, 12);
                                        g_shots[free_i].last_ns = now;
                                        static unsigned said;
                                        if (said++ < 30)
                                            LOG("coop shots: 敌弹 %s 已跟踪（敌人在 5 m 内）", nm);
                                    }
                                }
                            }
                        }
                    }
                }
                if (!in_window(next, 8)) break;
                u = next - UNIT_NODE;
                if (u == start) break;
            }
        }
    }
    int remote_ok = g_p2_actor && in_window(g_p2_actor + ACTOR_MTX, 48) && s2a_coop_net_remote_age_ms() >= 0 &&
                    s2a_coop_net_remote_age_ms() < 500;
    float target[3] = {0, 0, 0}, lo[3], hi[3];
    if (remote_ok) {
        const float *am = (const float *)(uintptr_t)(g_p2_actor + ACTOR_MTX);
        target[0] = am[3], target[1] = am[7], target[2] = am[11];
        lo[0] = target[0], lo[1] = target[1] + S2A_COOP_PVP_BODY_LO, lo[2] = target[2];
        hi[0] = target[0], hi[1] = target[1] + S2A_COOP_PVP_BODY_HI, hi[2] = target[2];
    }
    for (int i = 0; i < 16; i++) {
        if (!g_shots[i].actor) continue;
        uint64_t a = g_shots[i].actor;
        if (!proc_alive(a) || ld64(a + PROC_UNIT) != g_shots[i].unit || ld32(a + PROC_ID) != g_shots[i].id) {
            if (g_shots[i].id) g_shot_done_id[g_shot_done_n++ % 32] = g_shots[i].id;
            memset(&g_shots[i], 0, sizeof g_shots[i]);
            continue;
        }
        const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
        float p[3] = {m[3], m[7], m[11]};
        if (!finite3h(p)) { memset(&g_shots[i], 0, sizeof g_shots[i]); continue; }
        double dt = now > g_shots[i].last_ns ? (double)(now - g_shots[i].last_ns) / 1e9 : 0;
        if (dt < 0.001) continue;
        float prevp[3];
        memcpy(prevp, g_shots[i].prev, 12);
        float dseg = sqrtf((p[0]-prevp[0])*(p[0]-prevp[0]) + (p[1]-prevp[1])*(p[1]-prevp[1]) + (p[2]-prevp[2])*(p[2]-prevp[2]));
        float v = dt < 0.25 ? (float)(dseg / dt) : 0;
        memcpy(g_shots[i].prev, p, 12);
        g_shots[i].last_ns = now;
        float dmx = p[0] - me[0], dmy = p[1] - me[1], dmz = p[2] - me[2];
        float from_me = sqrtf(dmx * dmx + dmy * dmy + dmz * dmz);
        if (v > 3.0f && from_me > 1.5f) g_shots[i].flew = 1;
        if (g_shots[i].flew && v > g_shots[i].top_v) g_shots[i].top_v = v;
        if (g_shots[i].done || (!g_shots[i].flew && from_me > 8.0f) ||
            (g_shots[i].flew && v < 0.5f && g_shots[i].top_v > 3.0f)) {
            if (g_shots[i].id) g_shot_done_id[g_shot_done_n++ % 32] = g_shots[i].id;
            memset(&g_shots[i], 0, sizeof g_shots[i]);
            continue;
        }
        if (!g_shots[i].flew || !remote_ok) continue;
        if (v > 1.0f && dseg > 0.001f) {
            g_shots[i].dir[0] = (p[0] - prevp[0]) / dseg;
            g_shots[i].dir[1] = (p[1] - prevp[1]) / dseg;
            g_shots[i].dir[2] = (p[2] - prevp[2]) / dseg;
        }
        float d = s2a_coop_pvp_seg_seg(prevp, p, lo, hi);
        float hit_r = 0.5f + SHOT_KINDS[g_shots[i].kind].r;
        if (v > 3.0f && d <= hit_r) {
            int power = SHOT_KINDS[g_shots[i].kind].pw;
            if (power <= 0) power = 4;
            if (power > 400) power = 400;
            s2a_coop_area_fx e;
            memset(&e, 0, sizeof e);
            e.kind = S2A_COOP_AREAFX_FOE_SHOT;
            e.flags = (uint8_t)(SHOT_KINDS[g_shots[i].kind].cls | (SHOT_KINDS[g_shots[i].kind].knock ? 0x10 : 0));
            e.damage = (int16_t)power;
            memcpy(e.pos, p, 12);
            e.dir[0] = g_shots[i].dir[0], e.dir[2] = g_shots[i].dir[2];
            e.radius = 0.0f;
            if (s2a_coop_areafx_ok(&e)) {
                int ok = s2a_coop_net_send_event(9, &e, (int)sizeof e);
                LOG("coop shots: 敌弹 %s 命中替身（d=%.2f m，威力 %d，flags=%#x）→ AREAFX %s",
                    SHOT_KINDS[g_shots[i].kind].name, d, power, e.flags, ok ? "已入队发送" : "入队失败");
            }
            g_shots[i].done = 1;
        }
    }
}

// F4 发送：投掷武器（参考 drops.inc drops_throw_hit）。扫 ProcUnit 表跟踪本机附近的 Weapon_* 武器 actor；
// 离本机 >2.2 m 且速度 >5 m/s 连续 2 帧（或正在播 WeaponThrow）判为脱手飞行；扫掠段与替身胶囊 ≤1.2 m 发 AREAFX kind 3。
static struct {
    uint64_t actor, unit;
    uint32_t id;
    char name[32];
    int power, flying, done, fast;
    float prev[3], fly_dir[3];
    uint64_t last_ns, still_ns;
} g_throws[8];
static uint32_t g_throw_done_id[64];
static int g_throw_done_n;
static int throw_id_done(uint32_t id) {
    if (!id) return 0;
    for (int i = 0; i < 64; i++) if (g_throw_done_id[i] == id) return 1;
    return 0;
}
static void throw_retire(int i) {
    if (g_throws[i].actor) {
        if (g_throws[i].id) g_throw_done_id[g_throw_done_n++ % 64] = g_throws[i].id;
        memset(&g_throws[i], 0, sizeof g_throws[i]);
    }
}
static int throw_weapon_name(const char *n) {
    return !strncmp(n, "Weapon_Sword_", 13) || !strncmp(n, "Weapon_Lsword_", 14) || !strncmp(n, "Weapon_Spear_", 13);
}
static void pvp_throw_tick(uint64_t pa, const float me[3]) {
    static unsigned frame;
    frame++;
    uint64_t now = coop_mono_ns();
    if (pa && in_window(pa + PROC_UNIT, 8) && frame % 6 == 1) {
        uint64_t start = ld64(pa + PROC_UNIT), u = start;
        if (in_window(start, 0x60)) {
            uint64_t unit_vt = ld64(start);
            for (unsigned step = 0; step < 8192 && in_window(u, 0x60); step++) {
                uint64_t next = ld64(u + UNIT_NODE + 8);
                uint64_t a = ld64(u) == unit_vt ? ld64(u + UNIT_ACTOR) : 0;
                if (proc_alive(a) && in_window(a + 0x1c, 64) && in_window(a + ACTOR_MTX, 48)) {
                    const char *nm = (const char *)(uintptr_t)(a + 0x1c);
                    if (throw_weapon_name(nm) && strnlen(nm, 32) < 32) {
                        uint32_t id = ld32(a + PROC_ID);
                        int known = 0, free_i = -1;
                        for (int i = 0; i < 8; i++) {
                            if (g_throws[i].actor == a && g_throws[i].id == id) known = 1;
                            if (free_i < 0 && !g_throws[i].actor) free_i = i;
                        }
                        const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
                        float p[3] = {m[3], m[7], m[11]};
                        float dx = p[0] - me[0], dy = p[1] - me[1], dz = p[2] - me[2];
                        if (!known && free_i >= 0 && !throw_id_done(id) && dx * dx + dy * dy + dz * dz < 2.5f * 2.5f) {
                            memset(&g_throws[free_i], 0, sizeof g_throws[free_i]);
                            g_throws[free_i].actor = a;
                            g_throws[free_i].unit = ld64(a + PROC_UNIT);
                            g_throws[free_i].id = id;
                            snprintf(g_throws[free_i].name, sizeof g_throws[free_i].name, "%.31s", nm);
                            int pw = s2a_coop_pvp_weapon_power(nm);
                            g_throws[free_i].power = pw < 0 ? 0 : pw > 400 ? 400 : pw;
                            memcpy(g_throws[free_i].prev, p, 12);
                            g_throws[free_i].last_ns = now;
                            LOG("coop throw: 跟踪本机武器 %s（%llx，威力 %d）", g_throws[free_i].name,
                                (unsigned long long)a, g_throws[free_i].power);
                        }
                    }
                }
                if (!in_window(next, 8)) break;
                u = next - UNIT_NODE;
                if (u == start) break;
            }
        }
    }
    int remote_ok = g_p2_actor && in_window(g_p2_actor + ACTOR_MTX, 48) && s2a_coop_net_remote_age_ms() >= 0 &&
                    s2a_coop_net_remote_age_ms() < 500;
    float av[3] = {0, 0, 0};
    if (remote_ok) {
        const float *am = (const float *)(uintptr_t)(g_p2_actor + ACTOR_MTX);
        av[0] = am[3], av[1] = am[7], av[2] = am[11];
    }
    for (int i = 0; i < 8; i++) {
        if (!g_throws[i].actor) continue;
        uint64_t a = g_throws[i].actor;
        if (!proc_alive(a) || ld64(a + PROC_UNIT) != g_throws[i].unit || ld32(a + PROC_ID) != g_throws[i].id) {
            throw_retire(i);
            continue;
        }
        const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
        float p[3] = {m[3], m[7], m[11]};
        if (!finite3h(p)) { throw_retire(i); continue; }
        uint64_t now2 = coop_mono_ns();
        double dt = now2 > g_throws[i].last_ns ? (double)(now2 - g_throws[i].last_ns) / 1e9 : 0;
        if (dt < 0.001) continue;
        float prevp[3];
        memcpy(prevp, g_throws[i].prev, 12);
        float dseg = sqrtf((p[0]-prevp[0])*(p[0]-prevp[0]) + (p[1]-prevp[1])*(p[1]-prevp[1]) + (p[2]-prevp[2])*(p[2]-prevp[2]));
        float v = dt < 0.25 ? (float)(dseg / dt) : 0;
        memcpy(g_throws[i].prev, p, 12);
        g_throws[i].last_ns = now2;
        float mdx = p[0] - me[0], mdy = p[1] - me[1], mdz = p[2] - me[2];
        float md = sqrtf(mdx * mdx + mdy * mdy + mdz * mdz);
        if (!g_throws[i].flying) {
            if (v > 5.0f && md > 2.2f) {
                if (++g_throws[i].fast >= 2) {
                    g_throws[i].flying = 1;
                    LOG("coop throw: 本机 %s 脱手飞行（距本机 %.1f m，%.1f m/s，威力 %d）", g_throws[i].name, md, v,
                        g_throws[i].power);
                }
            } else g_throws[i].fast = 0;
        }
        if (md > 40.0f || (!g_throws[i].flying && md > 10.0f)) { throw_retire(i); continue; }
        if (g_throws[i].flying && !g_throws[i].done && v < 0.5f && md > 2.2f) {
            if (!g_throws[i].still_ns) g_throws[i].still_ns = now2;
            else if (now2 - g_throws[i].still_ns > 2000000000ull) { throw_retire(i); continue; }
        } else g_throws[i].still_ns = 0;
        if (g_throws[i].done || !g_throws[i].flying || !remote_ok) continue;
        float fl[3] = {p[0] - prevp[0], 0.0f, p[2] - prevp[2]};
        float fll = sqrtf(fl[0] * fl[0] + fl[2] * fl[2]);
        if (fll > 1e-4f) { fl[0] /= fll; fl[2] /= fll; }
        else { fl[0] = g_throws[i].fly_dir[0], fl[2] = g_throws[i].fly_dir[2]; }
        float to[3] = {av[0] - prevp[0], 0.0f, av[2] - prevp[2]};
        float tl = sqrtf(to[0] * to[0] + to[2] * to[2]);
        if (v > 5.0f && tl > 1e-3f && (fl[0] * to[0] + fl[2] * to[2]) / tl > 0.3f) {
            g_throws[i].fly_dir[0] = fl[0];
            g_throws[i].fly_dir[2] = fl[2];
        }
        float d = s2a_coop_pvp_throw_dist(prevp, p, av);
        if (v >= 1.5f && d <= S2A_COOP_PVP_THROW_BODY_R) {
            s2a_coop_area_fx e;
            memset(&e, 0, sizeof e);
            e.kind = S2A_COOP_AREAFX_THROW;
            e.flags = 0;
            e.damage = (int16_t)g_throws[i].power;
            memcpy(e.pos, p, 12);
            int have_fly = g_throws[i].fly_dir[0] || g_throws[i].fly_dir[2];
            e.dir[0] = have_fly ? g_throws[i].fly_dir[0] : fl[0];
            e.dir[2] = have_fly ? g_throws[i].fly_dir[2] : fl[2];
            e.radius = 0.0f;
            if (s2a_coop_areafx_ok(&e)) {
                int ok = s2a_coop_net_send_event(9, &e, (int)sizeof e);
                LOG("coop throw: 本机 %s 命中替身（%.2f m，威力 %d）→ AREAFX %s", g_throws[i].name, d, g_throws[i].power,
                    ok ? "已入队发送" : "入队失败");
            }
            g_throws[i].done = 1;
        }
    }
}

// F4 发送：遥控炸弹（参考 pvp.inc pvp_bombs）。只从手里对象 pa+0x88 跟踪 RemoteBomb*（单位表里有预置的
// 未激活 RemoteBomb 实例，按单位表扫会误跟踪）；消失前播过 Explode 且距对端 30 m 内 → 发 AREAFX kind 2
// （伤害 8，半径 4.5）；未爆炸收起不发。
static struct {
    uint64_t actor, unit;
    uint32_t id;
    int kind, exploding;
    float pos[3];
    char last_as[32];
} g_bombs[4];
static void pvp_bombs_tick(uint64_t main, uint64_t pa, const float me[3]) {
    (void)me;
    uint64_t held = pa && in_window(pa + 0x88, 8) ? ld64(pa + 0x88) : 0;
    if (in_window(held, 0x40) && *(volatile uint8_t *)(uintptr_t)(held + PROC_STATE) != 3) {
        const char *nm = (const char *)(uintptr_t)(held + 0x1c);
        if (!strncmp(nm, "RemoteBomb", 10) && strnlen(nm, 32) < 32) {
            int known = 0, free_i = -1;
            for (int i = 0; i < 4; i++) {
                if (g_bombs[i].actor == held) known = 1;
                if (free_i < 0 && !g_bombs[i].actor) free_i = i;
            }
            if (!known && free_i >= 0) {
                memset(&g_bombs[free_i], 0, sizeof g_bombs[free_i]);
                g_bombs[free_i].actor = held;
                g_bombs[free_i].unit = ld64(held + PROC_UNIT);
                g_bombs[free_i].id = ld32(held + PROC_ID);
                g_bombs[free_i].kind = strstr(nm, "Cube") ? 2 : 1;
                const float *m = (const float *)(uintptr_t)(held + ACTOR_MTX);
                g_bombs[free_i].pos[0] = m[3], g_bombs[free_i].pos[1] = m[7], g_bombs[free_i].pos[2] = m[11];
                LOG("coop bombs: 跟踪本机遥控炸弹 %s（%llx）", nm, (unsigned long long)held);
            }
        }
    }
    float rp[3] = {0, 0, 0};
    int remote_ok = g_p2_actor && in_window(g_p2_actor + ACTOR_MTX, 48) && s2a_coop_net_remote(rp, NULL);
    for (int i = 0; i < 4; i++) {
        if (!g_bombs[i].actor) continue;
        uint64_t a = g_bombs[i].actor;
        int alive = proc_alive(a) && ld64(a + PROC_UNIT) == g_bombs[i].unit && ld32(a + PROC_ID) == g_bombs[i].id;
        if (alive) {
            const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
            g_bombs[i].pos[0] = m[3], g_bombs[i].pos[1] = m[7], g_bombs[i].pos[2] = m[11];
            char as0[64], all[256];
            as0[0] = all[0] = 0;
            read_as_list(main, a, all, sizeof all, as0, sizeof as0);
            if (all[0]) snprintf(g_bombs[i].last_as, sizeof g_bombs[i].last_as, "%.31s", all);
            if (strstr(all, "Explode")) g_bombs[i].exploding = 1;
            continue;
        }
        if (g_bombs[i].exploding) {
            float dx = g_bombs[i].pos[0] - rp[0], dy = g_bombs[i].pos[1] - rp[1], dz = g_bombs[i].pos[2] - rp[2];
            float d = sqrtf(dx * dx + dy * dy + dz * dz);
            if (remote_ok && d < 30.0f) {
                s2a_coop_area_fx e;
                memset(&e, 0, sizeof e);
                e.kind = S2A_COOP_AREAFX_BOMB;
                e.flags = 0;
                e.damage = 8;
                memcpy(e.pos, g_bombs[i].pos, 12);
                e.radius = S2A_COOP_PVP_BOMB_RADIUS;
                if (s2a_coop_areafx_ok(&e)) {
                    int ok = s2a_coop_net_send_event(9, &e, (int)sizeof e);
                    LOG("coop bombs: 本机遥控炸弹爆炸（距替身 %.1f m）→ AREAFX %s", d, ok ? "已入队发送" : "入队失败");
                }
            } else {
                LOG("coop bombs: 本机遥控炸弹爆炸但距替身 %.1f m（或未知）→ 不发送", remote_ok ? d : -1.0f);
            }
        } else {
            LOG("coop bombs: 本机遥控炸弹消失但未播 Explode（最后 AS '%s'）→ 不发爆炸", g_bombs[i].last_as[0] ? g_bombs[i].last_as : "-");
        }
        memset(&g_bombs[i], 0, sizeof g_bombs[i]);
    }
}

// F4 风：对端替身挥呀哈哈扇子（Weapon_Lsword_056）时，本机站在扇子前锥形内 → 0 伤害击倒（参考 pvp.inc pvp_wind）。
#define WIND_DELAY_NS 150000000ull
static struct { int seq_seen, seq_done; uint64_t start_ns; int gusts; } g_wind;
static void pvp_wind_tick(uint64_t main, uint64_t pa, const float me[3]) {
    static int inited;
    if (!inited) { inited = 1; g_wind.seq_seen = g_wind.seq_done = -1; }
    if (!g_p2_actor || !pa) return;
    int anim = 0, seq = 0, upper = 0, useq = 0, face = 0;
    if (!s2a_coop_net_remote_anim(&anim, &seq, &upper, &useq, &face)) return;
    s2a_coop_equip eq;
    if (!s2a_coop_net_remote_equip(&eq)) return;
    int leaf = !strcmp(eq.gear[0].name, "Weapon_Lsword_056") && (eq.gear[0].bone == 1 || eq.gear[0].bone == 7);
    if (!leaf || !s2a_coop_pvp_attack_anim(anim)) return;
    if (seq == g_wind.seq_done) return;
    uint64_t now = coop_mono_ns();
    if (seq != g_wind.seq_seen) { g_wind.seq_seen = seq; g_wind.start_ns = now; return; }
    if (now - g_wind.start_ns < WIND_DELAY_NS) return;
    g_wind.seq_done = seq;
    const float *am = (const float *)(uintptr_t)(g_p2_actor + ACTOR_MTX);
    float av[3] = {am[3], am[7], am[11]};
    float yaw = s2a_coop_yaw_from_matrix(am);
    float along = 0, side = 0;
    int in = s2a_coop_pvp_wind_reach(av, yaw, me, &along, &side);
    LOG("coop wind: 对端挥呀哈哈扇子：本机在前方 %.1f m、侧向 %.1f m → %s", along, side, in ? "被吹中" : "未达到");
    if (!in) return;
    uint32_t life = 0;
    int guarding = 0;
    int ok = pvp_victim_now(main, pa, me, &life, &guarding, NULL);
    if (!ok) { LOG("coop wind: 本机当前不可受击"); return; }
    float a = yaw * 3.14159265f / 180.0f;
    float dir[3] = {sinf(a), 0.0f, cosf(a)};
    s2a_coop_pvp_hit hf = {2, 0, 1, 0x15, 0x10, 7};   // 参考 player_hit(pa, 0, 2, 0x15, 0x10, dir)
    if (pvp_hit_enabled()) {
        int got = pvp_hit_apply(pa, &hf, dir);
        g_wind.gusts++;
        LOG("coop wind: 被吹倒（DamageL，扣 0）→ 写入受击对象 %d（生命 %u）", got, life);
    } else {
        LOG("coop wind: 被吹中（只记录，不写入；S2A_COOP_PVP_HIT=1 才生效）");
    }
}

// F4 / 协议 74 接收：对端箭矢飞行（参考 arrows.inc arrow_fly_ev / arrow_fly_frame）。
// 无物理视觉替身 Dm_CoopW_<箭种>：按 SHOT 的速度/重力积分弹道，STOP 时停下；非炸弹/古代箭在落点插 6 秒。
#define ARROW_FLY_MAX 8
#define ARROW_FLY_MAX_NS 4000000000ull
#define ARROW_FLY_STOP_CAP_NS 500000000ull
#define ARROW_FLY_STUCK_NS 6000000000ull
#define ARROW_FLY_PARK_DROP 40.0f
#define ARROW_FLY_RANGE_M 250.0f
static const char *const ARROW_FLY_PUP_NAMES[6] = {
    "Dm_CoopW_NormalArrow", "Dm_CoopW_BombArrow_A", "Dm_CoopW_AncientArrow",
    "Dm_CoopW_FireArrow", "Dm_CoopW_IceArrow", "Dm_CoopW_ElectricArrow",
};
typedef struct {
    uint64_t actor, retry_ns, born_ns, last_ns, stop_ns, stuck_ns;
    uint32_t id, area;
    int kind, active, has_stop, stuck, shown, said_fail;
    char name[40];
    float pos[3], vel[3], gravity, stop_pos[3];
} arrow_fly_slot;
static arrow_fly_slot g_afly[ARROW_FLY_MAX];
static void afly_drop_actor(uint64_t main, arrow_fly_slot *s) {
    if (s->actor && av_pup_alive(s->actor)) {
        fn2_t del = (fn2_t)(uintptr_t)(main + A_DELETE_ACTOR);
        del(s->actor, 0);
    }
    s->actor = 0, s->name[0] = 0, s->shown = 0;
}
static void afly_stick(arrow_fly_slot *s, const float at[3], uint64_t now) {
    if (s->kind == S2A_COOP_ARROW_BOMB || s->kind == S2A_COOP_ARROW_ANCIENT) { s->active = 0; return; }
    s->stuck = 1, s->has_stop = 0, s->stuck_ns = now;
    memcpy(s->pos, at, 12);
    static unsigned said;
    if (said++ < 30)
        LOG("coop arrowfly: %s（%#x）停在 (%.2f, %.2f, %.2f)（显示 6 秒）", ARROW_FLY_PUP_NAMES[s->kind], s->id, at[0], at[1], at[2]);
}
static void arrow_fly_rx_tick(const float me[3]) {
    s2a_coop_arrow_fly e;
    uint64_t now = coop_mono_ns();
    while (s2a_coop_net_take_arrowfly(&e)) {
        if (!g_area_hash || e.area != g_area_hash) {
            LOG("coop arrowfly: 忽略（跨区 area=%#x 本机=%#x）", e.area, g_area_hash);
            continue;
        }
        if (e.flags == S2A_COOP_ARROW_FLY_STOP) {
            for (int i = 0; i < ARROW_FLY_MAX; i++) {
                arrow_fly_slot *s = &g_afly[i];
                if (!s->active || s->id != e.id) continue;
                float vl = sqrtf(s->vel[0] * s->vel[0] + s->vel[1] * s->vel[1] + s->vel[2] * s->vel[2]);
                float dx = e.pos[0] - s->pos[0], dy = e.pos[1] - s->pos[1], dz = e.pos[2] - s->pos[2];
                float along = vl > 1e-3f ? (dx * s->vel[0] + dy * s->vel[1] + dz * s->vel[2]) / vl : 0.0f;
                if (along <= 0.5f) afly_stick(s, e.pos, now);
                else { s->has_stop = 1; memcpy(s->stop_pos, e.pos, 12); s->stop_ns = now; }
                break;
            }
            continue;
        }
        float dx = e.pos[0] - me[0], dy = e.pos[1] - me[1], dz = e.pos[2] - me[2];
        if (dx * dx + dy * dy + dz * dz > ARROW_FLY_RANGE_M * ARROW_FLY_RANGE_M) continue;
        const char *want = ARROW_FLY_PUP_NAMES[e.kind];
        int pick = -1;
        for (int i = 0; i < ARROW_FLY_MAX && pick < 0; i++)
            if (!g_afly[i].active && g_afly[i].actor && !strcmp(g_afly[i].name, want)) pick = i;
        for (int i = 0; i < ARROW_FLY_MAX && pick < 0; i++)
            if (!g_afly[i].active && !g_afly[i].actor) pick = i;
        for (int i = 0; i < ARROW_FLY_MAX && pick < 0; i++)
            if (!g_afly[i].active) pick = i;
        if (pick < 0) {
            pick = 0;
            for (int i = 1; i < ARROW_FLY_MAX; i++) if (g_afly[i].born_ns < g_afly[pick].born_ns) pick = i;
        }
        arrow_fly_slot *s = &g_afly[pick];
        s->active = 1, s->has_stop = 0, s->shown = 0, s->stuck = 0;
        s->id = e.id, s->area = e.area, s->kind = e.kind;
        memcpy(s->pos, e.pos, 12);
        memcpy(s->vel, e.vel, 12);
        s->gravity = e.gravity;
        s->born_ns = s->last_ns = now, s->stop_ns = 0;
        static unsigned said;
        if (said++ < 30)
            LOG("coop arrowfly: 收到 SHOT %s id=%#x pos=(%.1f,%.1f,%.1f) vel=(%.1f,%.1f,%.1f)", ARROW_FLY_PUP_NAMES[e.kind],
                e.id, e.pos[0], e.pos[1], e.pos[2], e.vel[0], e.vel[1], e.vel[2]);
    }
}
static void arrow_fly_frame(uint64_t main, const float me[3]) {
    uint64_t now = coop_mono_ns();
    if (!g_area_hash || me[0] * me[0] + me[1] * me[1] + me[2] * me[2] <= 1.0f) {
        for (int i = 0; i < ARROW_FLY_MAX; i++)
            g_afly[i].active = g_afly[i].shown = g_afly[i].actor = g_afly[i].stuck = 0, g_afly[i].name[0] = 0;
        return;
    }
    for (int i = 0; i < ARROW_FLY_MAX; i++) {
        arrow_fly_slot *s = &g_afly[i];
        if (s->actor && !av_pup_alive(s->actor)) s->actor = 0, s->name[0] = 0, s->shown = 0;
        if (s->active && s->stuck) {
            float dx = s->pos[0] - me[0], dy = s->pos[1] - me[1], dz = s->pos[2] - me[2];
            if (s->area != g_area_hash || now - s->stuck_ns > ARROW_FLY_STUCK_NS ||
                dx * dx + dy * dy + dz * dz > ARROW_FLY_RANGE_M * ARROW_FLY_RANGE_M)
                s->active = s->stuck = 0;
        } else if (s->active) {
            float dx = s->pos[0] - me[0], dy = s->pos[1] - me[1], dz = s->pos[2] - me[2];
            if (s->has_stop && now - s->stop_ns > ARROW_FLY_STOP_CAP_NS && s->area == g_area_hash) afly_stick(s, s->stop_pos, now);
            else if (s->area != g_area_hash || now - s->born_ns > ARROW_FLY_MAX_NS ||
                     dx * dx + dy * dy + dz * dz > ARROW_FLY_RANGE_M * ARROW_FLY_RANGE_M ||
                     (s->has_stop && now - s->stop_ns > ARROW_FLY_STOP_CAP_NS))
                s->active = 0;
            else {
                float dt = now > s->last_ns ? (float)((now - s->last_ns) / 1e9) : 0.0f;
                if (dt > 0.1f) dt = 0.1f;
                s->last_ns = now;
                s2a_coop_arrow_fly_step(s->pos, s->vel, s->gravity, dt);
                if (s->has_stop) {
                    float ex = s->stop_pos[0] - s->pos[0], ey = s->stop_pos[1] - s->pos[1], ez = s->stop_pos[2] - s->pos[2];
                    if (ex * s->vel[0] + ey * s->vel[1] + ez * s->vel[2] <= 0.0f) afly_stick(s, s->stop_pos, now);
                }
            }
        }
        if (!s->active) {
            if (!s->actor) continue;
            if (s->shown) {
                static unsigned pd;
                if (pd++ < 30) LOG("coop arrowfly: %s（%#x）结束（停放）", s->name, s->id);
                s->shown = 0;
            }
            float m[12] = {1, 0, 0, me[0], 0, 1, 0, me[1] - ARROW_FLY_PARK_DROP, 0, 0, 1, me[2]};
            memcpy((void *)(uintptr_t)(s->actor + ACTOR_MTX), m, 48);
            memcpy((void *)(uintptr_t)(s->actor + ACTOR_MTX2), m, 48);
            continue;
        }
        const char *name = ARROW_FLY_PUP_NAMES[s->kind];
        if (s->actor && strcmp(s->name, name)) afly_drop_actor(main, s);
        float m[12];
        s2a_coop_arrow_fly_mtx(m, s->pos, s->vel);
        if (!s->actor) {
            if (now < s->retry_ns) continue;
            s->retry_ns = now + 2000000000ull;
            uint64_t a = create_actor_now(main, name, s->pos);
            if (!av_pup_alive(a)) {
                if (!s->said_fail) {
                    s->said_fail = 1;
                    LOG("coop arrowfly: 创建 %s 失败（overlay 缺包或游戏拒绝）", name);
                }
                continue;
            }
            s->actor = a;
            snprintf(s->name, sizeof s->name, "%s", name);
        }
        memcpy((void *)(uintptr_t)(s->actor + ACTOR_MTX), m, 48);
        memcpy((void *)(uintptr_t)(s->actor + ACTOR_MTX2), m, 48);
        if (!s->shown) {
            s->shown = 1;
            static unsigned sd;
            if (sd++ < 30)
                LOG("coop arrowfly: 显示 %s id=%#x actor=%#llx pos=(%.1f,%.1f,%.1f) vel=(%.1f,%.1f,%.1f)", name, s->id,
                    (unsigned long long)s->actor, s->pos[0], s->pos[1], s->pos[2], s->vel[0], s->vel[1], s->vel[2]);
        }
    }
}

// 本地区域：参考 avatar.inc local_area（A_MAP_TYPE / A_MAP_NAME 两个静态 SafeString，文本在 +8）。
static void read_guest_cstr(uint64_t addr, char *out, size_t cap) {
    if (!out || !cap) return;
    out[0] = 0;
    if (!addr) return;
    size_t i = 0;
    for (; i + 1 < cap && i < 48; i++) {
        if (!in_window(addr + i, 1)) break;
        char ch = *(volatile char *)(uintptr_t)(addr + i);
        if (!ch) break;
        out[i] = ch;
    }
    out[i] = 0;
}
static void fire_tick(uint64_t main, uint64_t pa, const float me[3]);
static void gate_tick(uint64_t main, uint64_t pa);
static void tree_tick(uint64_t main, uint64_t pa);
static int g_tramp_live;

static void tree_land_event(uint64_t main, const s2a_coop_tree *e);
static void story_tick(uint64_t main, uint64_t pa, const float me[3]);
static int story_native_start(uint64_t main, uint8_t from, const char *flow, const char *entry);
void coop_w_send_story(const char *flow, const char *entry, const float pos[3], uint32_t area);
void coop_w_send_story_req(const char *flow, const float m[12]);
void coop_w_send_story_ack(const char *flow, const char *entry, int started);
static void tree_hit_apply(uint64_t main, const s2a_coop_tree_hit *h);
void coop_w_send_tree_hit(uint32_t hash, uint32_t area, int32_t life, const float from[2]);
void coop_w_send_tree(uint32_t hash, uint32_t area, const float dir[3], int instant);
static void gate_land_event(uint64_t main, const s2a_coop_gate_ride *e);
void coop_w_send_gate_ride(const float pos[3], const char *event);
void coop_w_send_gate_leave(uint32_t area, const char *name);
static void swp_tick(uint64_t main, uint64_t pa);
static void swp_land_event(uint64_t main, const s2a_coop_switch *e);
void coop_w_send_switch(uint32_t hash, uint32_t area, int on);
static int elem_native_start(uint64_t main, uint64_t pa, int arrow_kind, int foe);
static void elem_poll_tick(uint64_t main, uint64_t pa);
static void swh_tick(uint64_t main, uint64_t pa);
static void swh_land_event(uint64_t main, const s2a_coop_switch *e);
void coop_w_send_switch_hit(uint32_t hash, uint32_t area, int on);
static void fire_land_event(uint64_t main, const s2a_coop_fire *e);
void coop_w_send_fire(uint32_t hash, uint32_t area, const float pos[3], int on, uint8_t flags);
void coop_w_send_sharedinv(const s2a_coop_sharedinv *e);
int coop_w_send_drop(const s2a_coop_drop *d);
int coop_w_send_drop_gone(uint32_t id, uint8_t reason);
int coop_w_send_chest_shut(uint32_t hash, uint32_t area, const float pos[3], uint32_t flags);
static int gdt_get_bool_flag(uint64_t main, const char *name);
static int gdt_set_bool_flag(uint64_t main, const char *name, int val);
static void chest_shut_tick(uint64_t main, uint64_t pa, const float me[3]);

// W2/W7：把网络层已校验的终态事件排空到纯状态模型（不写游戏内存；游戏适配层后续读取）。
static s2a_coop_events_apply g_ev_apply;
static int g_ev_apply_ready;
static uint32_t g_ev_apply_gen;
// W 线事件桥：本机采集 → 校验/去重/编码 → 网络；网络事件 → apply 汇态 → 适配层落地读取。
static s2a_coop_w_sender g_w_sender;
static s2a_coop_w_land g_w_land;
static int g_w_land_said;
static char g_story_flow[48], g_story_entry[48];
static uint64_t g_story_rx_echo_ns;
static int w_send_to_net(uint16_t type, const uint8_t *data, int len) {
    return s2a_coop_net_send_event(type, data, len);
}
static void w_land_apply_gone(const s2a_coop_gone *g);
static int pouch_add_item(uint64_t main, const char *name, int count);
static int pouch_remove_item(uint64_t main, const char *name, int count);
static void sharedinv_note_applied(const char *name, int32_t delta);
static void sharedinv_tick(uint64_t main);
static void drop_land_event(uint64_t main, const s2a_coop_drop *e);
static void drop_gone_land_event(uint64_t main, const s2a_coop_drop_gone *e);
static void drop_pouch_tick(void);
static void drop_reset(void);
static void enemy_body_put(uint64_t b, const float p[3], const float rot[4]);
static void w_land_tick(void) {
    s2a_coop_gone gg[4];
    int gn = s2a_coop_w_land_take_gone(&g_w_land, &g_ev_apply, gg, 4);
    for (int i = 0; i < gn; i++) w_land_apply_gone(&gg[i]);
    char keys[2][S2A_COOP_PROG_KEY];
    int kn = s2a_coop_w_land_take_prog(&g_w_land, &g_ev_apply, keys, 2);
    s2a_coop_inv_slot slots[8];
    int sn = 0;
    int inv_changed = s2a_coop_w_land_sync_inv(&g_w_land, &g_ev_apply, slots, 8, &sn);
    if ((gn || kn || inv_changed) && g_w_land_said++ < 8)
        LOG("coop 落地：读取新事件 GONE=%d 进度=%d 共享背包=%s（%d 槽）", gn, kn, inv_changed ? "变了" : "未变", sn);
}
static void coop_events_apply_tick(void) {
    // 联机会话没起来要说清楚（玩家看到的是「配置了但没连」）：每 10 秒最多一行，写明配置从哪来 / 缺什么 / 连没连上
    {
        static uint64_t said_ns;
        static int said;
        uint64_t now = coop_mono_ns();
        if (said < 6 && (!said_ns || now - said_ns > 10000000000ull)) {
            said_ns = now;
            said++;
            char src[1024] = "";
            s2a_coop_config cfg;
            int on = s2a_coop_config_get(NULL, &cfg, src, sizeof src);
            if (!on) LOG("coop 诊断：没有联机会话");
            else if (s2a_coop_net_remote_age_ms() < 0) LOG("coop 诊断：%s，等待回包", cfg.peer[0] ? "访客" : "房主");
            else LOG("coop 诊断：最近回包 %d ms 前", s2a_coop_net_remote_age_ms());
        }
    }
    if (!g_ev_apply_ready || g_ev_apply_gen != g_area_hash) {
        s2a_coop_events_apply_init(&g_ev_apply, S2A_COOP_MAX_PLAYERS, g_area_hash);
        s2a_coop_w_land_init(&g_w_land, g_area_hash);
        s2a_coop_w_sender_generation(&g_w_sender, g_area_hash);
        g_ev_apply_ready = 1;
        g_ev_apply_gen = g_area_hash;
    }
    uint64_t now_ms = coop_mono_ns() / 1000000ull;
    int world = coop_feature_on(COOP_F_WORLD);
    s2a_coop_gone g;
    while (s2a_coop_net_take_gone(&g))
        if (world) s2a_coop_events_apply_event(&g_ev_apply, S2A_COOP_EV_GONE, (const uint8_t *)&g, sizeof g, 0, now_ms);
    s2a_coop_enemy_weapon w;
    while (s2a_coop_net_take_enemy_weapon(&w))
        if (world) s2a_coop_events_apply_event(&g_ev_apply, S2A_COOP_EV_ENEMY_WEAPON, (const uint8_t *)&w, sizeof w, 0, now_ms);
    s2a_coop_enemy_weapon_rest r;
    while (s2a_coop_net_take_enemy_weapon_rest(&r))
        if (world) s2a_coop_events_apply_event(&g_ev_apply, S2A_COOP_EV_ENEMY_WEAPON_REST, (const uint8_t *)&r, sizeof r, 0, now_ms);
    uint16_t type = 0;
    uint8_t buf[116];
    int len = 0;
    uint8_t from = 0;
    while (s2a_coop_net_take_misc_event_from(&from, &type, buf, sizeof buf, &len)) {
        if (world && type == S2A_COOP_EV_REVIVE && len == (int)sizeof(s2a_coop_revive)) {
            s2a_coop_revive rv;
            if (s2a_coop_revive_decode(buf, (size_t)len, &rv))
                LOG("coop 倒地：收到来源=%d %s 目标=%u 秒数=%u（救援输入未接，只记状态）", from,
                    rv.what == S2A_COOP_REVIVE_EV_DOWNED    ? "倒地"
                    : rv.what == S2A_COOP_REVIVE_EV_UP      ? "站起"
                    : rv.what == S2A_COOP_REVIVE_EV_REVIVE  ? "被救"
                                                            : "共享死亡",
                    rv.target, rv.seconds);
        }
        if (world) s2a_coop_events_apply_event(&g_ev_apply, type, buf, (size_t)len, from, now_ms);
    }
    while (s2a_coop_net_take_progev_from(&from, &type, buf, sizeof buf, &len)) {
        if (from >= S2A_COOP_MAX_PLAYERS) continue;
        if ((type == S2A_COOP_EV_STORY || type == S2A_COOP_EV_STORYREQ || type == S2A_COOP_EV_STORY_ACK) &&
            s2a_coop_pvp_host_rules(s2a_coop_net_host_revive_hi()).story_off) continue;
        if (world && type == S2A_COOP_EV_GATE_RIDE && len == (int)sizeof(s2a_coop_gate_ride)) {
            s2a_coop_gate_ride gr;
            if (s2a_coop_gate_ride_decode(buf, (size_t)len, &gr)) gate_land_event(g_main_cache, &gr);
            continue;
        }
        if (world && type == S2A_COOP_EV_GATE_LEAVE && len == (int)sizeof(s2a_coop_gate_leave)) {
            s2a_coop_gate_leave gl;
            if (s2a_coop_gate_leave_decode(buf, (size_t)len, &gl)) {
                g_leave.on = 1;
                g_leave.until_ns = coop_mono_ns() + 30000000000ull;
                g_leave.area = gl.area;
                snprintf(g_leave.name, sizeof g_leave.name, "%s", gl.name);
                LOG("coop 出口跟随：收到对端离开 %s（30 秒内跟同一条出口）", g_leave.name);
            }
            continue;
        }
        if (world && type == S2A_COOP_EV_CHEST_SHUT && len == (int)sizeof(s2a_coop_chest_shut)) {
            s2a_coop_chest_shut cs;
            if (s2a_coop_chest_shut_decode(buf, (size_t)len, &cs)) {
                g_chest_rx.hash = cs.hash;
                g_chest_rx.area = cs.area;
                g_chest_rx.until_ns = coop_mono_ns() + 10000000000ull;
                LOG("coop 宝箱关闭：收到 hash=%u area=%08x（10 秒内在本机找同一个箱子）", cs.hash, cs.area);
            }
            continue;
        }
        if (world && type == S2A_COOP_EV_STORY && len == (int)sizeof(s2a_coop_story)) {
            s2a_coop_story st;
            if (s2a_coop_story_decode(buf, (size_t)len, &st)) {
                snprintf(g_story_flow, sizeof g_story_flow, "%s", st.flow);
                snprintf(g_story_entry, sizeof g_story_entry, "%s", st.entry);
                g_story_rx_echo_ns = coop_mono_ns() + 5000000000ull;
                int started = story_native_start(g_main_cache, from, st.flow, st.entry);
                g_story_req[from].at_ns = 0;
                coop_w_send_story_ack(st.flow, st.entry, started);   // B4：告诉对端本机起没起
                LOG("coop 过场落地：收到 %s / %s，原生 event_start %s，已回应答", st.flow, st.entry,
                    started ? "已启动" : "未生效（本机不在可启动状态或事件管理器不可用）");
            }
            continue;
        }
        if (world && type == S2A_COOP_EV_STORYREQ && len == (int)sizeof(s2a_coop_story_req)) {
            s2a_coop_story_req rq;
            if (s2a_coop_story_req_decode(buf, (size_t)len, &rq)) {
                snprintf(g_story_req[from].flow, sizeof g_story_req[from].flow, "%s", rq.flow);
                memcpy(g_story_req[from].m, rq.m, sizeof g_story_req[from].m);
                g_story_req[from].at_ns = coop_mono_ns();
                LOG("coop 过场起点：收到 %s 的起始位置 (%.2f, %.2f, %.2f)", rq.flow, rq.m[3], rq.m[7], rq.m[11]);
            }
            continue;
        }
        if (world && type == S2A_COOP_EV_PING && len == (int)sizeof(s2a_coop_ping)) {
            s2a_coop_ping pg;
            if (s2a_coop_ping_decode(buf, (size_t)len, &pg)) {
                if (!g_pings_ready) {
                    s2a_coop_pings_init(&g_pings);
                    g_pings_ready = 1;
                }
                int changed = s2a_coop_pings_apply(&g_pings, &pg, coop_mono_ns());
                LOG("coop 指点：收到来源=%d %s 玩家=%u id=%u pos=(%.1f,%.1f,%.1f) 秒数=%u（图标未接）%s", from,
                    pg.what == S2A_COOP_PING_ADD ? "标点" : "撤销", pg.owner, pg.id, pg.pos[0], pg.pos[1], pg.pos[2],
                    pg.secs, changed ? "" : "（无变化）");
            }
            continue;
        }
        if (world && type == S2A_COOP_EV_STORY_ACK && len == (int)sizeof(s2a_coop_story_ack)) {
            s2a_coop_story_ack ak;
            if (s2a_coop_story_ack_decode(buf, (size_t)len, &ak))
                LOG("coop 过场应答：%s / %s 对端%s", ak.flow, ak.entry, ak.started ? "已起" : "没起");
            continue;
        }
        if (world && (type == S2A_COOP_EV_SWITCH_HIT || type == S2A_COOP_EV_SWITCH) && len == (int)sizeof(s2a_coop_switch)) {
            s2a_coop_switch se;
            if (s2a_coop_switch_decode(buf, (size_t)len, &se) && se.area == g_area_hash) {
                if (type == S2A_COOP_EV_SWITCH_HIT) swh_land_event(g_main_cache, &se);
                else swp_land_event(g_main_cache, &se);
            }
            continue;
        }
        if (world) s2a_coop_events_apply_event(&g_ev_apply, type, buf, (size_t)len, from, now_ms);
    }
    while (s2a_coop_net_take_obj_event_from(&from, &type, buf, sizeof buf, &len)) {
        if (world && type == S2A_COOP_EV_FIRE && len == (int)sizeof(s2a_coop_fire)) {
            s2a_coop_fire fe;
            if (s2a_coop_fire_decode(buf, (size_t)len, &fe) && fe.area == g_area_hash) fire_land_event(g_main_cache, &fe);
            continue;
        }
        if (world && type == S2A_COOP_EV_TREE && len == (int)sizeof(s2a_coop_tree)) {
            s2a_coop_tree te;
            if (s2a_coop_tree_decode(buf, (size_t)len, &te) && te.area == g_area_hash) tree_land_event(g_main_cache, &te);
            continue;
        }
        if (world && type == S2A_COOP_EV_TREE_HIT && len == (int)sizeof(s2a_coop_tree_hit)) {
            s2a_coop_tree_hit th;
            if (s2a_coop_tree_hit_decode(buf, (size_t)len, &th) && th.area == g_area_hash) tree_hit_apply(g_main_cache, &th);
            continue;
        }
        if (world && type == S2A_COOP_EV_DROP && len == (int)sizeof(s2a_coop_drop)) {
            s2a_coop_drop de;
            if (s2a_coop_drop_decode(buf, (size_t)len, &de) && de.area == g_area_hash) drop_land_event(g_main_cache, &de);
        }
        if (world && type == S2A_COOP_EV_DROP_GONE && len == (int)sizeof(s2a_coop_drop_gone)) {
            s2a_coop_drop_gone dg;
            if (s2a_coop_drop_gone_decode(buf, (size_t)len, &dg)) drop_gone_land_event(g_main_cache, &dg);
        }
        if (world && type == S2A_COOP_EV_OBJ && len == (int)sizeof(s2a_coop_obj_ev)) {
            // B1：先记账 + 日志。本地副本的就位/删除要按 hash 找物件 actor，接在 objects 侧，尚未接。
            s2a_coop_obj_ev oe;
            if (s2a_coop_obj_ev_decode(buf, (size_t)len, &oe))
                LOG("coop 投放物：收到%s hash=%08x gen=%u pos=(%.2f,%.2f,%.2f) vel=(%.2f,%.2f,%.2f)（本地副本动作未接）",
                    oe.kind == S2A_COOP_OBJ_RELEASE ? "松手" : "碎掉", oe.hash, oe.gen, oe.pos[0], oe.pos[1],
                    oe.pos[2], oe.vel[0], oe.vel[1], oe.vel[2]);
        }
        if (world) s2a_coop_events_apply_event(&g_ev_apply, type, buf, (size_t)len, from, now_ms);
    }
    s2a_coop_sharedinv si;
    int inv_shared = coop_inv_shared();
    while (s2a_coop_net_take_sharedinv(&si)) {
        if (inv_shared) s2a_coop_events_apply_event(&g_ev_apply, S2A_COOP_EV_SHAREDINV, (const uint8_t *)&si, sizeof si, 0, now_ms);
        if (inv_shared && si.kind == S2A_COOP_SINV_ITEM && si.name[0]) {
            sharedinv_note_applied(si.name, si.delta);
            if (si.delta > 0) {
                if (pouch_add_item(g_main_cache, si.name, si.delta))
                    LOG("coop 共享背包落地：本机背包 +%d %s", si.delta, si.name);
                else
                    LOG("coop 共享背包落地：背包未就绪，+%d %s 未写", si.delta, si.name);
            } else if (si.delta < 0) {
                if (pouch_remove_item(g_main_cache, si.name, -si.delta))
                    LOG("coop 共享背包落地：本机背包 %d %s", si.delta, si.name);
                else
                    LOG("coop 共享背包落地：背包未就绪，%d %s 未移除", si.delta, si.name);
            }
        }
    }
    if (world) {
        s2a_coop_events_apply_frame(&g_ev_apply, now_ms);
        w_land_tick();
    }
}

static void area_tick(uint64_t main) {
    if (!main || !in_window(main + A_MAP_TYPE + 16, 8)) return;
    uint64_t tp = in_window(main + A_MAP_TYPE + 8, 8) ? ld64(main + A_MAP_TYPE + 8) : 0;
    uint64_t np = in_window(main + A_MAP_NAME + 8, 8) ? ld64(main + A_MAP_NAME + 8) : 0;
    char ty[48], nm[48], txt[96];
    read_guest_cstr(tp, ty, sizeof ty);
    read_guest_cstr(np, nm, sizeof nm);
    if (!ty[0]) return;
    uint32_t h = s2a_coop_area_hash(ty, nm, txt, sizeof txt);
    static uint32_t prev_h;
    static char prev_ty[48], prev_nm[48];
    if (!g_area_hash || h != g_area_hash) {
        if (prev_h && prev_h != h) {
            // GATE_LEAVE 发送：离开神庙（CDungeon*）或神兽（MainFieldDungeon/Remains*）且对端仍在该区内。
            int was_dungeon = !strncmp(prev_ty, "CDungeon", 8) || !strncmp(prev_nm, "MainFieldDungeon/Remains", 24);
            int rage = s2a_coop_net_remote_age_ms();
            if (was_dungeon && rage >= 0 && rage < 5000 && s2a_coop_net_remote_area() == prev_h) {
                coop_w_send_gate_leave(prev_h, prev_nm[0] ? prev_nm : prev_ty);
                LOG("coop 离开副本发送：%s（对端仍在）", prev_nm[0] ? prev_nm : prev_ty);
            }
        }
        drop_reset();
        memset(g_story_req, 0, sizeof g_story_req);
        g_area_hash = h;
        snprintf(g_area_txt, sizeof g_area_txt, "%s", txt);
        s2a_coop_net_set_area(h);
        LOG("coop area: %s（0x%08x）", txt, h);
        prev_h = h;
        snprintf(prev_ty, sizeof prev_ty, "%s", ty);
        snprintf(prev_nm, sizeof prev_nm, "%s", nm);
    }
}

// W1：对端替身生命周期（参考 avatar.inc avatar_frame）。区域不同 / 对端离线 / 不在世界内 / 状态过期 → 删除替身并清旧状态。
static void avatar_forget(uint64_t main, const char *why, int delete_pups) {
    for (int i = 0; i < 4; i++) bow_abandon(&g_bow[i]);
    g_grip = (grip_input){0};
    g_body_pose = (pose_identity){0};
    if (!g_p2_actor) return;
    LOG("coop avatar drop: %s（actor=%#llx，areas 替身 %08x / 本机 %08x）", why, (unsigned long long)g_p2_actor,
        g_p2_area, g_area_hash);
    if (delete_pups) {
        for (int k = 0; k < 6; k++) av_pup_drop(main, &g_gear_pup[k]);
        for (int i = 0; i < 3; i++) av_pup_drop(main, &g_armor_pup[i]);
        for (int i = 0; i < (int)S2A_COOP_HELD_ITEMS; i++) av_pup_drop(main, &g_held_pup[i]);
    } else {
        memset(g_gear_pup, 0, sizeof g_gear_pup);
        memset(g_armor_pup, 0, sizeof g_armor_pup);
        memset(g_held_pup, 0, sizeof g_held_pup);
    }
    g_p2_actor = 0;
    g_p2_state = 0;
    g_p2_anim_done = 0;
    g_p2_area = 0;
    g_ctx.av_track_actor = 0;
    g_outfit_key[0] = 0;
    g_pose_started = false;
    g_upper_saved = g_lower_saved = 0;
    g_pvp_rec.actor = 0;
    g_pvp_rec.have_prev = 0;
    s2a_coop_pvp_reset(&g_pvp_rec.rx, 1);
    g_wind.seq_seen = g_wind.seq_done = -1;
    g_wind.start_ns = 0;
    g_eat_rx.active = 0;
    avatar_champ_reset(main);
}
// 只统计游戏回收的替身，切区、退出和主动隐藏不累计。
static uint64_t g_p2_spawn_ns, g_avatar_drops_ns;
static int g_avatar_drops, g_avatar_paused, g_avatar_alive_ms;
static void avatar_reset_retries(void) {
    g_p2_spawn_ns = g_avatar_drops_ns = 0;
    g_avatar_drops = g_avatar_paused = g_avatar_alive_ms = 0;
}
static void avatar_recreate_drop(uint64_t now_ns) {
    if (!g_p2_spawn_ns) return;
    uint64_t alive = (now_ns - g_p2_spawn_ns) / 1000000ull;
    g_avatar_alive_ms = alive >= S2A_AVATAR_RECREATE_WINDOW_1 ? S2A_AVATAR_RECREATE_WINDOW_1 : (int)alive;
    g_p2_spawn_ns = 0;
    g_avatar_drops_ns = now_ns;
    g_avatar_drops++;
}
static int avatar_recreate_allowed(uint64_t now_ns) {
    uint64_t until = 0;
    int ok = s2a_coop_avatar_recreate_ok(now_ns, g_avatar_alive_ms, g_avatar_drops, g_avatar_drops_ns,
                                         &g_avatar_drops, &until);
    if (!ok && !g_avatar_paused) {
        g_avatar_paused = 1;
        if (until > now_ns)
            LOG("coop P2：替身连续回收 %d 次，重建暂停到第 %llu ms", g_avatar_drops,
                (unsigned long long)(until / 1000000ull));
        else
            LOG("coop P2：替身连续回收 %d 次，等场景重载或队友重新可见再建", g_avatar_drops);
    } else if (ok && g_avatar_paused) {
        g_avatar_paused = 0;
        LOG("coop P2：替身重建恢复");
    }
    return ok;
}
static int avatar_wait_for_scene(uint64_t main);

static void avatar_lifecycle_tick(uint64_t main, const float pos[3]) {
    if (!coop_feature_on(COOP_F_AVATAR)) {
        g_avatar_show = 0;
        if (g_p2_actor) avatar_forget(main, "R3 avatar=0", 0);
        return;
    }
    int local_in_world = g_area_hash != 0 && (pos[0] * pos[0] + pos[1] * pos[1] + pos[2] * pos[2]) > 1.0f;
    int age = s2a_coop_net_remote_age_ms();
    int got = age >= 0;
    uint32_t flags = s2a_coop_net_remote_flags();
    uint32_t r_area = s2a_coop_net_remote_area();
    float rp[3] = {0, 0, 0}, ryaw = 0;
    if (!s2a_coop_net_remote(rp, &ryaw)) got = 0;
    g_avatar_show = s2a_coop_avatar_visible(local_in_world, got, age, flags, rp, g_area_hash, r_area);
    if (!g_avatar_show || (g_p2_actor && g_p2_area != g_area_hash)) avatar_reset_retries();
    if (!av_pup_alive(g_p2_actor)) {
        if (g_p2_actor) avatar_forget(main, "游戏已删除替身（区域加载/死亡/回收）", 0);
        if ((g_avatar_show || g_p2_state == 2) && avatar_wait_for_scene(main)) {
            g_avatar_show = 0;
            g_p2_spawn_ns = 0;
        } else if (g_p2_spawn_ns) {
            avatar_recreate_drop(coop_mono_ns());
        }
        return;
    }
    if (g_avatar_show) return;
    const char *why = !local_in_world ? "本机不在世界内"
        : !got ? "没收到对端状态（VPN/MTU/防火墙？）"
        : age >= 3000 ? "对端状态过期"
        : !(flags & 1u) ? "对端不在世界内（加载/菜单）"
        : r_area != g_area_hash ? "不同区域"
        : "对端位置在原点";
    uint64_t now = coop_mono_ns();
    if (now - g_avatar_hide_log_ns > 10000000000ull) {
        g_avatar_hide_log_ns = now;
        LOG("coop avatar hidden: %s（age %.1f s，areas 本机 %08x vs 对端 %08x）", why, age < 0 ? -1.0 : age / 1000.0,
            g_area_hash, r_area);
    }
    int area_changed = g_p2_area && g_area_hash != g_p2_area;
    if (!area_changed) {
        bow_clear(main);
        fn2_t del = (fn2_t)(uintptr_t)(main + A_DELETE_ACTOR);
        del(g_p2_actor, 0);
        avatar_forget(main, why, 1);
    } else {
        // 本机刚换区/加载：场景卸载由游戏删除全部 actor，不能再调删除；只丢指针
        avatar_forget(main, "本机区域变化（场景加载由游戏清理 actor）", 0);
    }
}

// W2：本机已加载敌人 + 共享生命（参考 enemies.inc / enemies_frame.inc）。
// 每 2 秒走 ProcUnit 环刷新 actor（HashId 通过 actor+0x7c8 → BYML iterator 读）；每帧读 actor+0x848 生命：
//   - 生命比上次低 → 本机玩家的伤害累计 own += 差值；
//   - 初始化 base = 见过的最大满生命（1..100000）；target = base − (own − own_base) − (remote − remote_base)；
//   - 只有 target < 当前生命时写生命（对端打掉的伤害），写后同步 last 防止被算成自己的伤害；
//   - 本机列表（hash / own / LOADED）每帧交给网络层附在 SWCE 包里。
#define ENEMY_MAPOBJ 0x7c8ull
#define ENEMY_LIFE 0x848ull
#define ENEMY_TABLE 64
#define ENEMY_SCAN_NS 2000000000ull
typedef struct {
    uint32_t hash;
    char name[32];
    uint64_t actor, unit;
    uint32_t unit_id;
    float pos[3];
    int base, last;
    uint32_t own, own_base, remote_base;
    int remote_known;
    uint64_t seen_ns, wrote_ns;
    uint64_t body;
    int following, mine;
    float rot[4];
    // 被击退的物理段：刚写过共享生命 / 本机命中后 1.2 s 内不把身体拉回房主位置，让游戏自身的击退生效（参考 enemies.inc 的被击退段）
    uint64_t knock_ns;
    float put_pos[3];
    uint64_t put_ns;
    char last_host_as[32];
    char pub_as[32];
    uint64_t w_actor, w_unit, w_scan_ns, melee_prev_ns, melee_hit_ns;
    uint32_t w_id;
    char w_name[32], melee_as[32];
    int melee_have_prev;
    float melee_bp[3], melee_tp[3];
    int spawned, native, gone_sent, matrix_pos;
    uint64_t dead_ns, retry_ns, born_ns;
    uint64_t remote_seen_ns;
    // B6 生命加成：上次换算用的百分比与基线（raw = 游戏原始生命，base = 换算后的基础）
    uint32_t hp_pct;
    int32_t hp_raw, hp_base;
} enemy_slot;
static enemy_slot g_enemies[ENEMY_TABLE];
static int g_enemy_n;
static int g_players_max = 1;   // 本次会话最多见过的玩家数（含本机），只增不减
// GONE 落地：写世界旗标（GameDataMgr setBool，未加载对象靠它不再放置），再按 MainField_<name>_<hash>
// 匹配本机敌人表，已加载的直接用原生删除。
static int gdt_set_bool_flag(uint64_t main, const char *name, int val) {
    if (!main || !name || !*name || strlen(name) >= 0xe0) return 0;
    uint64_t mgr = in_window(main + A_GDT_MGR, 8) ? ld64(main + A_GDT_MGR) : 0;
    if (!mgr || !in_window(mgr, 0xbc0)) return 0;
    uint64_t vt = in_window(main + A_SAFESTRING_VT_SLOT, 8) ? ld64(main + A_SAFESTRING_VT_SLOT) : 0;
    if (!vt) return 0;
    struct {
        uint64_t vt, ptr;
        char text[0xe0];
    } ss;
    memset(&ss, 0, sizeof ss);
    ss.vt = vt + 0x10;
    snprintf(ss.text, sizeof ss.text, "%s", name);
    ss.ptr = (uint64_t)(uintptr_t)ss.text;
    fn6_t f = (fn6_t)(uintptr_t)(main + A_GDT_SET_BOOL);
    return (int)(f(mgr + 0xbb0, val ? 1 : 0, (uint64_t)(uintptr_t)&ss, 1, 1, 0) & 1);
}
// 旗标名 crc32（参考 gate.inc crc_of：标准 zlib 多项式，取反进、取反出）。
static uint32_t gdt_crc32(const char *s) {
    uint32_t c = 0xffffffffu;
    for (; s && *s; s++) {
        c ^= (uint8_t)*s;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
    }
    return ~c;
}
static int gdt_get_bool_flag(uint64_t main, const char *name) {
    if (!main || !name || !*name || strlen(name) >= 0xe0) return 0;
    uint64_t mgr = in_window(main + A_GDT_MGR, 8) ? ld64(main + A_GDT_MGR) : 0;
    if (!mgr || !in_window(mgr, 0xbc0)) return 0;
    uint64_t vt = in_window(main + A_SAFESTRING_VT_SLOT, 8) ? ld64(main + A_SAFESTRING_VT_SLOT) : 0;
    if (!vt) return 0;
    struct {
        uint64_t vt, ptr;
        char text[0xe0];
    } ss;
    memset(&ss, 0, sizeof ss);
    ss.vt = vt + 0x10;
    snprintf(ss.text, sizeof ss.text, "%s", name);
    ss.ptr = (uint64_t)(uintptr_t)ss.text;
    // 读旗标：setBool 的查询路径（参考 gdt_get_bool 的读缓冲 + crc 二分）；这里用同一 setBool 的「查询」入口：
    //   先找读缓冲 tp = *(mgr+0xc00)，按 name 的 crc 二分 flag 数组（+0x10 指针表，+0xc 是 crc，+0xb bit0 是值）。
    uint64_t tp = in_window(mgr + 0xc00, 8) ? ld64(mgr + 0xc00) : 0;
    (void)ss;
    if (!in_window(tp + 0x10, 16)) return -1;
    uint32_t count = ld32(tp + 8);
    uint64_t ptrs = ld64(tp + 0x10);
    if (!count || count > 0x20000 || !in_window(ptrs, 8ull * count)) return -1;
    uint32_t crc = gdt_crc32(name);
    uint32_t lo = 0, hi = count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        uint64_t f = ld64(ptrs + 8ull * mid);
        if (!in_window(f + 0xc, 4)) return -1;
        uint32_t fc = ld32(f + 0xc);
        if (fc == crc) return in_window(f + 0xb, 1) ? (int)(*(volatile uint8_t *)(uintptr_t)(f + 0xb) & 1u) : -1;
        if (fc < crc) lo = mid + 1;
        else hi = mid;
    }
    return 0;
}
static void enemy_set_ai_off(uint64_t a, int off);
static int enemy_attached(const enemy_slot *e) {
    return proc_alive(e->actor) && ld64(e->actor + PROC_UNIT) == e->unit && ld32(e->actor + PROC_ID) == e->unit_id;
}
// 等待中的副本已经解绑刚体，仍需关闭 AI。死亡或调用原生删除时才解除冻结。
static void enemy_end_follow(enemy_slot *e, int waiting) {
    if ((e->following || (e->spawned && !e->native)) && enemy_attached(e)) enemy_set_ai_off(e->actor, waiting);
    e->following = e->mine = e->matrix_pos = 0;
    e->body = e->put_ns = 0;
    e->last_host_as[0] = 0;
    e->melee_have_prev = 0;
    e->melee_prev_ns = e->melee_hit_ns = 0;
    e->melee_as[0] = 0;
}
static void enemy_release_follow(enemy_slot *e) {
    enemy_end_follow(e, 0);
}
static void w_land_apply_gone(const s2a_coop_gone *g) {
    int flag_ok = g_main_cache ? gdt_set_bool_flag(g_main_cache, g->flag, 1) : 0;
    int matched = 0;
    for (int k = 0; k < g_enemy_n; k++) {
        enemy_slot *e = &g_enemies[k];
        char expect[96];
        snprintf(expect, sizeof expect, "MainField_%s_%u", e->name, e->hash);
        if (strcmp(expect, g->flag)) continue;
        matched = 1;
        if (enemy_attached(e) && g_main_cache) {
            enemy_release_follow(e);
            fn2_t del = (fn2_t)(uintptr_t)(g_main_cache + A_DELETE_ACTOR);
            del(e->actor, 0);
            LOG("coop GONE 落地：删除本机敌人 %s（旗标 %s）", g->flag, flag_ok ? "已写" : "未写");
        } else {
            LOG("coop GONE 落地：本机敌人未加载 %s（旗标 %s）", g->flag, flag_ok ? "已写" : "未写");
        }
        e->actor = 0, e->unit = 0, e->body = 0, e->mine = 0, e->following = 0;
        break;
    }
    if (!matched) LOG("coop GONE 落地：本机未加载 %s，写世界旗标 %s", g->flag, flag_ok ? "成功" : "失败");
}
static uint32_t g_enemy_area;
static uint64_t g_enemy_scan_ns;
static uint32_t g_enemy_log_sig;
static int enemy_slot_by_actor(uint64_t a) {
    for (int i = 0; i < g_enemy_n; i++)
        if (g_enemies[i].actor == a && g_enemies[i].hash && g_enemies[i].unit_id == ld32(a + PROC_ID)) return i;
    return -1;
}
static uint32_t enemy_spawn_counter;
static uint32_t enemy_new_spawn_id(void) {
    if (!enemy_spawn_counter)
        enemy_spawn_counter = ((uint32_t)time(NULL) * 2654435761u ^ (uint32_t)coop_mono_ns()) & 0x03ffff00u;
    int my_id = s2a_coop_net_my_id();
    uint32_t tag = my_id <= 0 ? 0x40000000u : (((uint32_t)my_id & 7u) << 26);
    if (my_id <= 0) my_id = 0;
    (void)my_id;
    return s2a_coop_enemy_spawn_id(tag, ++enemy_spawn_counter);
}
static int enemy_find(uint32_t hash) {
    for (int i = 0; i < g_enemy_n; i++) if (g_enemies[i].hash == hash) return i;
    return -1;
}
#define ENEMY_FLAGS 0x518ull
#define ENEMY_SKIP_AI 0x40u
#define RIGID_BODY_VT 0x1b87b20ull
static int enemy_body_ok(uint64_t main, uint64_t a, uint64_t b) {
    if (!in_window(b, 0x260)) return 0;
    if (ld64(b) != main + RIGID_BODY_VT) return 0;
    const float *bp = (const float *)(uintptr_t)(b + 0x1a0);
    const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
    float dx = bp[0] - m[3], dy = bp[1] - m[7], dz = bp[2] - m[11];
    return dx * dx + dy * dy + dz * dz < 25.0f;
}
static uint64_t enemy_body_find(uint64_t main, uint64_t a) {
    uint64_t p = in_window(a + 0x578, 8) ? ld64(a + 0x578) : 0;
    uint64_t q = in_window(p + 0x80, 8) ? ld64(p + 0x80) : 0;
    uint64_t b = in_window(q + 0x410, 8) ? ld64(q + 0x410) : 0;
    if (enemy_body_ok(main, a, b)) return b;
    p = in_window(a + 0x198, 8) ? ld64(a + 0x198) : 0;
    b = in_window(p + 0x920, 8) ? ld64(p + 0x920) : 0;
    if (enemy_body_ok(main, a, b)) return b;
    p = in_window(a + 0x190, 8) ? ld64(a + 0x190) : 0;
    b = in_window(p + 0x78, 8) ? ld64(p + 0x78) : 0;
    return enemy_body_ok(main, a, b) ? b : 0;
}
static void enemy_set_ai_off(uint64_t a, int off) {
    if (!in_window(a + ENEMY_FLAGS, 1)) return;
    volatile uint8_t *f = (volatile uint8_t *)(uintptr_t)(a + ENEMY_FLAGS);
    *f = off ? (uint8_t)(*f | ENEMY_SKIP_AI) : (uint8_t)(*f & ~ENEMY_SKIP_AI);
}
static void enemy_body_put(uint64_t b, const float p[3], const float rot[4]) {
    static const uint32_t pos_at[4] = {0x1a0, 0x1b0, 0x1c0, 0x250};
    for (int k = 0; k < 4; k++) memcpy((void *)(uintptr_t)(b + pos_at[k]), p, 12);
    memcpy((void *)(uintptr_t)(b + 0x1d0), rot, 16);
    memcpy((void *)(uintptr_t)(b + 0x1e0), rot, 16);
}
static uint32_t enemy_actor_hash(uint64_t main, uint64_t a) {
    if (!in_window(a + ENEMY_MAPOBJ, 8)) return 0;
    uint64_t mo = ld64(a + ENEMY_MAPOBJ);
    if (!in_window(mo + 0x28, 16)) return 0;
    uint64_t m = g_p2_mem;
    if (!m) return 0;
    uint64_t out = m + 0x500, key = m + 0x520;
    *(volatile uint32_t *)(uintptr_t)out = 0;
    st64(key, main + A_SAFESTRING_VT);        // sead::SafeString vtable（参考 enemies.inc A_SAFESTRING_VT）
    st64(key + 8, main + A_STR_HASHID);    // "HashId" 字符串地址（参考 A_STR_HASHID）
    fn3_t f = (fn3_t)(uintptr_t)(main + A_BYML_GET_U32);   // BYML get u32
    uint64_t r = f(mo + 0x28, out, key);
    return (r & 1) ? ld32(out) : 0;
}
// SWCE MTXPOS 使用模型足点，不能再按刚体中心减一米。
#define ENEMY_MTXPOS 128u
static int enemy_loaded(const enemy_slot *e) {
    return e->actor && e->base > 0 && !e->dead_ns;
}
static float g_enemy_pub_me[3];
static void enemy_publish(void) {
    s2a_coop_enemy_entry list[S2A_COOP_ENEMY_MAX];
    memset(list, 0, sizeof list);
    int n = 0;
    int used[ENEMY_TABLE];
    memset(used, 0, sizeof used);
    // 先按离本机距离挑已加载的（最多 16 个），再用记忆中的未加载项补足
    for (int pass = 0; pass < 2 && n < S2A_COOP_ENEMY_MAX; pass++) {
        for (;;) {
            if (n >= S2A_COOP_ENEMY_MAX) break;
            int best = -1;
            float bd = 1e18f;
            for (int i = 0; i < g_enemy_n; i++) {
                if (used[i] || !g_enemies[i].hash) continue;
                int loaded = enemy_loaded(&g_enemies[i]);
                if (pass == 0 && !loaded) continue;
                float dx = g_enemies[i].pos[0] - g_enemy_pub_me[0], dy = g_enemies[i].pos[1] - g_enemy_pub_me[1],
                      dz = g_enemies[i].pos[2] - g_enemy_pub_me[2];
                float d = dx * dx + dy * dy + dz * dz;
                if (d < bd) bd = d, best = i;
            }
            if (best < 0) break;
            used[best] = 1;
            enemy_slot *es = &g_enemies[best];
            list[n].hash = es->hash;
            list[n].damage = es->own;
            list[n].flags = enemy_loaded(es) ? S2A_COOP_ENEMY_LOADED : 0;
            if (es->spawned && es->native) list[n].flags |= S2A_COOP_ENEMY_SPAWNED;
            if (es->mine && enemy_loaded(es) && (es->body || es->matrix_pos)) {
                if (es->matrix_pos) list[n].flags |= ENEMY_MTXPOS;
                list[n].flags |= S2A_COOP_ENEMY_POS;
                memcpy(list[n].pos, es->pos, sizeof list[n].pos);
                memcpy(list[n].rot, es->rot, sizeof list[n].rot);
                memcpy(list[n].as, es->pub_as, sizeof list[n].as);
            }
            n++;
        }
    }
    s2a_coop_net_set_enemies(list, n);
    int pos_n = 0;
    for (int i = 0; i < n; i++) if (list[i].flags & S2A_COOP_ENEMY_POS) pos_n++;
    {
        s2a_coop_spawn_name spn[16];
        int nsp = 0;
        for (int i = 0; i < n; i++) {
            if (!(list[i].flags & S2A_COOP_ENEMY_SPAWNED)) continue;
            int k = enemy_find(list[i].hash);
            if (k < 0) continue;
            enemy_slot *es = &g_enemies[k];
            if (!es->hash || !es->spawned || !es->native || !es->actor) continue;
            spn[nsp].id = es->hash;
            memset(spn[nsp].name, 0, sizeof spn[nsp].name);
            snprintf(spn[nsp].name, sizeof spn[nsp].name, "%s", es->name);
            nsp++;
        }
        s2a_coop_net_set_spawn_names(spn, nsp);
    }
    uint32_t sig = (uint32_t)n * 2654435761u ^ (n ? list[0].hash : 0) ^ (n ? list[0].damage * 31u : 0) ^
                   (n ? list[0].flags * 131u : 0) ^ (uint32_t)pos_n * 7919u;
    if (sig != g_enemy_log_sig) {
        g_enemy_log_sig = sig;
        LOG("coop 敌人：本机列表 %d 个（由本机运行并带位置 %d 个；首项 hash=%u 本机伤害=%u flags=%#x）", n, pos_n,
            n ? list[0].hash : 0, n ? list[0].damage : 0, n ? list[0].flags : 0);
    }
}
typedef struct {
    uint32_t hash;
    uint64_t actor, unit, body;
    uint32_t unit_id;
    char name[32];
    float pos[3];
    int32_t life;
    int score, spawned, native;
} enemy_cand;
#define ENEMY_CANDS 64
static void enemy_scan_tick(uint64_t main, uint64_t pa, const float me[3]) {
    memcpy(g_enemy_pub_me, me, sizeof g_enemy_pub_me);
    if (g_enemy_area != g_area_hash) {
        g_enemy_area = g_area_hash;
        memset(g_enemies, 0, sizeof g_enemies);
        g_enemy_n = 0;
        g_enemy_log_sig = 0;
    }
    uint64_t now = coop_mono_ns();
    if (g_enemy_scan_ns && now - g_enemy_scan_ns < ENEMY_SCAN_NS) return;
    g_enemy_scan_ns = now;
    if (!pa || !in_window(pa + PROC_UNIT, 8)) return;
    uint64_t start = ld64(pa + PROC_UNIT);
    if (!in_window(start, 0x60)) return;
    uint64_t atype = ((uint64_t (*)(void))(uintptr_t)(main + A_ACTOR_TYPE))();
    static enemy_cand cands[ENEMY_CANDS];
    int nc = 0;
    for (int i = 0; i < g_enemy_n; i++) g_enemies[i].seen_ns = 0;
    uint64_t u = start, unit_vt = ld64(start);
    int seen_enemies = 0;
    for (unsigned step = 0; step < 16384 && in_window(u, 0x60); step++) {
        uint64_t next = ld64(u + UNIT_NODE + 8);
        uint64_t a = ld64(u) == unit_vt ? ld64(u + UNIT_ACTOR) : 0;
        if (proc_alive(a) && in_window(a + 0x1c, 64) && in_window(a + ACTOR_MTX, 48)) {
            const char *nm = (const char *)(uintptr_t)(a + 0x1c);
            if (!strncmp(nm, "Enemy_", 6)) {
                seen_enemies++;
                uint64_t vt = ld64(a), isa = in_window(vt, 0x18) ? ld64(vt + 0x10) : 0;
                if (isa >= main && isa < main + 0x3000000ull && (((fn3_t)(uintptr_t)isa)(a, atype, 0) & 1)) {
                    int ex = enemy_slot_by_actor(a);
                    if (ex >= 0 && g_enemies[ex].spawned && !g_enemies[ex].native) {
                        const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
                        g_enemies[ex].pos[0] = m[3], g_enemies[ex].pos[1] = m[7], g_enemies[ex].pos[2] = m[11];
                        g_enemies[ex].seen_ns = now;
                    } else {
                        uint32_t h = enemy_actor_hash(main, a);
                        int spawned = 0;
                        if (!h) {
                            spawned = 1;
                            if (ex >= 0 && g_enemies[ex].spawned) h = g_enemies[ex].hash;
                            else h = enemy_new_spawn_id();
                        }
                        if (h && nc < ENEMY_CANDS) {
                            enemy_cand *c = &cands[nc++];
                            memset(c, 0, sizeof *c);
                            c->hash = h;
                            c->spawned = spawned;
                            c->native = spawned;
                            c->actor = a;
                            c->unit = ld64(a + PROC_UNIT);
                            c->unit_id = ld32(a + PROC_ID);
                            snprintf(c->name, sizeof c->name, "%.31s", nm);
                            const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
                            c->pos[0] = m[3], c->pos[1] = m[7], c->pos[2] = m[11];
                            c->life = in_window(a + ENEMY_LIFE, 4) ? (int32_t)ld32(a + ENEMY_LIFE) : 0;
                            c->body = enemy_body_find(main, a);
                            c->score = (c->body ? 2 : 0) + (c->life > 1 ? 1 : 0);
                        }
                    }
                }
            }
        }
        if (!in_window(next, 8)) break;
        u = next - UNIT_NODE;
        if (u == start) break;
    }
    // 按 hash 合并：同一 hash 有多个 actor 时选带物理体/生命 >1 的（活动体），并记录重复诊断
    int done_c[ENEMY_CANDS];
    memset(done_c, 0, sizeof done_c);
    for (int i = 0; i < nc; i++) {
        if (done_c[i]) continue;
        int best = i, dup = 0;
        for (int j = i + 1; j < nc; j++) {
            if (cands[j].hash != cands[i].hash) continue;
            done_c[j] = 1;
            dup++;
            if (cands[j].score > cands[best].score) best = j;
        }
        enemy_cand *c = &cands[best];
        if (dup) {
            LOG("coop 敌人诊断：hash=%u 有 %d 个 actor；选 %s act=%#llx life=%d body=%#llx（其余 dormant/次优）", c->hash,
                dup + 1, c->name, (unsigned long long)c->actor, c->life, (unsigned long long)c->body);
            static uint32_t logged_dup[16];
            static int logged_dup_n;
            int known = 0;
            for (int k = 0; k < logged_dup_n && k < 16; k++) if (logged_dup[k] == c->hash) known = 1;
            if (!known) {
                if (logged_dup_n < 16) logged_dup[logged_dup_n++] = c->hash;
                for (int j = 0; j < nc; j++) {
                    if (done_c[j] && cands[j].hash != c->hash) continue;
                    if (cands[j].hash != c->hash) continue;
                    if (&cands[j] == c) continue;
                    LOG("coop 敌人诊断：hash=%u 另一实例 %s act=%#llx life=%d body=%#llx pos=(%.1f,%.1f,%.1f)", c->hash,
                        cands[j].name, (unsigned long long)cands[j].actor, cands[j].life,
                        (unsigned long long)cands[j].body, cands[j].pos[0], cands[j].pos[1], cands[j].pos[2]);
                }
            }
        }
        int k = enemy_find(c->hash);
        if (k < 0) {
            if (g_enemy_n < ENEMY_TABLE) k = g_enemy_n++;
            else {
                k = 0;
                for (int j = 1; j < ENEMY_TABLE; j++)
                    if (g_enemies[j].seen_ns < g_enemies[k].seen_ns) k = j;
                if (g_enemies[k].actor) continue;
            }
        }
        if (k >= 0) {
            enemy_slot *e = &g_enemies[k];
            if (e->hash != c->hash) memset(e, 0, sizeof *e);
            if (e->actor != c->actor || e->unit_id != c->unit_id) {
                if (e->following) enemy_release_follow(e);
                e->base = e->mine = e->matrix_pos = 0;
                e->dead_ns = e->put_ns = 0;
                e->body = 0;
                e->following = 0;
                e->last_host_as[0] = 0;
                e->last = 0;
                e->wrote_ns = 0;
                e->hp_pct = 0;
                e->hp_raw = 0;
                e->hp_base = 0;
            }
            e->hash = c->hash;
            if (c->spawned) {
                e->spawned = 1;
                e->native = c->native;
            }
            snprintf(e->name, sizeof e->name, "%s", c->name);
            e->actor = c->actor;
            e->unit = c->unit;
            e->unit_id = c->unit_id;
            memcpy(e->pos, c->pos, 12);
            e->seen_ns = now;
        }
    }
    for (int i = 0; i < g_enemy_n; i++) {
        enemy_slot *e = &g_enemies[i];
        if (!e->actor || e->seen_ns == now) continue;
        if (e->spawned && !e->native && enemy_attached(e)) continue;
        enemy_release_follow(e);
        e->actor = 0, e->unit = 0, e->unit_id = 0;
    }
    (void)seen_enemies;
    {
        int bi = -1;
        float bd = 1e18f;
        for (int i = 0; i < g_enemy_n; i++) {
            if (!g_enemies[i].actor) continue;
            float dx = g_enemies[i].pos[0] - me[0], dy = g_enemies[i].pos[1] - me[1], dz = g_enemies[i].pos[2] - me[2];
            float d = dx * dx + dy * dy + dz * dz;
            if (d < bd) bd = d, bi = i;
        }
        static int last_bi_hash;
        static uint64_t last_log;
        if (bi >= 0 && (g_enemies[bi].hash != last_bi_hash || now - last_log > 5000000000ull)) {
            last_bi_hash = (int)g_enemies[bi].hash;
            last_log = now;
            LOG("coop 敌人：最近已加载 %s hash=%u pos=(%.1f,%.1f,%.1f) 距离 %.1f m", g_enemies[bi].name,
                g_enemies[bi].hash, g_enemies[bi].pos[0], g_enemies[bi].pos[1], g_enemies[bi].pos[2], sqrtf(bd));
        }
    }
}

// 只在实际掉到零血时通告。扫描到的未初始化对象和可重组的骷髅身体都不能写成永久击杀。
static void enemy_died(enemy_slot *e, uint64_t now) {
    enemy_release_follow(e);
    if (strstr(e->name, "_Bone") && !strstr(e->name, "_Head")) return;
    if (!e->dead_ns) e->dead_ns = now;
    if (e->spawned || e->gone_sent || !e->name[0] || strstr(e->name, "_Bone")) return;
    s2a_coop_gone gg;
    memset(&gg, 0, sizeof gg);
    snprintf(gg.flag, sizeof gg.flag, "MainField_%s_%u", e->name, e->hash);
    uint8_t gb[S2A_COOP_GONE_SIZE];
    if (s2a_coop_gone_ok(&gg) && s2a_coop_gone_encode(&gg, gb) == 1 &&
        s2a_coop_net_send_event(S2A_COOP_EV_GONE, gb, sizeof gb)) {
        e->gone_sent = 1;
        LOG("coop GONE 发送：%s", gg.flag);
    }
}

// 游戏先建立生命为 1 的对象，稍后才设置实际生命和物理体。此时加成会把占位值当作满血。
static int enemy_prepare_life(enemy_slot *e, uint64_t main, int life, uint32_t pct) {
    if (life <= 0) return life;
    if (!e->base && !e->spawned && life == 1 && !enemy_body_find(main, e->actor)) return 0;
    if (pct == e->hp_pct || strstr(e->name, "_Bone") || (life == 1 && !e->hp_raw)) return life;
    if (!e->hp_raw) e->hp_raw = life;
    int want = s2a_coop_enemy_hp_rescale(e->hp_raw, e->hp_base, life, e->hp_pct ? (int)e->hp_pct : 100, (int)pct);
    e->hp_base = s2a_coop_enemy_hp_rescale(e->hp_raw, 0, e->hp_raw, 100, (int)pct);
    e->hp_pct = pct;
    if (want != life) {
        *(volatile int32_t *)(uintptr_t)(e->actor + ENEMY_LIFE) = want;
        LOG("coop 敌人生命：%s hash=%u %d → %d（%u%%，%d 人）", e->name, e->hash, life, want, pct, g_players_max);
        if (e->base) e->base = e->hp_base, e->last = want;
    }
    return want;
}
static void enemy_life_tick(uint64_t main, uint64_t pa, const float me[3]) {
    (void)pa;
    uint64_t now = coop_mono_ns();
    int players = 1 + s2a_coop_net_remote_count();
    if (players > g_players_max) g_players_max = players;
    uint32_t pct = s2a_coop_enemy_hp_pct(s2a_coop_net_enemy_hp(), g_players_max);
    for (int i = 0; i < g_enemy_n; i++) {
        enemy_slot *e = &g_enemies[i];
        if (!e->actor) continue;
        uint64_t a = e->actor;
        if (!enemy_attached(e)) {
            e->actor = 0;
            e->retry_ns = now + 2000000000ull;
            continue;
        }
        if (!in_window(a + ENEMY_LIFE, 4)) continue;
        int32_t life = (int32_t)ld32(a + ENEMY_LIFE);
        if (life < 0 || life > 100000 || (e->dead_ns && life > 0)) continue;
        if (life > 0) {
            life = enemy_prepare_life(e, main, life, pct);
            if (!life) continue;
        }
        if (life > 0) {
            uint32_t rfl = 0;
            int fage = 99;
            int flags_ok = s2a_coop_net_remote_enemy_flags(e->hash, &rfl, &fage);
            int heard = flags_ok && fage >= 0 && fage < 1000;
            // 动态怪由生成端运行。固定怪两端都有时房主优先，否则双方会互等位置。
            int follow = e->spawned ? !e->native : !s2a_coop_net_host_mode() && heard &&
                (rfl & S2A_COOP_ENEMY_LOADED) && !(rfl & S2A_COOP_ENEMY_GUEST_RUNS);
            float rpos[3], rrot[4];
            char ras[32];
            int page = 99;
            int pos_ok = s2a_coop_net_remote_enemy_pos(e->hash, rpos, rrot, &page, ras, sizeof ras);
            if (!follow) {
                if (e->following) enemy_release_follow(e);
                if (!e->mine) {
                    e->mine = 1;
                    LOG("coop 敌人：%s hash=%u 由本机运行（AI 开，发送位置；heard=%d flags=%#x）", e->name, e->hash,
                        heard, flags_ok ? rfl : 0u);
                }
                if (in_window(a + ENEMY_FLAGS, 1) && (*(volatile uint8_t *)(uintptr_t)(a + ENEMY_FLAGS) & ENEMY_SKIP_AI))
                    enemy_set_ai_off(a, 0);
                uint64_t b = enemy_body_find(main, a);
                e->body = b;
                e->matrix_pos = 0;
                if (b) {
                    const float *bp = (const float *)(uintptr_t)(b + 0x1a0);
                    const float *bq = (const float *)(uintptr_t)(b + 0x1d0);
                    memcpy(e->pos, bp, 12);
                    memcpy(e->rot, bq, 16);
                    char as0[32] = "";
                    read_as_name(main, a, 0, as0, sizeof as0);
                    snprintf(e->pub_as, sizeof e->pub_as, "%s", as0);
                } else {
                    e->pub_as[0] = 0;
                    if (e->spawned && (!strncmp(e->name, "Enemy_Keese", 11) || strstr(e->name, "_Bone"))) {
                        const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
                        e->pos[0] = m[3], e->pos[1] = m[7], e->pos[2] = m[11];
                        mtx_quat(m, e->rot);
                        e->matrix_pos = 1;
                    }
                }
            } else {
                if (e->mine) {
                    e->mine = 0;
                    LOG("coop 敌人：%s hash=%u 房主运行（本机跟随）", e->name, e->hash);
                }
                int fresh = heard && (rfl & S2A_COOP_ENEMY_LOADED) && pos_ok && page >= 0 && page < 1000;
                if (fresh) {
                    if (!e->following) {
                        uint64_t b = enemy_body_find(main, a);
                        if (b) {
                            e->body = b;
                            memcpy(e->rot, rrot, 16);
                            e->following = 1;
                            e->last_host_as[0] = 0;
                            enemy_set_ai_off(a, 1);
                            LOG("coop 敌人：%s hash=%u 跟随房主（AI 关，body=%#llx）", e->name, e->hash,
                                (unsigned long long)b);
                        } else if (e->spawned) {
                            enemy_end_follow(e, 1);
                        }
                    } else if (!in_window(e->body, 0x260)) {
                        enemy_end_follow(e, e->spawned);
                    } else {
                        if (!(*(volatile uint8_t *)(uintptr_t)(a + ENEMY_FLAGS) & ENEMY_SKIP_AI)) enemy_set_ai_off(a, 1);
                        memcpy(e->rot, rrot, 16);
                        float wp[3] = {rpos[0], rpos[1], rpos[2]};
                        // 击退段（1.2 s）：不写身体，让游戏自身把受击者推出去；段内末尾若与房主位置离得远，下一帧靠这里拉回
                        if (now - e->knock_ns < 1200000000ull) {
                            static unsigned knock_said;
                            if (knock_said++ < 40) LOG("coop 敌人：%s hash=%u 击退段（不拉回房主位置）", e->name, e->hash);
                        } else {
                            // 自己推出去之后弹性带回：上一帧把身体放到 A、这一帧却读到离 A 很远（> 3 m），先把身体放回 A，
                            // 再按房主位置写一次，让游戏刚体在两步内收敛，而不是逐帧瞬移（真机观察：怪物只会原地前后退）
                            if (e->put_ns && now - e->put_ns > 300000000ull && in_window(e->body, 0x260)) {
                                float bp[3] = {0};
                                uint64_t bp_src = 0;
                                if (in_window(a + ACTOR_MTX, 48)) {
                                    const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
                                    bp[0] = m[3], bp[1] = m[7], bp[2] = m[11];
                                    bp_src = a;
                                }
                                (void)bp_src;
                                float dx = bp[0] - e->put_pos[0], dy = bp[1] - e->put_pos[1], dz = bp[2] - e->put_pos[2];
                                if (dx * dx + dy * dy + dz * dz > 9.0f) {
                                    enemy_body_put(e->body, e->put_pos, e->rot);
                                    static unsigned pull_said;
                                    if (pull_said++ < 40) LOG("coop 敌人：%s hash=%u 身体被推开 %.1f m，先放回再跟随", e->name, e->hash,
                                                              sqrtf(dx * dx + dy * dy + dz * dz));
                                }
                            }
                            enemy_body_put(e->body, wp, rrot);
                            memcpy(e->put_pos, wp, sizeof e->put_pos);
                            e->put_ns = now;
                        }
                        if (ras[0] && strcmp(ras, e->last_host_as)) {
                            snprintf(e->last_host_as, sizeof e->last_host_as, "%.31s", ras);
                            play_as(main, a, ras, 0, 0);
                            static unsigned as_said;
                            if (as_said++ < 40)
                                LOG("coop 敌人：%s hash=%u 跟随动作 %s", e->name, e->hash, ras);
                        }
                    }
                } else if (e->following || e->spawned) {
                    // 位置过期到回收之间，动态副本仍归生成端，不能让旧挥击跨过断收期。
                    enemy_end_follow(e, e->spawned);
                }
            }
        }
        if (e->base <= 0) {
            if (life > 0 && life <= 100000) {
                e->base = e->last = life;
                LOG("coop 敌人：%s hash=%u 满生命 %d", e->name, e->hash, life);
            }
            continue;
        }
        if (life > e->base && life <= 100000) {
            LOG("coop 敌人：%s hash=%u 满生命 %d → %d", e->name, e->hash, e->base, life);
            e->base = e->last = life;
        }
        if (e->last > 0 && life < e->last) {
            if (now - e->wrote_ns < 200000000ull) {
                e->last = life;   // 刚写过生命：忽略游戏本帧的读数过渡
            } else {
                e->own += (uint32_t)(e->last - life);
                LOG("coop 敌人：%s hash=%u 本机命中 life %d→%d（本机伤害累计 %u）", e->name, e->hash, e->last, life, e->own);
                e->last = life;
                e->knock_ns = now;
                if (life <= 0) LOG("coop 敌人：%s hash=%u 本机击杀（本机伤害累计 %u）", e->name, e->hash, e->own);
            }
        } else if (e->last == 0 && life > 0) {
            e->last = life;
        }
        if (life <= 0) {
            enemy_died(e, now);
            continue;
        }
        uint32_t rem = 0;
        // 新副本先由游戏初始化，不能把生成第一帧的临时生命当作结算基线。
        if (e->born_ns && now - e->born_ns < 1500000000ull) continue;
        if (s2a_coop_net_remote_enemy_damage(e->hash, &rem)) e->remote_known = 1;
        int target = 0;
        if (s2a_coop_enemy_share_target(e->base, e->own, e->own_base, rem, e->remote_base, &target) && target != life &&
            target < life) {
            *(volatile uint32_t *)(uintptr_t)(a + ENEMY_LIFE) = (uint32_t)target;
            LOG("coop 敌人：%s hash=%u 写入共享生命 %d→%d（本机伤害 %u，对端伤害 %u）", e->name, e->hash, life, target,
                e->own, rem);
            e->last = target;
            if (!target) enemy_died(e, now);
            e->wrote_ns = now;
            e->knock_ns = now;
        }
    }
    {
        static uint64_t diag_ns;
        if (now - diag_ns > 2000000000ull) {
            for (int i = 0; i < g_enemy_n; i++) {
                enemy_slot *e = &g_enemies[i];
                if (!e->actor) continue;
                float dx = e->pos[0] - me[0], dy = e->pos[1] - me[1], dz = e->pos[2] - me[2];
                if (dx * dx + dy * dy + dz * dz > 64.0f) continue;
                uint64_t a = e->actor;
                char as0[40] = "";
                read_as_name(main, a, 0, as0, sizeof as0);
                int32_t life = in_window(a + ENEMY_LIFE, 4) ? (int32_t)ld32(a + ENEMY_LIFE) : -1;
                uint8_t fl = in_window(a + ENEMY_FLAGS, 1) ? *(volatile uint8_t *)(uintptr_t)(a + ENEMY_FLAGS) : 0;
                uint64_t b = enemy_body_find(main, a);
                LOG("coop 敌人诊断：%s hash=%u act=%#llx 距 %.1f m life=%d base=%d last=%d own=%u flags=%#x skipAI=%d as=%s body=%#llx "
                    "mine=%d follow=%d pos=(%.1f,%.1f,%.1f)",
                    e->name, e->hash, (unsigned long long)a, sqrtf(dx * dx + dy * dy + dz * dz), life, e->base, e->last, e->own, fl,
                    (fl & ENEMY_SKIP_AI) ? 1 : 0, as0[0] ? as0 : "-", (unsigned long long)b, e->mine, e->following,
                    e->pos[0], e->pos[1], e->pos[2]);
                diag_ns = now;
                break;
            }
        }
    }
    enemy_publish();
}

// 跟随中的敌人复制体挥击打本机（参考 pvp.inc foe_melee_frame，简化版）：AS 含 "Attack" 时，找它手里的
// Weapon_*（距 Weapon_R 手骨 0.6 m 内），扫掠刀段（8 步插值）对本机受击胶囊，速度 >3 m/s 且命中距离 ≤0.6 m
// → 写本机受击（允许致命，盾牌正面格挡不扣血）。
static uint64_t foe_weapon_near(uint64_t pa, const float hand[3], char out_name[32], float *out_d) {
    if (!pa || !in_window(pa + PROC_UNIT, 8)) return 0;
    uint64_t start = ld64(pa + PROC_UNIT), u = start;
    if (!in_window(start, 0x60)) return 0;
    uint64_t unit_vt = ld64(start);
    uint64_t best_a = 0;
    float bd = 0.6f;
    for (unsigned step = 0; step < 16384 && in_window(u, 0x60); step++) {
        uint64_t next = ld64(u + UNIT_NODE + 8);
        uint64_t a = ld64(u) == unit_vt ? ld64(u + UNIT_ACTOR) : 0;
        if (proc_alive(a) && in_window(a + 0x1c, 64) && in_window(a + ACTOR_MTX, 48)) {
            const char *nm = (const char *)(uintptr_t)(a + 0x1c);
            if (!strncmp(nm, "Weapon_", 7) && strncmp(nm, "Weapon_Bow_", 11) && strncmp(nm, "Weapon_Shield_", 14) &&
                strnlen(nm, 32) < 32) {
                const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
                float dx = m[3] - hand[0], dy = m[7] - hand[1], dz = m[11] - hand[2];
                float d = sqrtf(dx * dx + dy * dy + dz * dz);
                if (d < bd) {
                    bd = d;
                    best_a = a;
                    if (out_name) snprintf(out_name, 32, "%.31s", nm);
                }
            }
        }
        if (!in_window(next, 8)) break;
        u = next - UNIT_NODE;
        if (u == start) break;
    }
    if (out_d) *out_d = best_a ? bd : 0.0f;
    return best_a;
}
static void foe_melee_tick(uint64_t main, uint64_t pa, const float me[3]) {
    if (!pvp_hit_enabled() || !pa) return;
    char as0[64], all[256];
    as0[0] = all[0] = 0;
    if (in_window(pa + ACTOR_AS, 8)) read_as_list(main, pa, all, sizeof all, as0, sizeof as0);
    uint32_t life = in_window(pa + 0x848, 4) ? ld32(pa + 0x848) : 0;
    float p2 = me[0] * me[0] + me[1] * me[1] + me[2] * me[2];
    int victim_ok = p2 > 1.0f && life > 0 && as0[0] && strncmp(as0, "Dead", 4) && strncmp(as0, "Die", 3) &&
                    strncmp(as0, "Demo", 4) &&
                    !hit_protected(main, s2a_coop_pvp_host_rules(s2a_coop_net_host_revive_hi()));
    int guarding = s2a_coop_pvp_guarding(all);
    float vmtx[12];
    memset(vmtx, 0, sizeof vmtx);
    if (in_window(pa + ACTOR_MTX, sizeof vmtx)) memcpy(vmtx, (const void *)(uintptr_t)(pa + ACTOR_MTX), sizeof vmtx);
    uint64_t now = coop_mono_ns();
    for (int i = 0; i < g_enemy_n; i++) {
        enemy_slot *e = &g_enemies[i];
        if (!e->following || !e->actor || !victim_ok) continue;
        uint64_t a = e->actor;
        if (!proc_alive(a) || e->last <= 0) continue;
        float dx = e->pos[0] - me[0], dy = e->pos[1] - me[1], dz = e->pos[2] - me[2];
        if (dx * dx + dy * dy + dz * dz > 64.0f) continue;
        char as[40] = "";
        read_as_name(main, a, 0, as, sizeof as);
        if (strcmp(as, e->melee_as)) {
            snprintf(e->melee_as, sizeof e->melee_as, "%.31s", as);
            e->melee_hit_ns = 0;
            e->melee_have_prev = 0;
        }
        if (!strstr(as, "Attack")) { e->melee_have_prev = 0; continue; }
        int walive = e->w_actor && proc_alive(e->w_actor) && ld64(e->w_actor + PROC_UNIT) == e->w_unit &&
                     ld32(e->w_actor + PROC_ID) == e->w_id;
        if (!walive && now - e->w_scan_ns > 500000000ull) {
            e->w_scan_ns = now;
            float hb[12], hand[3] = {e->pos[0], e->pos[1] + 1.0f, e->pos[2]};
            if (read_bone_matrix(main, a, "Weapon_R", hb)) hand[0] = hb[3], hand[1] = hb[7], hand[2] = hb[11];
            float wd = 0;
            char wn[32] = "";
            uint64_t wa = foe_weapon_near(pa, hand, wn, &wd);
            e->w_actor = wa;
            if (wa) e->w_unit = ld64(wa + PROC_UNIT), e->w_id = ld32(wa + PROC_ID), snprintf(e->w_name, sizeof e->w_name, "%s", wn);
            walive = wa != 0;
            static unsigned ws; if (wa && ws++ < 20)
                LOG("coop foe melee: %s hash=%u 手持 %s（手骨 %.2f m）", e->name, e->hash, wn, wd);
        }
        float tip[3], base[3], speed = 0, reach = 0;
        if (walive) {
            const float *m = (const float *)(uintptr_t)(e->w_actor + ACTOR_MTX);
            base[0] = m[3], base[1] = m[7], base[2] = m[11];
            reach = s2a_coop_pvp_weapon_reach(e->w_name);
            tip[0] = m[3] + m[1] * reach, tip[1] = m[7] + m[5] * reach, tip[2] = m[11] + m[9] * reach;
            if (e->melee_have_prev && now > e->melee_prev_ns) {
                double dt = (double)(now - e->melee_prev_ns) / 1e9;
                if (dt > 0.001 && dt < 0.25) {
                    float tx = tip[0] - e->melee_tp[0], ty = tip[1] - e->melee_tp[1], tz = tip[2] - e->melee_tp[2];
                    speed = (float)(sqrtf(tx * tx + ty * ty + tz * tz) / dt);
                }
            }
        } else {
            base[0] = e->pos[0], base[1] = e->pos[1] + 1.0f, base[2] = e->pos[2];
            memcpy(tip, base, 12);
            reach = 0.0f;
        }
        float lo[3] = {me[0], me[1] + S2A_COOP_PVP_BODY_LO, me[2]};
        float hi[3] = {me[0], me[1] + S2A_COOP_PVP_BODY_HI, me[2]};
        float best = 1e9f;
        if (walive) {
            float dn[3] = {tip[0] - base[0], tip[1] - base[1], tip[2] - base[2]};
            if (reach > 0.01f) dn[0] /= reach, dn[1] /= reach, dn[2] /= reach;
            float dp[3] = {0, 0, 0};
            if (e->melee_have_prev && reach > 0.01f)
                for (int q = 0; q < 3; q++) dp[q] = (e->melee_tp[q] - e->melee_bp[q]) / reach;
            for (int k = 1; k <= 8; k++) {
                float t = e->melee_have_prev ? k / 8.0f : 1.0f, bb[3], dd[3], tt[3];
                for (int q = 0; q < 3; q++) {
                    bb[q] = e->melee_have_prev ? e->melee_bp[q] + (base[q] - e->melee_bp[q]) * t : base[q];
                    dd[q] = e->melee_have_prev ? dp[q] + (dn[q] - dp[q]) * t : dn[q];
                    tt[q] = bb[q] + dd[q] * reach;
                }
                float d = s2a_coop_pvp_seg_seg(bb, tt, lo, hi);
                if (d < best) best = d;
            }
        } else {
            best = sqrtf(dx * dx + dy * dy + dz * dz) - 1.0f;
        }
        memcpy(e->melee_bp, base, 12);
        memcpy(e->melee_tp, tip, 12);
        e->melee_have_prev = 1;
        e->melee_prev_ns = now;
        if (speed < 3.0f || best > 0.6f || (e->melee_hit_ns && now - e->melee_hit_ns < 600000000ull)) continue;
        e->melee_hit_ns = now;
        float away[3] = {me[0] - e->pos[0], 0.0f, me[2] - e->pos[2]};
        if (!(away[0] * away[0] + away[2] * away[2] > 1e-4f)) away[0] = 0, away[2] = 1;
        if (s2a_coop_pvp_guard_blocks(guarding, vmtx, e->pos, me)) {
            LOG("coop foe melee: %s %s 被盾格挡（d=%.2f m）", e->name, walive ? e->w_name : "徒手", best);
            pvp_guard_fx(main, pa, e->pos);
            continue;
        }
        int power = walive ? s2a_coop_pvp_weapon_power(e->w_name) : 4;
        if (power < 0) power = 0;
        if (power > 400) power = 400;
        int dmg = power > (int)life ? (int)life : power;   // 敌伤允许致命（不套友伤 life-1 保底）
        s2a_coop_pvp_hit hf = {1, dmg, dmg > 0 ? dmg : 1, 0x11, 0x14, 7};
        int got = pvp_hit_apply(pa, &hf, away);
        LOG("coop foe melee: %s %s 命中（d=%.2f m，速度 %.1f，威力 %d）→ 写入受击对象 %d（扣 %d，生命 %u→%u）",
            e->name, walive ? e->w_name : "徒手", best, speed, power, got, got, life,
            life > (uint32_t)got ? life - (uint32_t)got : 0);
    }
}

static uint64_t enemy_sample_ns(uint64_t now, int ms) {
    uint64_t elapsed = (uint64_t)ms * 1000000ull;
    return now > elapsed ? now - elapsed : 0;
}

static int enemy_copy_present(enemy_slot *e, uint64_t now, uint32_t flags, int ms) {
    if (ms >= 0) {
        // 过期位置的 POS 可能已经清除，仍按该条目的年龄判断卸载和超时。
        if (!(flags & S2A_COOP_ENEMY_LOADED) || ms >= 3000) return 0;
        // 活副本只由位置续期。已死亡的编号保留到对端不再报告加载，避免同一只怪重建。
        if ((flags & S2A_COOP_ENEMY_POS) || e->dead_ns) {
            e->remote_seen_ns = enemy_sample_ns(now, ms);
            return 1;
        }
    }
    return now - e->remote_seen_ns < 3000000000ull;
}

// W2 运行时生成敌人：对端 SWCE 里带 SPAWNED 的条目（hash bit31 置位，带名字），对端运行且在加载中的，
// 本机按名字在它位置建一个副本（Enemy_* actor），明确卸载或位置断收 3 秒后删除副本。
static void enemy_spawn_copy_tick(uint64_t main, uint64_t pa) {
    (void)pa;
    s2a_coop_enemy_packet pkt;
    int age = -1;
    int have = s2a_coop_net_remote_enemies(&pkt, &age);
    int my_id = s2a_coop_net_my_id();
    uint64_t now = coop_mono_ns();
    // 合并缓存里同一个 id 可以一直存在。看该条目的 LOADED 和年龄，其他敌人的新包不能续命。
    for (int i = 0; i < g_enemy_n; i++) {
        enemy_slot *e = &g_enemies[i];
        if (!e->spawned || e->native || !e->hash) continue;
        if (e->dead_ns && e->actor && now - e->dead_ns < 3000000000ull) continue;
        uint32_t flags = 0;
        int ms = -1;
        if (!s2a_coop_net_remote_enemy_flags(e->hash, &flags, &ms)) ms = -1;
        int present = enemy_copy_present(e, now, flags, ms);
        if (present && (!e->dead_ns || !e->actor)) continue;
        if (e->actor && enemy_attached(e)) {
            if (now < e->retry_ns) continue;
            enemy_release_follow(e);
            typedef uint64_t (*delete_fn)(uint64_t, uint64_t);
            if (!(((delete_fn)(uintptr_t)(main + A_DELETE_ACTOR))(e->actor, 0) & 1)) {
                e->retry_ns = now + 500000000ull;
                if (!e->dead_ns) enemy_end_follow(e, 1);
                continue;
            }
            LOG("coop 敌人：回收副本 %s id=%#x flags=%#x age=%d", e->name, e->hash, flags, ms);
        }
        e->actor = 0;
        if (!present) memset(e, 0, sizeof *e);
    }
    if (have && age >= 0 && age < 1500) {
        for (int i = 0; i < pkt.count && i < S2A_COOP_ENEMY_MAX; i++) {
            const s2a_coop_enemy_entry *r = &pkt.e[i];
            if (!r->hash || !(r->hash & 0x80000000u) || !(r->flags & S2A_COOP_ENEMY_SPAWNED)) continue;
            int origin = (r->hash & 0x40000000u) ? 0 : (int)((r->hash >> 26) & 7u);
            if (origin == my_id) continue;
            int k = enemy_find(r->hash);
            if (k >= 0) {
                enemy_slot *old = &g_enemies[k];
                if (!old->spawned || old->native || old->actor || old->dead_ns || now < old->retry_ns) continue;
            }
            uint32_t flags;
            int ms;
            if (!s2a_coop_net_remote_enemy_flags(r->hash, &flags, &ms) || ms < 0 || ms >= 1000 ||
                !(flags & S2A_COOP_ENEMY_LOADED) || !(flags & S2A_COOP_ENEMY_POS)) continue;
            float dx = r->pos[0] - g_enemy_pub_me[0], dy = r->pos[1] - g_enemy_pub_me[1], dz = r->pos[2] - g_enemy_pub_me[2];
            if (!(dx*dx + dy*dy + dz*dz < 100.0f*100.0f)) continue;
            if (k < 0) {
                for (k = 0; k < g_enemy_n && g_enemies[k].hash; k++) {}
                if (k >= ENEMY_TABLE) continue;
            }
            char nmbuf[S2A_COOP_ENEMY_SPAWN_NAME_LEN] = "";
            if (!s2a_coop_net_remote_spawn_name(r->hash, nmbuf, sizeof nmbuf) || strncmp(nmbuf, "Enemy_", 6)) continue;
            const char *name = nmbuf;
            float at[3] = {r->pos[0], r->pos[1] - ((r->flags & ENEMY_MTXPOS) ? 0.0f : 1.0f), r->pos[2]};   // MTXPOS 时是足点
            uint64_t a = create_actor_now(main, name, at);
            if (!av_pup_alive(a)) {
                static unsigned fail_said;
                if (fail_said++ < 10)
                    LOG("coop 敌人：运行时副本 %s id=%#x 创建失败", name, r->hash);
                continue;
            }
            if (k == g_enemy_n) g_enemy_n++;
            enemy_slot *e = &g_enemies[k];
            uint32_t own = e->own;
            memset(e, 0, sizeof *e);
            e->own = own;
            e->hash = r->hash;
            e->spawned = 1;
            e->native = 0;
            e->mine = 0;
            snprintf(e->name, sizeof e->name, "%s", name);
            e->actor = a;
            e->unit = ld64(a + PROC_UNIT);
            e->unit_id = ld32(a + PROC_ID);
            enemy_set_ai_off(a, 1);
            memcpy(e->pos, at, 12);
            memcpy(e->rot, r->rot, 16);
            e->seen_ns = e->born_ns = now;
            e->remote_seen_ns = enemy_sample_ns(now, ms);
            LOG("coop 敌人：创建运行时敌人副本 %s id=%#x at (%.1f,%.1f,%.1f)", name, r->hash, at[0], at[1], at[2]);
        }
    }
}

static int enemy_mine_near(const float p[3], float max_d, float src[3]) {
    for (int i = 0; i < g_enemy_n; i++) {
        enemy_slot *e = &g_enemies[i];
        if (!e->mine || !e->actor || !in_window(e->actor + ENEMY_FLAGS, 1) || !in_window(e->actor + ACTOR_MTX, 48))
            continue;
        if (*(volatile uint8_t *)(uintptr_t)(e->actor + ENEMY_FLAGS) & ENEMY_SKIP_AI) continue;  // 冻结的复制体不射箭
        float dx = e->pos[0] - p[0], dy = e->pos[1] - p[1], dz = e->pos[2] - p[2];
        if (dx * dx + dy * dy + dz * dz <= max_d * max_d) {
            memcpy(src, e->pos, 12);
            return 1;
        }
    }
    return 0;
}

// W3 共享物理对象（参考 objects.inc 简化版）：按名字筛出可动对象，取 HashId 与主刚体；本机玩家移动后取得所有权
// 并 20 Hz 发位姿；对端拥有的对象用游戏自带的 RigidBody setTransform 每帧跟随。
#define OBJ_TABLE 32
#define OBJ_SCAN_NS 2000000000ull
#define OBJ_MOVE_M 0.20f
#define OBJ_CLAIM_M 0.50f
#define OBJ_STALE_MS 1500
typedef struct {
    uint32_t hash;
    char name[40];
    uint64_t actor, unit, body, rb;
    uint32_t unit_id;
    int owner;                  // 0 无 / 1 本机 / 2 对端
    uint16_t gen;
    float pos[3], rot[4], vel[3], last_pos[3], rest[3], put[3];
    uint64_t last_ns, found_ns;
    int have_prev, have_put, following, carried, parked;
} coop_obj_slot;
static coop_obj_slot g_objs[OBJ_TABLE];
static int g_obj_n;
static uint32_t g_obj_area;
static uint64_t g_obj_scan_ns;
static int obj_name_ok(const char *n) {
    if (!strncmp(n, "AncientBallSwitch", 17)) return 0;
    if (!strncmp(n, "AncientBall", 11) || !strncmp(n, "StoneBall", 9) || !strncmp(n, "IronBall", 8) ||
        !strncmp(n, "ElectricBall", 12) || !strncmp(n, "Barrel", 6) || !strcmp(n, "Pot") || !strncmp(n, "RockRoll", 8) ||
        !strncmp(n, "FldObj_PushRock", 15) || !strncmp(n, "FldObj_BoardIron", 16) || !strncmp(n, "FldObj_KorokStone", 17) ||
        !strncmp(n, "BoxWater", 8) || !strncmp(n, "FldObj_DeathMtArtifactTrain", 27) || !strncmp(n, "Kibako", 6) ||
        !strncmp(n, "TBox_", 5))
        return 1;
    if (strncmp(n, "Obj_", 4) && strncmp(n, "DgnObj_", 7)) return 0;
    static const char *const skip[] = {"DgnObj_Hrl_", "DgnObj_hrl_", "DgnObj_DungeonWater", "DgnObj_Pillar",
                                       "DgnObj_Entrance", "DgnObj_Goal", "DgnObj_Warp", "DgnObj_DownloadTerminal",
                                       "DgnMrgPrt", "DgnObj_SwitchStep", "Obj_Tree", "Obj_Plant", "Obj_Flower",
                                       "Obj_Mineral", "Obj_Rock", "DgnObj_BoxShutter", "DgnObj_BeamDevice_Static"};
    for (size_t i = 0; i < sizeof skip / sizeof *skip; i++)
        if (!strncmp(n, skip[i], strlen(skip[i]))) return 0;
    return 1;
}
static int obj_rb_ok(uint64_t main, uint64_t body) {
    if (!in_window(body, 0x220)) return 0;
    if (ld64(body) != main + RIGID_BODY_VT) return 0;
    uint64_t rb = in_window(body + 0x18, 8) ? ld64(body + 0x18) : 0;
    return in_window(rb, 0x80) && ld64(rb + 0x78) == body && !(ld32(rb + 0x68) & 1);
}
static int obj_rb_walk(uint64_t main, uint64_t actor, uint64_t obj, int depth, uint64_t *out) {
    const float *am = (const float *)(uintptr_t)(actor + ACTOR_MTX);
    for (uint32_t off = 0; off < 0x1000 && in_window(obj + off, 8); off += 8) {
        uint64_t p = ld64(obj + off);
        if (!in_window(p, 0x20) || (p & 7)) continue;
        if (ld64(p) == main + RIGID_BODY_VT) {
            if (obj_rb_ok(main, p)) {
                const float *bp = (const float *)(uintptr_t)(p + 0x1a0);
                float dx = bp[0] - am[3], dy = bp[1] - am[7], dz = bp[2] - am[11];
                if (dx * dx + dy * dy + dz * dz < 0.25f) {
                    *out = p;
                    return 1;
                }
            }
            continue;
        }
        if (depth < 2 && in_window(p + 0x1000, 1)) {
            if (obj_rb_walk(main, actor, p, depth + 1, out)) return 1;
        }
    }
    return 0;
}
static uint64_t obj_body_find(uint64_t main, uint64_t actor) {
    uint64_t pi = in_window(actor + 0x190, 8) ? ld64(actor + 0x190) : 0;
    uint64_t body = in_window(pi + 0x78, 8) ? ld64(pi + 0x78) : 0;
    if (obj_rb_ok(main, body)) return body;
    uint64_t b = 0;
    if (obj_rb_walk(main, actor, actor, 0, &b)) return b;
    return 0;
}
static void obj_scan_tick(uint64_t main, uint64_t pa) {
    if (g_obj_area != g_area_hash) {
        g_obj_area = g_area_hash;
        memset(g_objs, 0, sizeof g_objs);
        g_obj_n = 0;
    }
    uint64_t now = coop_mono_ns();
    if (g_obj_scan_ns && now - g_obj_scan_ns < OBJ_SCAN_NS) return;
    g_obj_scan_ns = now;
    if (!pa || !in_window(pa + PROC_UNIT, 8)) return;
    uint64_t start = ld64(pa + PROC_UNIT), u = start;
    if (!in_window(start, 0x60)) return;
    uint64_t unit_vt = ld64(start);
    uint64_t atype = ((uint64_t (*)(void))(uintptr_t)(main + A_ACTOR_TYPE))();
    int found = 0;
    for (unsigned step = 0; step < 16384 && in_window(u, 0x60); step++) {
        uint64_t next = ld64(u + UNIT_NODE + 8);
        uint64_t a = ld64(u) == unit_vt ? ld64(u + UNIT_ACTOR) : 0;
        if (proc_alive(a) && in_window(a + 0x1c, 64) && in_window(a + ACTOR_MTX, 48)) {
            const char *nm = (const char *)(uintptr_t)(a + 0x1c);
            if (obj_name_ok(nm) && strnlen(nm, 40) < 40) {
                uint64_t vt = ld64(a), isa = in_window(vt, 0x18) ? ld64(vt + 0x10) : 0;
                if (isa >= main && isa < main + 0x3000000ull && (((fn3_t)(uintptr_t)isa)(a, atype, 0) & 1)) {
                    int known = 0;
                    for (int i = 0; i < g_obj_n; i++)
                        if (g_objs[i].actor == a && g_objs[i].hash) { known = 1; break; }
                    if (known) continue;
                    uint32_t h = enemy_actor_hash(main, a);
                    if (!h) continue;
                    uint64_t body = obj_body_find(main, a);
                    if (!body) continue;
                    int k = -1;
                    for (int i = 0; i < g_obj_n; i++) if (g_objs[i].hash == h) { k = i; break; }
                    if (k < 0) {
                        if (g_obj_n >= OBJ_TABLE) continue;
                        k = g_obj_n++;
                    }
                    coop_obj_slot *o = &g_objs[k];
                    if (o->actor != a) {
                        o->actor = a;
                        o->unit = ld64(a + PROC_UNIT);
                        o->unit_id = ld32(a + PROC_ID);
                        o->owner = 0;
                        o->gen = 0;
                        o->have_prev = 0;
                        o->have_put = 0;
                        o->following = 0;
                        o->found_ns = now;
                    }
                    o->hash = h;
                    snprintf(o->name, sizeof o->name, "%.39s", nm);
                    o->body = body;
                    o->rb = ld64(body + 0x18);
                    const float *m = (const float *)(uintptr_t)(body + 0x1a0);
                    memcpy(o->pos, m, 12);
                    memcpy(o->last_pos, o->pos, 12);
                    memcpy(o->rest, o->pos, 12);
                    memcpy(o->rot, (const void *)(uintptr_t)(body + 0x1d0), 16);
                    o->last_ns = now;
                    found++;
                }
            }
        }
        if (!in_window(next, 8)) break;
        u = next - UNIT_NODE;
        if (u == start) break;
    }
    (void)found;
}
#define A_RB_SET_LINVEL 0x12d3210ull
static int obj_rb_get_vel(uint64_t rb, float out[3]) {
    uint64_t ma = in_window(rb + 0xb8, 8) ? ld64(rb + 0xb8) : 0;
    uint64_t vt = in_window(ma, 8) ? ld64(ma) : 0;
    uint64_t fn = in_window(vt + 0x58, 8) ? ld64(vt + 0x58) : 0;
    uint64_t m = g_p2_mem;
    if (!in_window(fn, 4) || !m) return 0;
    memset((void *)(uintptr_t)(m + 0x680), 0, 12);
    fn2_t f = (fn2_t)(uintptr_t)fn;
    f(ma, m + 0x680);
    memcpy(out, (const void *)(uintptr_t)(m + 0x680), 12);
    return finite3h(out);
}
static void obj_rb_set_vel(uint64_t main, uint64_t rb, const float v[3]) {
    uint64_t m = g_p2_mem;
    if (!m || !in_window(rb, 0x80) || !finite3h(v)) return;
    memcpy((void *)(uintptr_t)(m + 0x690), v, 12);
    typedef void (*fn3f_t)(float, uint64_t, uint64_t);
    fn3f_t f = (fn3f_t)(uintptr_t)(main + A_RB_SET_LINVEL);
    f(0.0f, rb, m + 0x690);
}
static void obj_set_transform(uint64_t main, uint64_t rb, const float pos[3], const float rot[4]) {
    uint64_t m = g_p2_mem;
    if (!m || !in_window(rb, 0x80)) return;
    float mtx[12];
    quat_to_mtx(rot, pos, mtx);
    memcpy((void *)(uintptr_t)(m + 0x600), mtx, 48);
    fn3_t f = (fn3_t)(uintptr_t)(main + A_RB_SET_TRANSFORM);
    f(rb, m + 0x600, 1);
}
static void objects_tick(uint64_t main, uint64_t pa) {
    uint64_t held_obj = pa && in_window(pa + 0x88, 8) ? ld64(pa + 0x88) : 0;
    obj_scan_tick(main, pa);
    uint64_t now = coop_mono_ns();
    s2a_coop_obj out[S2A_COOP_OBJ_MAX];
    memset(out, 0, sizeof out);
    int on = 0;
    for (int i = 0; i < g_obj_n; i++) {
        coop_obj_slot *o = &g_objs[i];
        if (!o->hash || !o->actor) continue;
        uint64_t a = o->actor;
        if (!proc_alive(a) || ld64(a + PROC_UNIT) != o->unit || ld32(a + PROC_ID) != o->unit_id ||
            !obj_rb_ok(main, o->body)) {
            memset(o, 0, sizeof *o);
            continue;
        }
        const float *m = (const float *)(uintptr_t)(o->body + 0x1a0);
        float p[3] = {m[0], m[1], m[2]};
        const float *q = (const float *)(uintptr_t)(o->body + 0x1d0);
        memcpy(o->rot, q, 16);
        double dt = o->have_prev && now > o->last_ns ? (double)(now - o->last_ns) / 1e9 : 0;
        float gv[3];
        if (obj_rb_get_vel(o->rb, gv)) {
            for (int k = 0; k < 3; k++) o->vel[k] = fabsf(gv[k]) <= 25.0f ? gv[k] : 0.0f;
        } else if (dt > 0.001 && dt < 0.25) {
            for (int k = 0; k < 3; k++) {
                float v = (float)((p[k] - o->pos[k]) / dt);
                o->vel[k] = fabsf(v) <= 25.0f ? v : 0.0f;
            }
        } else if (dt >= 0.25) {
            memset(o->vel, 0, sizeof o->vel);
        }
        memcpy(o->pos, p, 12);
        o->last_ns = now;
        o->have_prev = 1;
        s2a_coop_obj ro;
        int rage = -1;
        int have_ro = s2a_coop_net_remote_object(o->hash, &ro, &rage);
        int theirs = have_ro && rage >= 0 && rage < OBJ_STALE_MS && (ro.flags & S2A_COOP_OBJ_OWNED);
        int carried_now = held_obj && held_obj == o->actor;
        o->carried = carried_now;
        if (o->owner == 1) {
            // 本机拥有：若对端以更新的 gen（或同 gen 更小 pid）抢占，则交给对端
            if (theirs && (ro.gen > o->gen || (ro.gen == o->gen && ro.pid < (uint8_t)(s2a_coop_net_my_id() > 0 ? s2a_coop_net_my_id() : 0)))) {
                LOG("coop 对象：%s hash=%u 所有权交给对端（gen %u → %u，pid %u）", o->name, o->hash, o->gen, ro.gen, ro.pid);
                o->owner = 2;
                o->gen = ro.gen;
                o->following = 0;
            }
        } else {
            if (theirs) {
                if (o->owner != 2 || o->gen != ro.gen) {
                    LOG("coop 对象：%s hash=%u 跟随对端（gen %u，pid %u）", o->name, o->hash, ro.gen, ro.pid);
                    o->owner = 2;
                    o->gen = ro.gen;
                    o->following = 0;
                }
                memcpy(o->put, ro.pos, 12);
                o->have_put = 1;
                o->following = 1;
                if (ro.flags & S2A_COOP_OBJ_CARRIED) {
                    if (!o->parked) {
                        o->parked = 1;
                        float park[3] = {ro.pos[0], ro.pos[1] - 40.0f, ro.pos[2]};
                        float zerov[3] = {0, 0, 0};
                        obj_set_transform(main, o->rb, park, ro.rot);
                        obj_rb_set_vel(main, o->rb, zerov);
                        LOG("coop 对象：%s hash=%u 对端举着，隐藏本地副本（停放）", o->name, o->hash);
                    }
                } else {
                    if (o->parked) {
                        o->parked = 0;
                        LOG("coop 对象：%s hash=%u 对端放下，恢复跟随", o->name, o->hash);
                    }
                    obj_set_transform(main, o->rb, ro.pos, ro.rot);
                    obj_rb_set_vel(main, o->rb, ro.vel);
                }
            } else if (o->owner == 2) {
                // 对端位置过期：停止拖动，重新允许本机移动时取得所有权
                o->owner = 0;
                o->following = 0;
                o->parked = 0;
                memcpy(o->rest, o->pos, 12);
            }
        }
        // 本机玩家移动了无人拥有的对象（或从对端跟随位置明显移开）：本机取得所有权
        if (o->owner == 0 || (o->owner == 2 && o->have_put)) {
            float ref[3];
            memcpy(ref, o->owner == 2 ? o->put : o->rest, 12);
            float dx = p[0] - ref[0], dy = p[1] - ref[1], dz = p[2] - ref[2];
            float d = sqrtf(dx * dx + dy * dy + dz * dz);
            float lim = o->owner == 2 ? OBJ_CLAIM_M : OBJ_MOVE_M;
            if (d > lim && now - o->found_ns > 500000000ull) {
                o->owner = 1;
                o->gen++;
                o->following = 0;
                memcpy(o->rest, p, 12);
                LOG("coop 对象：%s hash=%u 本机取得所有权（偏离 %.2f m，gen %u）", o->name, o->hash, d, o->gen);
            }
        }
        if (o->owner == 1) {
            if (on < S2A_COOP_OBJ_MAX) {
                s2a_coop_obj *e = &out[on++];
                e->hash = o->hash;
                e->gen = o->gen;
                e->flags = S2A_COOP_OBJ_OWNED;
                if (o->carried) e->flags |= S2A_COOP_OBJ_CARRIED;
                e->pid = (uint8_t)(s2a_coop_net_my_id() > 0 ? s2a_coop_net_my_id() : 0);
                memcpy(e->pos, o->pos, 12);
                memcpy(e->rot, o->rot, 16);
                memcpy(e->vel, o->vel, 12);
            }
        }
    }
    s2a_coop_net_set_objects(out, on);
}

// W7/协议 114 PARTYHUD 发送端：读本机生命（actor+0x848，四分之一心）与 PlayerInfo +0xa0/+0xa4/+0xa8
// 最大生命/体力/最大体力（float），变化或每秒发一次 COOP_EV_VITALS（type 45，12 字节）。
static void vitals_tick(uint64_t pa, uint64_t pi) {
    if (!pa || !in_window(pa + 0x848, 4) || !in_window(pi + 0xa0, 12)) return;
    int32_t life = (int32_t)ld32(pa + 0x848);
    float fmax = 0, fst = 0, fsmax = 0;
    memcpy(&fmax, (const void *)(uintptr_t)(pi + 0xa0), 4);
    memcpy(&fst, (const void *)(uintptr_t)(pi + 0xa4), 4);
    memcpy(&fsmax, (const void *)(uintptr_t)(pi + 0xa8), 4);
    if (!isfinite(fmax) || !isfinite(fst) || !isfinite(fsmax)) return;
    s2a_coop_vitals v;
    memset(&v, 0, sizeof v);
    v.life = (int16_t)(life < 0 ? 0 : life > 200 ? 200 : life);
    v.life_max = (int16_t)(fmax < 1 ? 1 : fmax > 200 ? 200 : (int)(fmax + 0.5f));
    v.stamina = (uint16_t)(fst < 0 ? 0 : fst > 6000 ? 6000 : (int)(fst + 0.5f));
    v.stamina_max = (uint16_t)(fsmax < 1 ? 1 : fsmax > 6000 ? 6000 : (int)(fsmax + 0.5f));
    static s2a_coop_vitals last;
    static int have, sent_log;
    static uint64_t last_ns, last_change_ns;
    static uint8_t seq;
    uint64_t now = coop_mono_ns();
    int changed = !have || v.life != last.life || v.life_max != last.life_max || v.stamina_max != last.stamina_max ||
                  abs((int)v.stamina - (int)last.stamina) >= 20 ||
                  (v.stamina == v.stamina_max) != (last.stamina == last.stamina_max);
    if (!changed && now - last_ns < 1000000000ull) return;
    if (changed && have && now - last_change_ns < 200000000ull && now - last_ns < 1000000000ull) return;
    if (changed) last_change_ns = now;
    last_ns = now;
    v.seq = ++seq;
    uint8_t buf[S2A_COOP_VITALS_SIZE];
    s2a_coop_vitals_encode(&v, buf);
    int ok = s2a_coop_net_send_event(S2A_COOP_EV_VITALS, buf, (int)sizeof buf);
    if (!sent_log) { sent_log = 1; LOG("coop 生命：发送本机 %d/%d 四分之一心，体力 %u/%u → %s", v.life, v.life_max,
                                       v.stamina, v.stamina_max, ok ? "已入队" : "入队失败"); }
    last = v;
    have = 1;
}

// 落位：连写若干帧（游戏每帧回写自己的位置，写一次会被覆盖）。
static void warp_step(uint64_t pi) {
    if (!g_warp_left) return;
    uint64_t a[6];
    int na = player_pos_addrs(pi, a, 6);
    if (!na) {
        g_warp_left = 0;
        LOG("coop 出口跟随：位置链没找到，放弃落位");
        return;
    }
    for (int i = 0; i < na; i++) memcpy((void *)(uintptr_t)a[i], g_warp_to, sizeof g_warp_to);
    if (!--g_warp_left)
        LOG("coop 出口跟随：落位完成 (%.1f, %.1f, %.1f)", g_warp_to[0], g_warp_to[1], g_warp_to[2]);
}

// 跟随对端离开：过场中等待，区域不符/超时就放弃；找不到电梯或出口台时只记日志、不动人。
static void leave_follow_tick(uint64_t main, uint64_t pi, uint64_t pa) {
    if (!g_leave.on || g_warp_left) return;
    if (coop_mono_ns() > g_leave.until_ns) {
        g_leave.on = 0;
        LOG("coop 出口跟随：30 秒内没走成（本机仍在过场或场景未就绪），放弃 %s", g_leave.name);
        return;
    }
    if (in_cutscene(main)) return;
    if (g_leave.area && g_area_hash && g_leave.area != g_area_hash) {
        g_leave.on = 0;
        LOG("coop 出口跟随：对端离开 %s，本机已不在该区域", g_leave.name);
        return;
    }
    g_leave.on = 0;
    // 目标点选择在 s2a_coop_leave（单测覆盖）；这里只负责找 actor、读矩阵、连写落位。
    const char *slash = strrchr(g_leave.name, '/');
    const char *dungeon = (slash && !strncmp(slash + 1, "Dungeon", 7)) ? slash + 1 : NULL;
    int cleared = 0;
    if (dungeon) {
        char clear[40];
        snprintf(clear, sizeof clear, "Clear_%s", dungeon);
        cleared = gdt_get_bool_flag(main, clear) == 1;
    }
    float epos[3] = {0, 0, 0}, lpos[3] = {0, 0, 0};
    uint64_t ex = find_actor_name(pa, "DgnObj_GoalExit");
    uint64_t lift = find_actor_name(pa, "DgnObj_EntranceElevator");
    float m[12];
    if (ex && in_window(ex + ACTOR_MTX, sizeof m)) {
        memcpy(m, (const void *)(uintptr_t)(ex + ACTOR_MTX), sizeof m);
        epos[0] = m[3], epos[1] = m[7], epos[2] = m[11];
    } else {
        ex = 0;
    }
    if (lift && in_window(lift + ACTOR_MTX, sizeof m)) {
        memcpy(m, (const void *)(uintptr_t)(lift + ACTOR_MTX), sizeof m);
        lpos[0] = m[3], lpos[1] = m[7], lpos[2] = m[11];
    } else {
        lift = 0;
    }
    float to[3];
    int kind = s2a_coop_leave_target(g_leave.name, cleared, ex != 0, epos, lift != 0, lpos, to);
    if (!kind) {
        LOG("coop 出口跟随：对端离开 %s，本机没有可用落点（%s），不动", g_leave.name,
            dungeon && cleared ? "已通过但出口台未加载" : "出口电梯未加载");
        return;
    }
    memcpy(g_warp_to, to, sizeof g_warp_to);
    g_warp_left = 45;
    if (kind == S2A_COOP_LEAVE_BEAST)
        LOG("coop 出口跟随：对端离开 %s，本机移到该神兽入口 (%.1f, %.1f, %.1f)（终端按 A 自己走离开）", g_leave.name,
            to[0], to[1], to[2]);
    else if (kind == S2A_COOP_LEAVE_EXIT)
        LOG("coop 出口跟随：对端离开 %s（本机已通过），站到出口台 (%.1f, %.1f, %.1f)", g_leave.name, to[0], to[1],
            to[2]);
    else
        LOG("coop 出口跟随：对端离开 %s，本机站到出口电梯 (%.1f, %.1f, %.1f)（按 A 升上去）", g_leave.name, to[0],
            to[1], to[2]);
    (void)pi;
}

// B3：按 HashId 在本机 actor 环里找箱子（与 enemies 的 hash 读取同一条 BYML 路径）。
static uint64_t find_actor_hash(uint64_t main, uint64_t pa, uint32_t hash) {
    uint64_t start = in_window(pa + PROC_UNIT, 8) ? ld64(pa + PROC_UNIT) : 0;
    if (!in_window(start, 0x60)) return 0;
    uint64_t unit_vt = ld64(start), u = start;
    for (unsigned step = 0; step < 8192 && in_window(u, 0x60); step++) {
        uint64_t next = ld64(u + UNIT_NODE + 8);
        uint64_t a = ld64(u) == unit_vt ? ld64(u + UNIT_ACTOR) : 0;
        if (proc_alive(a) && in_window(a + 0x1c, 64) && enemy_actor_hash(main, a) == hash) return a;
        if (!in_window(next, 8)) break;
        u = next - UNIT_NODE;
        if (u == start) break;
    }
    return 0;
}

// B3 CHEST_SHUT 落地：判定在 s2a_coop_chest（单测覆盖）；这里找 actor、读旗标、清跳 AI 位、播 Close。
// 定义放在 g_chest 之后（要用它判断「本机正在开这个箱子」）。
static void chest_shut_apply(uint64_t main, uint64_t pa, const float me[3]);

// E2 染色探针（S2A_COOP_ARMOR_DYE_PROBE=1）：把本机三件护甲的名字与第 30 字节（染色 + 1）落日志，
// 这里只读上报的原色。联机临时色单独写入模型，不改变染色字段。
static void dye_probe_tick(void) {
    static int on = -1;
    if (on < 0) on = getenv("S2A_COOP_ARMOR_DYE_PROBE") != NULL;
    if (!on) return;
    static char last[3][32];
    static int said;
    for (unsigned i = 0; i < S2A_COOP_ARMOR_SLOTS; i++) {
        const char *name = g_equip.armor[i];
        if (!strcmp(name, last[i])) continue;
        snprintf(last[i], sizeof last[i], "%s", name);
        LOG("coop 染色探针：槽 %u 护甲=%s 第 30 字节=%u 染色=%d%s", i, name[0] ? name : "-",
            (unsigned)(uint8_t)name[S2A_COOP_ARMOR_STAIN], s2a_coop_armor_dye(name),
            s2a_coop_armor_dye(name) < 0 ? "（未知，发送时按 0）" : "");
        said++;
    }
    (void)said;
}

#include "minimap.inc"

// 1.9.0 同区读档时 PlayerInfo 的位置、生命和区域仍然有效。黑屏期间旧替身已被回收，
// 加载页稍后才创建。普通淡出只暂停创建，不能让持续失败的场景重新获得重试次数。
static int avatar_wait_for_scene(uint64_t main) {
    enum { GAME_OVER = 0x30, BLACK = 0x4e, LOADING = 0x55 };
    uint64_t mgr = map_ptr(main + A_SCREEN_MGR);
    uint32_t count;
    if (mgr && map_read(mgr + 0x28, &count, sizeof count)) {
        uint64_t list = map_ptr(mgr + 0x30);
        if (list && count > LOADING && map_ptr(list + 8 * LOADING)) {
            // 与 SavageWind framepace_loading_ui 一致，连同开关动画按页面存在判定。
            avatar_reset_retries();
            g_p2_state = 0;
            return 1;
        }
        if (list && count > BLACK) {
            uint64_t black = map_ptr(list + 8 * BLACK);
            uint8_t state;
            if (black && map_read(black + 0xfe, &state, 1) && state) return 1;
        }
        if (list && count > GAME_OVER && map_screen_active(map_ptr(list + 8 * GAME_OVER))) return 1;
    }
    // 选重试前已在死亡画面回收替身。保留房规中的倒地救援。
    return g_ctx.prev_life <= 0 && !g_ctx.sent_downed;
}

#include "buddy.inc"

// E1 地图探针（S2A_COOP_MAP_PROBE=1）：地图类型/名字每次变化记一行，供人工把「开图 / 关图」与读数对上。
// 同时给了 S2A_COOP_MAP_MTX（12 个浮点、真机量出的世界→地图面板变换）时，把每个远端位置投影到面板坐标，
// 并按半宽/半高判区内区外。手动矩阵仅用于诊断，大地图绘制每帧读取 AppMap 当前视图。
static void map_probe_tick(uint64_t main, const float me[3]) {
    static int on = -1;
    if (on < 0) on = getenv("S2A_COOP_MAP_PROBE") != NULL;
    if (!on || !main || !in_window(main + A_MAP_TYPE + 16, 8)) return;
    static char last_txt[96];
    char ty[48], nm[48], txt[96];
    uint64_t tp = in_window(main + A_MAP_TYPE + 8, 8) ? ld64(main + A_MAP_TYPE + 8) : 0;
    uint64_t np = in_window(main + A_MAP_NAME + 8, 8) ? ld64(main + A_MAP_NAME + 8) : 0;
    ty[0] = nm[0] = 0;
    read_guest_cstr(tp, ty, sizeof ty);
    read_guest_cstr(np, nm, sizeof nm);
    snprintf(txt, sizeof txt, "%s|%s", ty, nm);
    if (strcmp(txt, last_txt)) {
        snprintf(last_txt, sizeof last_txt, "%s", txt);
        LOG("coop 地图探针：地图类型=%s 名字=%s（本机 (%.1f, %.1f, %.1f)）", ty[0] ? ty : "-", nm[0] ? nm : "-", me[0],
            me[1], me[2]);
    }
    static int have_mtx = -1;
    static float mtx[12];
    if (have_mtx < 0) {
        const char *m = getenv("S2A_COOP_MAP_MTX");
        have_mtx = m && *m ? 0 : 0;
        if (m && *m) {
            float v[12];
            if (sscanf(m, "%f,%f,%f,%f,%f,%f,%f,%f,%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6],
                       &v[7], &v[8], &v[9], &v[10], &v[11]) == 12) {
                memcpy(mtx, v, sizeof mtx);
                have_mtx = 1;
                LOG("coop 地图探针：面板变换已载入（12 个浮点）");
            } else {
                LOG("coop 地图探针：S2A_COOP_MAP_MTX 需要 12 个浮点，已忽略");
            }
        }
    }
    if (!have_mtx) return;
    uint8_t ids[S2A_COOP_ROSTER_MAX];
    int n = s2a_coop_net_remote_ids(ids, (int)sizeof ids);
    float me_map[2];
    if (!s2a_coop_map_project(mtx, me, me_map)) return;
    for (int i = 0; i < n; i++) {
        float pos[3];
        if (!s2a_coop_net_remote_of(ids[i], pos, NULL, NULL)) continue;
        float tgt[2];
        if (!s2a_coop_map_project(mtx, pos, tgt)) continue;
        float x = 0, y = 0, ang = 0, dist = 0;
        int inside = s2a_coop_map_arrow(me_map[0], me_map[1], tgt[0], tgt[1], 8.0f, 8.0f, &x, &y, &ang, &dist);
        LOG("coop 地图探针：玩家 %u 面板坐标=(%.2f, %.2f)%s 箭头=(%.2f, %.2f) 朝向=%.0f° 距离=%.1f", ids[i], tgt[0],
            tgt[1], inside == 1 ? "（区内）" : inside == 0 ? "（区外贴边）" : "（无效）", x, y, ang * 57.2957795f, dist);
    }
}

// B8 指点标记每秒过期一次；数量变化时把每个标记的距离打出来（世界/地图上的图标由宿主渲染层画，未接）。
static void ping_tick(const float me[3]) {
    if (!g_pings_ready) return;
    s2a_coop_pings_expire(&g_pings, coop_mono_ns());
    int n = s2a_coop_pings_count(&g_pings);
    if (n == g_pings_last_n) return;
    g_pings_last_n = n;
    for (int i = 0; i < n; i++) {
        const s2a_coop_ping_mark *m = s2a_coop_pings_at(&g_pings, i);
        if (!m) continue;
        float dx = m->pos[0] - me[0], dy = m->pos[1] - me[1], dz = m->pos[2] - me[2];
        LOG("coop 指点：玩家 %u 的标记 id=%u 距本机 %.0f m（剩余 %.0f 秒）", m->owner, m->id,
            sqrtf(dx * dx + dy * dy + dz * dz), (double)(m->until_ns > coop_mono_ns() ? (m->until_ns - coop_mono_ns()) / 1000000000ull : 0));
    }
}

// B5 赠送料理：收方按会话/编号/距离/背包判断接不接。料理真正转移（背包扣一份、对方加一份）还没接，
// 所以这里一律回「不收」，让赠送方拿到明确结果而不是无限重试；接了却不给物品会变成凭空复制。
static void dish_tick(uint64_t main, const float me[3]) {
    static uint64_t last_id[8];
    s2a_coop_dish_result r;
    while (s2a_coop_net_take_dish_result(&r)) {
        LOG("coop 赠送料理结果：id=%llu 对方%s", (unsigned long long)r.id, r.accepted ? "收下了" : "没收");
    }
    s2a_coop_dish_offer o;
    while (s2a_coop_net_take_dish_offer(&o)) {
        int origin = o.from_pid;
        float pos[3];
        int near = s2a_coop_net_remote_of((uint8_t)origin, pos, NULL, NULL) != 0;
        if (near) {
            float dx = pos[0] - me[0], dz = pos[2] - me[2];
            near = dx * dx + dz * dz <= 100.0f;   // 10 m 内
        }
        int room = 1;   // 背包是否还有空位要读游戏（未接），按「有」传，真正转移时再判
        int wants = s2a_coop_dish_wants(&o, (uint8_t)s2a_coop_net_my_id(), s2a_coop_net_session(), o.from, (uint8_t)origin,
                                        last_id[origin & 7], near, room);
        s2a_coop_dish_result a;
        memset(&a, 0, sizeof a);
        a.from = s2a_coop_net_session();
        a.to = o.from;
        a.id = o.id;
        a.accepted = 0;   // 转移未接：明确回「不收」
        a.from_pid = (uint8_t)s2a_coop_net_my_id();
        a.to_pid = o.from_pid;
        int sent = s2a_coop_net_send_event(S2A_COOP_EV_DISH_RESULT, &a, (int)sizeof a);
        if (wants) last_id[origin & 7] = o.id;
        LOG("coop 赠送料理：收到 %s（来源 %d，id=%llu，距离%s，接受=%d），已回%s%s", o.dish.name, origin,
            (unsigned long long)o.id, near ? "够" : "远", wants, sent ? "结果" : "（未发出）",
            wants ? "：料理转移未接，按不收处理" : "：不收");
    }
    (void)main;
}

static void guest_frame_tick(coop_ctx *c) {
    g_grip = (grip_input){0};   // 玩家数据尚不可用时也要撤销上帧的回写
    if (!g_tramp_live) {
        g_tramp_live = 1;
        LOG("coop：首次进入游戏帧回调，等待玩家数据");
    }
    g_main_cache = c->main;
    uint64_t pi = *(volatile uint64_t *)(uintptr_t)(c->main + BOTW_PINFO_OFF);
    if (!in_window(pi, BOTW_POS_OFF + 12)) {
        buddy_tick(c->main, 0, 0, NULL, COOP_ANIM_WAIT, coop_mono_ns());
        for (int i = 0; i < 4; i++) bow_abandon(&g_bow[i]);
        minimap_tick(c->main, NULL, 0, 0);
        return;
    }
    float pos[3];
    memcpy(pos, (const void *)(uintptr_t)(pi + BOTW_POS_OFF), sizeof pos);
    if (++g_frames == 1 || g_frames % 60 == 0)
        LOG("coop P0′：main=%#llx pinfo=%#llx pos=(%.2f, %.2f, %.2f)（第 %d 帧）",
            (unsigned long long)c->main, (unsigned long long)pi, pos[0], pos[1], pos[2], g_frames);
    pvp_hit_restore_tick();
    float yaw = 0;
    uint64_t pa = ld64(pi + 0x60);
    if (pa && in_window(pa + ACTOR_MTX, 12 * sizeof(float))) {
        float m[12];
        memcpy(m, (const void *)(uintptr_t)(pa + ACTOR_MTX), sizeof m);
        yaw = s2a_coop_yaw_from_matrix(m);
    }
    float speed = s2a_coop_track_update(&g_local_track, pos, coop_mono_ns());
    // B7 倒地 / 复活：按房主的复活模式发事件（0 关 = 正常 Game Over，不发；2 共享 = DIE；1/3 限时 = DOWNED 30 秒）。
    // 判定在 s2a_coop_death（单测覆盖）；房主用自己的配置，访客用房主在 name 包里声明的模式。
    {
        int life_now = (pa && in_window(pa + 0x848, 4)) ? (int)ld32(pa + 0x848) : c->prev_life;
        int step = s2a_coop_death_step(&c->sent_downed, life_now, c->prev_life);
        if (step != S2A_COOP_DEATH_NONE) {
            int mode = s2a_coop_net_revive_mode();
            if (mode < 0) mode = 0;
            if (step == S2A_COOP_DEATH_DOWNED) {
                int ev = s2a_coop_death_event(mode);
                if (ev == S2A_COOP_DEATH_EV_NONE) {
                    c->sent_downed = 0;   // 不发倒地也不会有后面的 UP
                    LOG("coop 倒地：房规 %d（关闭/未声明），正常 Game Over，不通告（生命 %d → %d）", mode, c->prev_life,
                        life_now);
                } else {
                    s2a_coop_revive rev;
                    memset(&rev, 0, sizeof rev);
                    rev.what = (uint8_t)(ev == S2A_COOP_DEATH_EV_DIE ? S2A_COOP_REVIVE_EV_DIE
                                                                     : S2A_COOP_REVIVE_EV_DOWNED);
                    rev.seconds = (uint8_t)(ev == S2A_COOP_DEATH_EV_DOWNED ? S2A_COOP_DEATH_WINDOW_SECONDS : 0);
                    memcpy(rev.pos, pos, sizeof rev.pos);
                    uint8_t rb[16];
                    int sent = s2a_coop_revive_ok(&rev) && s2a_coop_revive_encode(&rev, rb) &&
                               s2a_coop_net_send_event(S2A_COOP_EV_REVIVE, rb, 16);
                    LOG("coop 倒地：房规 %d，%s（生命 %d → %d）%s", mode,
                        ev == S2A_COOP_DEATH_EV_DIE ? "通告共享死亡" : "通告倒地等救援", c->prev_life, life_now,
                        sent ? "" : "（未发出）");
                }
            } else {
                s2a_coop_revive rev;
                memset(&rev, 0, sizeof rev);
                rev.what = S2A_COOP_REVIVE_EV_UP;
                memcpy(rev.pos, pos, sizeof rev.pos);
                uint8_t rb[16];
                int sent = s2a_coop_revive_ok(&rev) && s2a_coop_revive_encode(&rev, rb) &&
                           s2a_coop_net_send_event(S2A_COOP_EV_REVIVE, rb, 16);
                LOG("coop 倒地：站起（生命 %d → %d）%s", c->prev_life, life_now, sent ? "" : "（未发出）");
            }
        }
        c->prev_life = life_now;
    }
    if (getenv("S2A_COOP_EQUIP_LOG") && g_frames % 300 == 1)
        LOG("coop equip probe: pa=%#llx win=%d wb=%#llx ws=%#llx", (unsigned long long)pa,
            pa ? in_window(pa + 0x2500, 8) : 0, (unsigned long long)g_wb, (unsigned long long)g_ws);
    if (pa && in_window(pa + 0x2500, 8) && (g_frames <= 5 || g_frames % 15 == 1)) read_equipment(c->main, pa, &g_equip);
    int anim = COOP_ANIM_WAIT, anim_upper = COOP_ANIM_UPPER_NONE;
    if (pa && in_window(pa + ACTOR_AS, 8)) {
        char as[64], all[256];
        read_as_list(c->main, pa, all, sizeof all, as, sizeof as);
        if (getenv("S2A_COOP_AS_LOG")) {
            static char last_all[256];
            if (strcmp(all, last_all)) {
                snprintf(last_all, sizeof last_all, "%s", all);
                LOG("coop AS: %s", all);
            }
        }
        anim = s2a_coop_classify(as, all, speed, g_local_track.vertical, 0.0f);
        anim_upper = s2a_coop_classify_upper(as, all, 0);
        s2a_coop_anim_seq_update(&g_anim_seq, anim, anim_upper, as);
    }
    if (pa && in_window(pa + ACTOR_AS, 8)) {
        char fa[40];
        read_as_name(c->main, pa, 3, fa, sizeof fa);
        uint8_t face = (uint8_t)s2a_coop_face_index(fa);
        s2a_coop_net_set_face(face);
        if (getenv("S2A_COOP_EQUIP_LOG")) {
            static char last_face[40];
            if (strcmp(fa, last_face)) {
                snprintf(last_face, sizeof last_face, "%s", fa);
                LOG("coop face: %s -> %u", fa[0] ? fa : "-", face);
            }
        }
    }
    {
        static int ast_tried;
        if (!ast_tried) {
            ast_tried = 1;
            int ok = s2a_coop_astree_load_default();
            LOG("coop astree: 索引表 %s", ok ? "已加载（tree 模式可发送）" : "缺失（只走分类路径）");
            char ppath[1200];
            const char *pp = getenv("S2A_COOP_POWER");
            if (!pp || !*pp) {
                const char *gd = getenv("S2A_GAME_DATA");
                if (gd && *gd) snprintf(ppath, sizeof ppath, "%s/ui_overlay/romfs/coop_weapon_power.txt", gd), pp = ppath;
            }
            int pw = pp ? s2a_coop_pvp_load_power_table(pp) : 0;
            LOG("coop pvp: 武器威力表 %d 条%s", pw, pw ? "" : "（用职业缺省 5/7/10）");
        }
        if (pa && coop_feature_on(COOP_F_ACTIONS) && s2a_coop_astree_ready()) {
            s2a_coop_as_tree t;
            if (local_astree_build(c->main, pa, &t)) {
                fx_fill(pa, &t);
                s2a_coop_net_set_astree(&t);
            }
        }
    }
    area_tick(c->main);
    coop_events_apply_tick();
    botw_duel_tick();
    vitals_tick(pa, pi);
    s2a_coop_net_frame(pos, yaw, speed, anim, g_anim_seq.anim_seq, anim_upper, g_anim_seq.upper_seq);
    avatar_lifecycle_tick(c->main, pos);
    local_aim(pi);
    teleport_tick(pi);
    warp_step(pi);
    leave_follow_tick(c->main, pi, pa);
    buddy_tick(c->main, pi, pa, pos, anim, coop_mono_ns());
    dish_tick(c->main, pos);
    ping_tick(pos);
    map_probe_tick(c->main, pos);
    dye_probe_tick();
    {
        static int cam_log;
        float eye[3], target[3];
        int have = cam_read(pi, eye, target, NULL);
        float rotation = have ? 180 - atan2f(target[0]-eye[0], target[2]-eye[2])*57.2957795f : 0;
        minimap_tick(c->main, pos, yaw, rotation);
        if (have && getenv("S2A_COOP_AIM")) {
            float rem[3], ryaw = 0;
            if (s2a_coop_net_remote(rem, &ryaw)) cam_aim(pi, rem[0], rem[2]);
        }
        if (!have && getenv("S2A_COOP_CAM") && (++cam_log % 60 == 1)) {
            uint64_t pa = ld64(pi + 0x60);
            LOG("coop 相机：读不到（pa=%#llx o2b8=%#llx o328=%#llx）", (unsigned long long)pa,
                (unsigned long long)(in_window(pa + 0x2b8, 8) ? ld64(pa + 0x2b8) : 0),
                (unsigned long long)(in_window(pa + 0x328, 8) ? ld64(pa + 0x328) : 0));
        }
        if (have && getenv("S2A_COOP_CAM") && (++cam_log % 60 == 0))
            LOG("coop 相机：eye=(%.1f, %.1f, %.1f) target=(%.1f, %.1f, %.1f) yaw=%.1f",
                eye[0], eye[1], eye[2], target[0], target[1], target[2],
                atan2f(target[0] - eye[0], target[2] - eye[2]) * 57.2957795f);
    }
    s2a_coop_as_tree tree;
    bool use_tree = false;
    const char *upper_as = NULL;
    if (g_p2_actor) {
        float rem[3], yaw = 0;
        if (s2a_coop_net_remote(rem, &yaw) && in_window(g_p2_actor + ACTOR_MTX2, 0x30)) {
            if (c->av_track_actor != g_p2_actor) {
                s2a_coop_avatar_reset(&c->av_track);
                c->av_track_actor = g_p2_actor;
            }
            float out[3], oy = yaw;
            s2a_coop_avatar_step(&c->av_track, rem, yaw, coop_mono_ns(), out, &oy);
            write_mtx(g_p2_actor + ACTOR_MTX, out, oy);
            write_mtx(g_p2_actor + ACTOR_MTX2, out, oy);
        }
        use_tree = avatar_anim_tick(c->main, &tree, &upper_as);
        if (g_duel_on || coop_feature_on(COOP_F_PVP)) pvp_record_tick(c->main, pa, pos);
        if (!g_duel_on && coop_feature_on(COOP_F_PVP)) pvp_wind_tick(c->main, pa, pos);
    }
    if (coop_feature_on(COOP_F_PVP)) {
        pvp_areafx_tick(c->main, pa, pos);
        pvp_arrows_tick(c->main, pa, pos);
        pvp_throw_tick(pa, pos);
        pvp_bombs_tick(c->main, pa, pos);
        pvp_shots_tick(pa, pos);
    }
    if (coop_feature_on(COOP_F_ACTIONS)) {
        arrow_fly_rx_tick(pos);
        arrow_fly_frame(c->main, pos);
    }
    if (coop_feature_on(COOP_F_WORLD)) {
        enemy_scan_tick(c->main, pa, pos);
        fire_tick(c->main, pa, pos);
        swh_tick(c->main, pa);
        elem_poll_tick(c->main, pa);
        swp_tick(c->main, pa);
        gate_tick(c->main, pa);
        tree_tick(c->main, pa);
        story_tick(c->main, pa, pos);
        sharedinv_tick(c->main);
        drop_pouch_tick();   // 掉落同步属于世界同步：不受「背包共享」开关影响（复测 8.3 A3 回归）
        chest_shut_tick(c->main, pa, pos);
        chest_shut_apply(c->main, pa, pos);
        enemy_life_tick(c->main, pa, pos);
        enemy_spawn_copy_tick(c->main, pa);
        objects_tick(c->main, pa);
        foe_melee_tick(c->main, pa, pos);
    }
    avatar_puppets_tick(c->main, use_tree ? &tree : NULL, upper_as);
    if (g_p2_actor && !g_p2_anim_done && g_frames >= g_p2_frame + 10) {
        const char *anim = getenv("S2A_COOP_ANIM");
        if (anim && *anim) {
            const char *p = anim;
            while (*p && g_anim_n < 4) {
                const char *comma = strchr(p, ',');
                size_t n = comma ? (size_t)(comma - p) : strlen(p);
                if (n >= sizeof g_anim_names[0]) n = sizeof g_anim_names[0] - 1;
                memcpy(g_anim_names[g_anim_n], p, n);
                g_anim_names[g_anim_n][n] = 0;
                g_anim_n++;
                if (!comma) break;
                p = comma + 1;
            }
            g_anim_next = g_frames;
        }
        g_p2_anim_done = 1;
    }
    if (g_p2_actor && g_anim_idx < g_anim_n && g_frames >= g_anim_next) {
        play_anim(c->main, g_p2_actor, g_anim_names[g_anim_idx]);
        g_anim_idx++;
        g_anim_next = g_frames + 60;
    }
    if (g_p2_actor && g_p2_as_check && g_frames >= g_p2_as_check) {
        char now[64];
        read_as_name(c->main, g_p2_actor, 0, now, sizeof now);
        LOG("coop P3：播放后 slot0=「%s」", now);
        g_p2_as_check = 0;
    }
    if (g_p2_actor && g_frames % 60 == 0 && in_window(g_p2_actor + 0x398, 0x30))
        LOG("coop P2′：替身矩阵 translation=(%.2f, %.2f, %.2f)（第 %d 帧）",
            *(volatile float *)(uintptr_t)(g_p2_actor + 0x398 + 0x0c),
            *(volatile float *)(uintptr_t)(g_p2_actor + 0x398 + 0x1c),
            *(volatile float *)(uintptr_t)(g_p2_actor + 0x398 + 0x2c), g_frames);
    int age = s2a_coop_net_remote_age_ms();
    const char *p2env = getenv("S2A_COOP_P2");
    if (!g_p2_state && g_avatar_show && g_frames > 60 && age >= 0 && age < 1000 && (!p2env || strcmp(p2env, "0") != 0) &&
        avatar_recreate_allowed(coop_mono_ns())) {
        float remote[3], yaw = 0;
        if (s2a_coop_net_remote(remote, &yaw) && (remote[0] * remote[0] + remote[1] * remote[1] + remote[2] * remote[2]) > 1.0f) {
            spawn_remote(c->main, remote);
            if (g_p2_actor) g_p2_area = g_area_hash, g_p2_spawn_ns = coop_mono_ns();
        }
    }
}

static void guest_frame(uint64_t generation) {
    pthread_mutex_lock(&g_frame_lock);
    // Mac 的 VFR 会在宿主线程间轮换。g_in_frame 期间 NPC 回调不读正在变更的目标。
    if (!g_active || generation != g_active || g_in_frame) {
        pthread_mutex_unlock(&g_frame_lock);
        return;
    }
    g_in_frame = 1;
    pthread_mutex_unlock(&g_frame_lock);

    guest_frame_tick(&g_ctx);

    pthread_mutex_lock(&g_frame_lock);
    g_in_frame = 0;
    if (!g_active) pthread_cond_signal(&g_frame_idle);
    pthread_mutex_unlock(&g_frame_lock);
}

// W3 火：篝火 / 锅 / 火把 / 火堆的点燃与熄灭同步（参考 fire.inc）。
// 发送：本地化学状态变化（首次见到/加载后 1.5 s 内不发送）；落地：收到 FIRE 事件后用游戏原生 Ignite/Extinguish
// 改本机同一对象，未加载的先挂起 60 s。真机核验未做（偏移来自参考 1.9.0）。
typedef uint64_t (*fn1_t)(uint64_t);
#define FIRE_MAX 32
#define FIRE_SETTLE_NS 1500000000ull
#define FIRE_ECHO_NS 2500000000ull
#define FIRE_PEND_MAX 16
#define FIRE_PEND_NS 60000000000ull
typedef struct {
    uint64_t actor, unit;
    uint32_t unit_id, hash;
    float pos[3];
    int on, blue, known;
    uint64_t found_ns, echo_until_ns;
} fire_slot;
static fire_slot g_fires[FIRE_MAX];
static int g_fire_n;
static uint32_t g_fire_area;
typedef struct {
    uint32_t hash, area;
    float pos[3];
    uint8_t on, flags;
    uint64_t until_ns;
} fire_pending;
static fire_pending g_fire_pend[FIRE_PEND_MAX];
static int g_fire_pend_n;

static int fire_name_ok(const char *n) {
    if (!n || !*n) return 0;
    if (!strncmp(n, "Dm_", 3) || !strncmp(n, "Weapon_", 7) || strstr(n, "Die") || strstr(n, "AreaTag") || strstr(n, "_Far"))
        return 0;
    if (strstr(n, "FireWood") || !strncmp(n, "Item_CookSet", 12) || strstr(n, "AncientCandlePole")) return 1;
    return (!strncmp(n, "FidObj_", 7) || !strncmp(n, "FldObj_", 7) || !strncmp(n, "TwnObj_", 7)) && strstr(n, "Torch");
}
static uint64_t fire_chem(uint64_t main, uint64_t a) {
    if (!in_window(a, 8)) return 0;
    uint64_t vt = ld64(a);
    if (!in_window(vt, ACTOR_CHEM_VFUNC + 8)) return 0;
    uint64_t fn = ld64(vt + ACTOR_CHEM_VFUNC);
    if (fn < main || fn >= main + 0x3000000ull) return 0;
    uint64_t chm = ((fn1_t)(uintptr_t)fn)(a);
    return in_window(chm, 0x190) ? chm : 0;
}
static int fire_burning(uint64_t chm) { return chm && (*(volatile uint8_t *)(uintptr_t)(chm + 0xc0) == 2 || *(volatile uint8_t *)(uintptr_t)(chm + 0xc1) == 2); }
static int fire_chem_blue(uint64_t chm) { return chm && (ld32(chm + 0xc) & (1u << 20)); }
static int fire_apply_native(uint64_t main, uint64_t chm, int on, int blue) {
    (void)main;
    if (!chm || !in_window(chm + 0x20, 8)) return 0;
    if (on) {
        uint64_t p = ld64(chm + 0x20);
        if (!in_window(p + 0x1f0, 4) || !(ld32(p + 0x1f0) & 1u) || (*(volatile uint8_t *)(uintptr_t)(chm + 0xbe) & 1)) return 0;
        fn6_t f = (fn6_t)(uintptr_t)(main + A_FIRE_IGNITE);
        f(chm, blue || (ld32(p + 0x1f0) & (1u << 21)), 2, 0, 1, 0);
        return 1;
    }
    fn1_t ext = (fn1_t)(uintptr_t)(main + A_FIRE_EXTINGUISH);
    ext(chm);
    return 1;
}
static fire_slot *fire_find(uint32_t hash, const float pos[3], float near_m) {
    for (int i = 0; i < g_fire_n; i++) {
        if (hash && g_fires[i].hash == hash) return &g_fires[i];
        if (!hash && near_m > 0) {
            float dx = g_fires[i].pos[0] - pos[0], dy = g_fires[i].pos[1] - pos[1], dz = g_fires[i].pos[2] - pos[2];
            if (dx * dx + dy * dy + dz * dz <= near_m * near_m) return &g_fires[i];
        }
    }
    return NULL;
}
static void fire_pending_try(uint64_t main, uint64_t now) {
    for (int i = 0; i < g_fire_pend_n; i++) {
        fire_pending *p = &g_fire_pend[i];
        if (now > p->until_ns) {
            g_fire_pend[i] = g_fire_pend[--g_fire_pend_n];
            i--;
            continue;
        }
        fire_slot *f = fire_find(p->hash, p->pos, 2.5f);
        if (!f || !f->actor) continue;
        int blue = (p->flags & S2A_COOP_FIRE_BLUE) != 0;
        uint64_t chm = fire_chem(main, f->actor);
        if (chm && fire_burning(chm) == p->on) {
            f->on = p->on, f->blue = blue, f->echo_until_ns = now + FIRE_ECHO_NS;
            g_fire_pend[i] = g_fire_pend[--g_fire_pend_n];
            i--;
            continue;
        }
        if (fire_apply_native(main, chm, p->on, blue)) {
            f->on = p->on, f->blue = blue, f->echo_until_ns = now + FIRE_ECHO_NS;
            g_fire_pend[i] = g_fire_pend[--g_fire_pend_n];
            i--;
        }
    }
}
static void fire_land_event(uint64_t main, const s2a_coop_fire *e) {
    uint64_t now = coop_mono_ns();
    fire_slot *f = fire_find(e->hash, e->pos, 2.5f);
    if (f && f->actor) {
        uint64_t chm = fire_chem(main, f->actor);
        int blue = (e->flags & S2A_COOP_FIRE_BLUE) != 0;
        if (fire_apply_native(main, chm, e->on ? 1 : 0, blue)) {
            f->on = e->on ? 1 : 0, f->blue = blue, f->echo_until_ns = now + FIRE_ECHO_NS;
            LOG("coop 火落地：hash=%u %s", e->hash, e->on ? "点燃" : "熄灭");
        }
        return;
    }
    if (g_fire_pend_n >= FIRE_PEND_MAX) g_fire_pend_n--;
    fire_pending *p = &g_fire_pend[g_fire_pend_n++];
    p->hash = e->hash, p->area = e->area, p->on = e->on, p->flags = e->flags;
    memcpy(p->pos, e->pos, sizeof p->pos);
    p->until_ns = now + FIRE_PEND_NS;
}
static void fire_tick(uint64_t main, uint64_t pa, const float me[3]) {
    (void)me;
    if (!coop_feature_on(COOP_F_WORLD)) return;
    if (g_fire_area != g_area_hash) {
        g_fire_area = g_area_hash;
        memset(g_fires, 0, sizeof g_fires);
        g_fire_n = 0;
        g_fire_pend_n = 0;
    }
    uint64_t now = coop_mono_ns();
    if (g_fire_pend_n) fire_pending_try(main, now);
    static uint64_t last_scan;
    if (last_scan && now - last_scan < 500000000ull) return;
    last_scan = now;
    if (!pa || !in_window(pa + PROC_UNIT, 8)) return;
    uint64_t start = ld64(pa + PROC_UNIT);
    if (!in_window(start, 0x60)) return;
    uint64_t u = start, unit_vt = ld64(start);
    for (unsigned step = 0; step < 16384 && in_window(u, 0x60); step++) {
        uint64_t next = ld64(u + UNIT_NODE + 8);
        uint64_t a = ld64(u) == unit_vt ? ld64(u + UNIT_ACTOR) : 0;
        if (proc_alive(a) && in_window(a + 0x1c, 48) && in_window(a + ACTOR_MTX, 48)) {
            const char *nm = (const char *)(uintptr_t)(a + 0x1c);
            if (!fire_name_ok(nm) || !in_window(a + ACTOR_MTX, 48)) {
                // 名称不匹配跳过
            } else {
                uint32_t uid = ld32(a + PROC_ID);
                fire_slot *f = NULL;
                for (int i = 0; i < g_fire_n; i++)
                    if (g_fires[i].actor == a && g_fires[i].unit_id == uid) { f = &g_fires[i]; break; }
                uint64_t chm = fire_chem(main, a);
                int on = fire_burning(chm), blue = on && fire_chem_blue(chm);
                if (!f && g_fire_n < FIRE_MAX) {
                    f = &g_fires[g_fire_n++];
                    memset(f, 0, sizeof *f);
                    f->actor = a, f->unit = ld64(a + PROC_UNIT), f->unit_id = uid;
                    f->hash = enemy_actor_hash(main, a);
                    const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
                    f->pos[0] = m[3], f->pos[1] = m[7], f->pos[2] = m[11];
                    f->on = on, f->blue = blue, f->found_ns = now;
                } else if (f) {
                    const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
                    f->pos[0] = m[3], f->pos[1] = m[7], f->pos[2] = m[11];
                    if ((on != f->on || blue != f->blue) && f->found_ns && now - f->found_ns > FIRE_SETTLE_NS &&
                        now > f->echo_until_ns) {
                        coop_w_send_fire(f->hash, g_area_hash, f->pos, on, blue ? S2A_COOP_FIRE_BLUE : 0);
                        LOG("coop 火发送：%s hash=%u %s", nm, f->hash, on ? "点燃" : "熄灭");
                        f->on = on, f->blue = blue;
                    }
                }
            }
        }
        if (next == u || !in_window(next, 0x60)) break;
        u = next;
    }
}

// W6 命中开关 / 火把（SWITCH_HIT）：输出信号位变化发送；落地用原生 setEmittingOutputSignal（火把再同步化学点燃/熄灭）。
// 真机核验未做（偏移来自参考 1.9.0）；地板开关（SWITCH）的压板体扫描仍待移植。
typedef struct {
    uint64_t actor, unit;
    uint32_t unit_id, hash;
    uint8_t on, torch;
    uint64_t found_ns, echo_until_ns;
} swh_slot;
#define SWH_MAX 32
#define SWH_SETTLE_NS 1500000000ull
#define SWH_ECHO_NS 2500000000ull
#define SWH_PEND_MAX 16
typedef struct {
    uint32_t hash, area;
    uint8_t on, torch;
    uint64_t until_ns;
} swh_pending;
static swh_slot g_swh[SWH_MAX];
static int g_swh_n;
static uint32_t g_swh_area;
static swh_pending g_swh_pend[SWH_PEND_MAX];
static int g_swh_pend_n;

static int swh_is_torch(const char *n) {
    return !strncmp(n, "SwitchCandlestick", 17) || !strcmp(n, "Test_Candlestick") || !strcmp(n, "DgnObj_Candle");
}
static int swh_name_ok(const char *n) {
    if (!n || !*n) return 0;
    return !strncmp(n, "SwitchHit", 9) || !strncmp(n, "DgnObj_SwitchTarget", 19) || swh_is_torch(n) ||
           !strncmp(n, "SwitchTilt", 10);
}
static int swh_signal(uint64_t a) { return (int)(ld32(a + ACTOR_OUT_SIGNALS) & 1u); }
static void swh_apply_native(uint64_t main, swh_slot *s, int on) {
    fn3_t sig = (fn3_t)(uintptr_t)(main + A_SET_OUT_SIGNAL);
    sig(s->actor, 0, on ? 1 : 0);
    if (s->torch) {
        uint64_t chm = fire_chem(main, s->actor);
        if (chm) fire_apply_native(main, chm, on, 0);
    }
    s->on = on ? 1 : 0;
}
static swh_slot *swh_find(uint32_t hash) {
    for (int i = 0; i < g_swh_n; i++)
        if (g_swh[i].hash == hash) return &g_swh[i];
    return NULL;
}
static void swh_land_event(uint64_t main, const s2a_coop_switch *e) {
    uint64_t now = coop_mono_ns();
    swh_slot *s = swh_find(e->hash);
    if (s && s->actor) {
        if (swh_signal(s->actor) != (int)e->on || (s->torch && s->on != (int)e->on)) {
            swh_apply_native(main, s, e->on ? 1 : 0);
            LOG("coop 命中开关落地：hash=%u %s", e->hash, e->on ? "开" : "关");
        }
        s->echo_until_ns = now + SWH_ECHO_NS;
        return;
    }
    if (g_swh_pend_n >= SWH_PEND_MAX) g_swh_pend_n--;
    swh_pending *p = &g_swh_pend[g_swh_pend_n++];
    p->hash = e->hash, p->area = e->area, p->on = e->on, p->until_ns = now + 60000000000ull;
}
static void swh_pending_try(uint64_t main, uint64_t now) {
    for (int i = 0; i < g_swh_pend_n; i++) {
        swh_pending *p = &g_swh_pend[i];
        if (now > p->until_ns) {
            g_swh_pend[i] = g_swh_pend[--g_swh_pend_n];
            i--;
            continue;
        }
        swh_slot *s = swh_find(p->hash);
        if (!s || !s->actor) continue;
        swh_apply_native(main, s, p->on ? 1 : 0);
        s->echo_until_ns = now + SWH_ECHO_NS;
        g_swh_pend[i] = g_swh_pend[--g_swh_pend_n];
        i--;
    }
}
static void swh_tick(uint64_t main, uint64_t pa) {
    if (!coop_feature_on(COOP_F_WORLD)) return;
    if (g_swh_area != g_area_hash) {
        g_swh_area = g_area_hash;
        memset(g_swh, 0, sizeof g_swh);
        g_swh_n = 0;
        g_swh_pend_n = 0;
    }
    uint64_t now = coop_mono_ns();
    if (g_swh_pend_n) swh_pending_try(main, now);
    static uint64_t last;
    if (last && now - last < 500000000ull) return;
    last = now;
    if (!pa || !in_window(pa + PROC_UNIT, 8)) return;
    uint64_t start = ld64(pa + PROC_UNIT);
    if (!in_window(start, 0x60)) return;
    uint64_t u = start, unit_vt = ld64(start);
    for (unsigned step = 0; step < 16384 && in_window(u, 0x60); step++) {
        uint64_t next = ld64(u + UNIT_NODE + 8);
        uint64_t a = ld64(u) == unit_vt ? ld64(u + UNIT_ACTOR) : 0;
        if (proc_alive(a) && in_window(a + 0x1c, 48) && in_window(a + ACTOR_OUT_SIGNALS, 4)) {
            const char *nm = (const char *)(uintptr_t)(a + 0x1c);
            if (swh_name_ok(nm)) {
                uint32_t uid = ld32(a + PROC_ID);
                swh_slot *s = NULL;
                for (int i = 0; i < g_swh_n; i++)
                    if (g_swh[i].actor == a && g_swh[i].unit_id == uid) { s = &g_swh[i]; break; }
                int on = swh_signal(a);
                if (!s && g_swh_n < SWH_MAX) {
                    s = &g_swh[g_swh_n++];
                    memset(s, 0, sizeof *s);
                    s->actor = a, s->unit = ld64(a + PROC_UNIT), s->unit_id = uid;
                    s->hash = enemy_actor_hash(main, a);
                    s->torch = (uint8_t)swh_is_torch(nm);
                    s->on = (uint8_t)on;
                    s->found_ns = now;
                } else if (s && on != s->on && s->found_ns && now - s->found_ns > SWH_SETTLE_NS &&
                           now > s->echo_until_ns) {
                    coop_w_send_switch_hit(s->hash, g_area_hash, on);
                    LOG("coop 命中开关发送：%s hash=%u %s", nm, s->hash, on ? "开" : "关");
                    s->on = (uint8_t)on;
                }
            }
        }
        if (next == u || !in_window(next, 0x60)) break;
        u = next;
    }
}

// W5/F4 元素箭原生状态启动（参考 elemarrow.inc）：命中时调用游戏原生 A_ELEMARROW_START(status, kind)，
// 并每帧轮询状态位结束；伤害上限的原生 HLE 覆写（A_ELEMARROW_DAMAGE）本仓库尚未接，友伤预算模型仍只在离线层。
static s2a_coop_pvp_elem g_elem;
static uint64_t g_elem_pa;
static uint32_t g_elem_uid;
static uint64_t elem_status_addr(uint64_t main, uint64_t pa) {
    if (!pa || !in_window(pa + ELEMARROW_STATUS + 0x18, 0x18)) return 0;
    uint64_t st = pa + ELEMARROW_STATUS;
    if (ld64(st) != main + ELEMARROW_STATUS_VT || ld64(st + 0x10) != pa) return 0;
    return st;
}
static int elem_native_start(uint64_t main, uint64_t pa, int arrow_kind, int foe) {
    int i = s2a_coop_pvp_elem_of_arrow(arrow_kind);
    if (i < 0 || !pa) return 0;
    if (g_elem_pa != pa || g_elem_uid != ld32(pa + PROC_ID)) {
        s2a_coop_pvp_elem_init(&g_elem);
        g_elem_pa = pa;
        g_elem_uid = ld32(pa + PROC_ID);
    }
    if (!s2a_coop_pvp_elem_start(&g_elem, arrow_kind, foe)) return 0;
    uint64_t st = elem_status_addr(main, pa);
    if (!st) {
        s2a_coop_pvp_elem_end(&g_elem, i);
        LOG("coop 元素箭：原生状态结构未就绪（status 校验失败），%s 未启动", foe ? "敌源" : "友源");
        return 0;
    }
    // 伤害上限：游戏 A_ELEMARROW_DAMAGE(status) 返回本箭种的基础伤害，由受伤计算调用；覆写需要改函数代码或插入跳板，
    // 本仓库没有运行时函数替换机制（见交接报告），这里改为写状态结构的伤害倍率字段（≤2 个 float，非 0 才写）
    // 作为下限，与原函数取的倍率相乘；真机读到倍率为 0 时说明偏移不对，只记一次日志不写。
    for (uint32_t fo = 0; fo < 2; fo++) {
        uint64_t fp = st + 0x10 + ELEMARROW_DAMAGE_MUL + 4 * fo;
        float mul = *(volatile float *)(uintptr_t)fp;
        if (isfinite(mul) && mul > 0.0f && mul < 0.5f) {
            float one = 1.0f;
            *(volatile float *)(uintptr_t)fp = one;
        }
    }
    fn2_t start = (fn2_t)(uintptr_t)(main + A_ELEMARROW_START);
    start(st, (uint64_t)(ELEMARROW_FIRST + i));
    int active = (ld16(st + 8) >> (ELEMARROW_FIRST + i)) & 1;
    LOG("coop 元素箭：%s 状态 %d %s（原生 A_ELEMARROW_START；伤害下限写状态倍率）", foe ? "敌源" : "友源",
        ELEMARROW_FIRST + i, active ? "已启动" : "未生效");
    if (!active) s2a_coop_pvp_elem_end(&g_elem, i);
    s2a_coop_net_set_local_flags(s2a_coop_pvp_elem_wire_flags(&g_elem));
    return active;
}
static void elem_poll_tick(uint64_t main, uint64_t pa) {
    if (!g_elem.active) return;
    if (pa != g_elem_pa || !pa) {
        s2a_coop_pvp_elem_init(&g_elem);
        s2a_coop_net_set_local_flags(0);
        return;
    }
    uint64_t st = elem_status_addr(main, pa);
    if (!st) {
        s2a_coop_pvp_elem_init(&g_elem);
        s2a_coop_net_set_local_flags(0);
        return;
    }
    uint16_t active = (uint16_t)((ld16(st + 8) >> ELEMARROW_FIRST) & 7u);
    for (int i = 0; i < S2A_COOP_PVP_ELEM_COUNT; i++) {
        if (!(g_elem.active & (1u << i))) continue;
        if (!(active & (1u << i))) {
            s2a_coop_pvp_elem_end(&g_elem, i);
            LOG("coop 元素箭：状态 %d 结束", ELEMARROW_FIRST + i);
        }
    }
    s2a_coop_net_set_local_flags(s2a_coop_pvp_elem_wire_flags(&g_elem));
}

// W6 地板压板开关（SWITCH）：扫描 SwitchStep*/DgnObj_SwitchStep* 的压板刚体高度，按下 >0.08 m 发送；
// 收到对端按下则按住本机压板（setFixed(false)+setLinearVelocity 向下 3 m/s），松开或 5 s 未刷新放回。
// 真机未验（参考 switches.inc / objects.inc 1.9.0 偏移）。
#define SWP_MAX 16
#define SWP_PRESSED_M 0.08f
#define SWP_HOLD_NS 5000000000ull
#define SWP_GRACE_NS 1500000000ull
#define SWP_PEND_MAX 16
typedef struct {
    uint64_t actor;
    uint32_t unit_id, hash;
    uint64_t rb, body;
    float rest_y;
    int on, holding, have_sent;
    uint64_t found_ns, hold_until_ns, released_ns;
} swp_slot;
static swp_slot g_swp[SWP_MAX];
static int g_swp_n;
static uint32_t g_swp_area;
static struct { uint32_t hash, area; uint8_t on; uint64_t until_ns; } g_swp_pend[SWP_PEND_MAX];
static int g_swp_pend_n;
typedef void (*rb_linvel_fn)(uint64_t rb, const float *v, float eps);

static int swp_name_ok(const char *n) {
    return n && (!strncmp(n, "SwitchStep", 10) || !strncmp(n, "DgnObj_SwitchStep", 17));
}
static void swp_walk(uint64_t actor, uint64_t obj, int depth, uint64_t *best_rb, uint64_t *best_body, float *best_y) {
    const float *m = (const float *)(uintptr_t)(actor + ACTOR_MTX);
    for (uint32_t off = 0; off < 0x1000; off += 8) {
        if (!in_window(obj + off, 8)) break;
        uint64_t p = ld64(obj + off);
        if (!in_window(p, 8) || (p & 7)) continue;
        if (ld64(p) == RIGID_BODY_VT) {
            if (!in_window(p + 0x1a4, 4) || !in_window(p + 0x18, 8)) continue;
            const float *bp = (const float *)(uintptr_t)(p + 0x1a0);
            float dx = bp[0] - m[3], dy = bp[1] - m[7], dz = bp[2] - m[11];
            uint64_t rb = ld64(p + 0x18);
            if (dx * dx + dz * dz < 0.5f && dy > -3.0f && dy < 3.0f && in_window(rb + 0x78, 8) &&
                ld64(rb + 0x78) == p && !(ld32(rb + 0x68) & 1u)) {
                float y = *(const float *)(uintptr_t)(p + 0x1a4);
                if (!*best_rb || y > *best_y) {
                    *best_rb = rb;
                    *best_body = p;
                    *best_y = y;
                }
            }
            continue;
        }
        if (depth < 2 && in_window(p + 0x1000, 1)) swp_walk(actor, p, depth + 1, best_rb, best_body, best_y);
    }
}
static swp_slot *swp_find(uint32_t hash) {
    for (int i = 0; i < g_swp_n; i++)
        if (g_swp[i].hash == hash) return &g_swp[i];
    return NULL;
}
static void swp_land_event(uint64_t main, const s2a_coop_switch *e) {
    (void)main;
    uint64_t now = coop_mono_ns();
    swp_slot *s = swp_find(e->hash);
    if (s) {
        if (e->on) s->hold_until_ns = now + SWP_HOLD_NS;
        else s->hold_until_ns = 0;
        return;
    }
    if (g_swp_pend_n >= SWP_PEND_MAX) g_swp_pend_n--;
    g_swp_pend[g_swp_pend_n].hash = e->hash;
    g_swp_pend[g_swp_pend_n].area = e->area;
    g_swp_pend[g_swp_pend_n].on = e->on;
    g_swp_pend[g_swp_pend_n].until_ns = now + 60000000000ull;
    g_swp_pend_n++;
}
static void swp_pending_try(uint64_t now) {
    for (int i = 0; i < g_swp_pend_n; i++) {
        if (now > g_swp_pend[i].until_ns) {
            g_swp_pend[i] = g_swp_pend[--g_swp_pend_n];
            i--;
            continue;
        }
        swp_slot *s = swp_find(g_swp_pend[i].hash);
        if (!s) continue;
        if (g_swp_pend[i].on) s->hold_until_ns = now + SWP_HOLD_NS;
        g_swp_pend[i] = g_swp_pend[--g_swp_pend_n];
        i--;
    }
}
static void swp_tick(uint64_t main, uint64_t pa) {
    if (!coop_feature_on(COOP_F_WORLD)) return;
    if (g_swp_area != g_area_hash) {
        g_swp_area = g_area_hash;
        memset(g_swp, 0, sizeof g_swp);
        g_swp_n = 0;
        g_swp_pend_n = 0;
    }
    uint64_t now = coop_mono_ns();
    if (g_swp_pend_n) swp_pending_try(now);
    if (!pa || !in_window(pa + PROC_UNIT, 8)) return;
    // 按住 / 松开：每帧对本机压板写速度
    static const float down[3] = {0, -3.0f, 0};
    for (int i = 0; i < g_swp_n; i++) {
        swp_slot *s = &g_swp[i];
        if (!s->rb || !in_window(s->rb + 0x78, 8)) continue;
        int want = s->hold_until_ns && now < s->hold_until_ns;
        if (!want && s->holding) {
            s->holding = 0;
            s->released_ns = now;
            continue;
        }
        if (want && !s->holding) {
            if (ld32(s->rb + 0x68) & 0x80000u) {
                fn3_t fix = (fn3_t)(uintptr_t)(main + A_RB_SET_FIXED);
                fix(s->rb, 0, 0);
            }
            s->holding = 1;
        }
        if (want) {
            rb_linvel_fn lv = (rb_linvel_fn)(uintptr_t)(main + A_RB_SET_LINVEL);
            lv(s->rb, down, 0.0f);
        }
    }
    static uint64_t last;
    if (last && now - last < 500000000ull) return;
    last = now;
    uint64_t start = ld64(pa + PROC_UNIT);
    if (!in_window(start, 0x60)) return;
    uint64_t u = start, unit_vt = ld64(start);
    for (unsigned step = 0; step < 16384 && in_window(u, 0x60); step++) {
        uint64_t next = ld64(u + UNIT_NODE + 8);
        uint64_t a = ld64(u) == unit_vt ? ld64(u + UNIT_ACTOR) : 0;
        if (proc_alive(a) && in_window(a + 0x1c, 48) && in_window(a + ACTOR_MTX, 48)) {
            const char *nm = (const char *)(uintptr_t)(a + 0x1c);
            if (swp_name_ok(nm)) {
                uint32_t uid = ld32(a + PROC_ID);
                swp_slot *s = NULL;
                for (int i = 0; i < g_swp_n; i++)
                    if (g_swp[i].actor == a && g_swp[i].unit_id == uid) { s = &g_swp[i]; break; }
                if (!s && g_swp_n < SWP_MAX) {
                    uint64_t rb = 0, body = 0;
                    float y = 0;
                    swp_walk(a, a, 0, &rb, &body, &y);
                    if (!rb) continue;
                    s = &g_swp[g_swp_n++];
                    memset(s, 0, sizeof *s);
                    s->actor = a, s->unit_id = uid, s->rb = rb, s->body = body;
                    s->hash = enemy_actor_hash(main, a);
                    s->rest_y = *(const float *)(uintptr_t)(body + 0x1a4);
                    s->found_ns = now;
                } else if (s && s->body && in_window(s->body + 0x1a4, 4)) {
                    float y = *(const float *)(uintptr_t)(s->body + 0x1a4);
                    if (!s->holding && y > s->rest_y) s->rest_y = y;
                    int pressed = !s->holding && now > s->released_ns + SWP_GRACE_NS && s->rest_y - y > SWP_PRESSED_M;
                    if (pressed != s->on && now - s->found_ns > 1000000000ull) {
                        s->on = pressed;
                        coop_w_send_switch(s->hash, g_area_hash, pressed);
                        LOG("coop 压板开关：%s hash=%u %s", nm, s->hash, pressed ? "按下" : "抬起");
                    }
                }
            }
        }
        if (next == u || !in_window(next, 0x60)) break;
        u = next;
    }
}

// W6 塔过场乘坐（GATE_RIDE）：扫描 FldObj_DownloadTerminal_A_01 基座输出信号 0→1 发送 EvRide{pos,"Demo004_0"}；
// 落地在本机同位置（25 m 内）的基座上调用原生 setEmittingOutputSignal 触发同一过场。真机未验。
#define GATE_MAX 8
typedef struct {
    uint64_t actor;
    uint32_t unit_id;
    uint8_t prev_on;
    uint64_t found_ns, echo_until_ns;
} gate_slot;
static gate_slot g_gate_slots[GATE_MAX];
static int g_gate_n;
static uint32_t g_gate_area;
static struct { float pos[3]; uint64_t until_ns; } g_gate_pending;
static int g_gate_pend_on;

static void gate_land_event(uint64_t main, const s2a_coop_gate_ride *e) {
    if (!e || strncmp(e->event, "Demo004_0", 9)) return;
    uint64_t now = coop_mono_ns();
    for (int i = 0; i < g_gate_n; i++) {
        gate_slot *s = &g_gate_slots[i];
        if (!s->actor || !proc_alive(s->actor)) continue;
        const float *m = (const float *)(uintptr_t)(s->actor + ACTOR_MTX);
        float dx = m[3] - e->pos[0], dz = m[11] - e->pos[2];
        if (dx * dx + dz * dz > 25.0f) continue;
        if (!(ld32(s->actor + ACTOR_OUT_SIGNALS) & 1u)) {
            fn3_t sig = (fn3_t)(uintptr_t)(main + A_SET_OUT_SIGNAL);
            sig(s->actor, 0, 1);
            s->prev_on = 1;
            s->echo_until_ns = now + 5000000000ull;
            LOG("coop 塔过场落地：本机基座已触发（%.1f, %.1f）", m[3], m[11]);
        }
        return;
    }
    memcpy(g_gate_pending.pos, e->pos, sizeof g_gate_pending.pos);
    g_gate_pending.until_ns = now + 15000000000ull;
    g_gate_pend_on = 1;
}
static void gate_tick(uint64_t main, uint64_t pa) {
    if (!coop_feature_on(COOP_F_WORLD)) return;
    if (g_gate_area != g_area_hash) {
        g_gate_area = g_area_hash;
        memset(g_gate_slots, 0, sizeof g_gate_slots);
        g_gate_n = 0;
        g_gate_pend_on = 0;
    }
    uint64_t now = coop_mono_ns();
    if (g_gate_pend_on) {
        if (now > g_gate_pending.until_ns) {
            g_gate_pend_on = 0;
        } else {
            for (int i = 0; i < g_gate_n; i++) {
                gate_slot *s = &g_gate_slots[i];
                if (!s->actor || !proc_alive(s->actor)) continue;
                const float *m = (const float *)(uintptr_t)(s->actor + ACTOR_MTX);
                float dx = m[3] - g_gate_pending.pos[0], dz = m[11] - g_gate_pending.pos[2];
                if (dx * dx + dz * dz > 25.0f) continue;
                if (!(ld32(s->actor + ACTOR_OUT_SIGNALS) & 1u)) {
                    fn3_t sig = (fn3_t)(uintptr_t)(main + A_SET_OUT_SIGNAL);
                    sig(s->actor, 0, 1);
                    s->prev_on = 1;
                    s->echo_until_ns = now + 5000000000ull;
                    LOG("coop 塔过场落地：本机基座已触发（挂起后加载）");
                }
                g_gate_pend_on = 0;
                break;
            }
        }
    }
    static uint64_t last;
    if (last && now - last < 500000000ull) return;
    last = now;
    if (!pa || !in_window(pa + PROC_UNIT, 8)) return;
    uint64_t start = ld64(pa + PROC_UNIT);
    if (!in_window(start, 0x60)) return;
    uint64_t u = start, unit_vt = ld64(start);
    for (unsigned step = 0; step < 16384 && in_window(u, 0x60); step++) {
        uint64_t next = ld64(u + UNIT_NODE + 8);
        uint64_t a = ld64(u) == unit_vt ? ld64(u + UNIT_ACTOR) : 0;
        if (proc_alive(a) && in_window(a + 0x1c, 48) && in_window(a + ACTOR_MTX, 48)) {
            const char *nm = (const char *)(uintptr_t)(a + 0x1c);
            if (botw_gate_tower_name(nm)) {
                uint32_t uid = ld32(a + PROC_ID);
                gate_slot *s = NULL;
                for (int i = 0; i < g_gate_n; i++)
                    if (g_gate_slots[i].actor == a && g_gate_slots[i].unit_id == uid) { s = &g_gate_slots[i]; break; }
                if (!s && g_gate_n < GATE_MAX) {
                    s = &g_gate_slots[g_gate_n++];
                    memset(s, 0, sizeof *s);
                    s->actor = a, s->unit_id = uid;
                    s->found_ns = now;
                    s->prev_on = (uint8_t)(ld32(a + ACTOR_OUT_SIGNALS) & 1u);
                } else if (s) {
                    uint8_t on = (uint8_t)(ld32(a + ACTOR_OUT_SIGNALS) & 1u);
                    if (!s->prev_on && on && s->found_ns && now - s->found_ns > 1000000000ull && now > s->echo_until_ns) {
                        const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
                        float p[3] = {m[3], m[7], m[11]};
                        coop_w_send_gate_ride(p, "Demo004_0");
                        LOG("coop 塔过场发送：基座 (%.1f, %.1f)", p[0], p[2]);
                    }
                    s->prev_on = on;
                }
            }
        }
        if (next == u || !in_window(next, 0x60)) break;
        u = next;
    }
}

// W7 共享背包落地：把收到的物品增量写进本机背包（原生 A_POUCH_ADD）。SafeString 放本机栈上（同进程窗口内）。
static int pouch_add_item(uint64_t main, const char *name, int count) {
    if (!main || !name || !*name || count <= 0) return 0;
    uint64_t mgr = in_window(main + A_POUCH_MGR, 8) ? ld64(main + A_POUCH_MGR) : 0;
    if (!mgr || !in_window(mgr, 8)) return 0;
    if (strlen(name) >= 0xe0) return 0;
    uint64_t vt = in_window(main + A_SAFESTRING_VT_SLOT, 8) ? ld64(main + A_SAFESTRING_VT_SLOT) : 0;
    if (!vt) return 0;
    struct {
        uint64_t vt, ptr;
        char text[0xe0];
    } ss;
    memset(&ss, 0, sizeof ss);
    ss.vt = vt + 0x10;
    snprintf(ss.text, sizeof ss.text, "%s", name);
    ss.ptr = (uint64_t)(uintptr_t)ss.text;
    fn2_t add = (fn2_t)(uintptr_t)(main + A_POUCH_ADD);
    add((uint64_t)(uintptr_t)&ss, (uint64_t)count);
    return 1;
}

// W7 共享背包负向增量：从本机背包移除（原生 A_POUCH_REMOVE1(mgr, SafeString*)；每次一件）。
static int pouch_remove_item(uint64_t main, const char *name, int count) {
    if (!main || !name || !*name || count <= 0) return 0;
    uint64_t mgr = in_window(main + A_POUCH_MGR, 8) ? ld64(main + A_POUCH_MGR) : 0;
    if (!mgr || !in_window(mgr, 8)) return 0;
    if (strlen(name) >= 0xe0) return 0;
    uint64_t vt = in_window(main + A_SAFESTRING_VT_SLOT, 8) ? ld64(main + A_SAFESTRING_VT_SLOT) : 0;
    if (!vt) return 0;
    struct {
        uint64_t vt, ptr;
        char text[0xe0];
    } ss;
    memset(&ss, 0, sizeof ss);
    ss.vt = vt + 0x10;
    snprintf(ss.text, sizeof ss.text, "%s", name);
    ss.ptr = (uint64_t)(uintptr_t)ss.text;
    fn2_t rem = (fn2_t)(uintptr_t)(main + A_POUCH_REMOVE1);
    for (int i = 0; i < count; i++) rem(mgr, (uint64_t)(uintptr_t)&ss);
    return 1;
}

// W7 共享背包发送：读本机 pouch（mgr+0x68 链表；参考 gate.inc pouch_read），每 250 ms 与基线对比，
// 本机增量经 coop_w_send_sharedinv 发出；远端落地记入回显表，避免发回（参考 sharedinv.inc 差分口径）。
#define POUCH_KINDS_MAX 128
typedef struct {
    char name[64];
    int32_t count;
} pouch_kind;
static pouch_kind g_pouch_prev[POUCH_KINDS_MAX];
static int g_pouch_prev_n = -1;
static uint64_t g_sinv_poll_ns;
static struct {
    char name[64];
    int32_t delta;
    uint64_t until_ns;
} g_sinv_echo[16];
static int sharedinv_handles_name(const char *name) {
    if (!name || !name[0]) return 0;
    if (!strncmp(name, "Item_Cook_", 10)) return 0;
    if (!strcmp(name, "Weapon_Bow_071") || !strcmp(name, "Weapon_Sword_070")) return 0;
    if (!strncmp(name, "Item_", 5) || !strncmp(name, "Animal_Insect_", 14) || !strcmp(name, "BeeHome")) return 1;
    if (strstr(name, "Arrow")) return 1;
    if (!strcmp(name, "Obj_DungeonClearSeal") || !strcmp(name, "Obj_KorokNuts")) return 1;
    if (!strncmp(name, "Weapon_", 7) || !strncmp(name, "Armor_", 6)) return 1;
    return 0;
}
static int pouch_read(uint64_t main, pouch_kind *out, int cap) {
    if (!main || !in_window(main + A_POUCH_MGR, 8)) return -1;
    uint64_t mgr = ld64(main + A_POUCH_MGR);
    if (!in_window(mgr, 0x80)) return -1;
    uint64_t head = mgr + 0x68, node = ld64(head + 8);
    int n = 0, step = 0;
    for (; step < 1000 && in_window(node, 0x38) && node != head; step++, node = ld64(node + 8)) {
        uint64_t item = node - 8, np = ld64(item + 0x30);
        char name[64];
        read_guest_cstr(np, name, sizeof name);
        if (!name[0] || !sharedinv_handles_name(name)) continue;
        int32_t type = (int32_t)ld32(item + 0x18), value = (int32_t)ld32(item + 0x20);
        int32_t count = (type == 2 || type >= 7) ? value : 1;
        int k = 0;
        while (k < n && strcmp(out[k].name, name)) k++;
        if (k == n) {
            if (n == cap) continue;
            snprintf(out[n].name, sizeof out[n].name, "%s", name);
            out[n].count = 0;
            n++;
        }
        out[k].count += count;
    }
    return n;
}
static void sharedinv_note_applied(const char *name, int32_t delta) {
    if (!name || !*name || !delta) return;
    uint64_t now = coop_mono_ns();
    int k = -1;
    for (int i = 0; i < 16; i++) {
        if (!g_sinv_echo[i].name[0] || now >= g_sinv_echo[i].until_ns) continue;
        if (!strcmp(g_sinv_echo[i].name, name) && (g_sinv_echo[i].delta > 0) == (delta > 0)) {
            k = i;
            break;
        }
    }
    if (k < 0) {
        int oldest = 0;
        for (int i = 0; i < 16; i++) {
            if (!g_sinv_echo[i].name[0] || now >= g_sinv_echo[i].until_ns) {
                k = i;
                break;
            }
            if (g_sinv_echo[i].until_ns < g_sinv_echo[oldest].until_ns) oldest = i;
        }
        if (k < 0) k = oldest;
        memset(&g_sinv_echo[k], 0, sizeof g_sinv_echo[k]);
        snprintf(g_sinv_echo[k].name, sizeof g_sinv_echo[k].name, "%s", name);
    }
    g_sinv_echo[k].delta += delta;
    g_sinv_echo[k].until_ns = now + 2000000000ull;
}
static int32_t sharedinv_echo_absorb(const char *name, int32_t d, uint64_t now) {
    for (int i = 0; i < 16 && d; i++) {
        if (!g_sinv_echo[i].name[0] || strcmp(g_sinv_echo[i].name, name)) continue;
        if (now >= g_sinv_echo[i].until_ns) {
            g_sinv_echo[i].name[0] = 0;
            continue;
        }
        if ((d > 0) != (g_sinv_echo[i].delta > 0)) continue;
        int32_t a = d > 0 ? (d < g_sinv_echo[i].delta ? d : g_sinv_echo[i].delta)
                          : (d > g_sinv_echo[i].delta ? d : g_sinv_echo[i].delta);
        d -= a;
        g_sinv_echo[i].delta -= a;
        if (!g_sinv_echo[i].delta) g_sinv_echo[i].name[0] = 0;
    }
    return d;
}
static void sharedinv_send_delta(const char *name, int32_t delta, int32_t before, int32_t after) {
    if (!delta) return;
    s2a_coop_sharedinv ev;
    memset(&ev, 0, sizeof ev);
    ev.kind = S2A_COOP_SINV_ITEM;
    ev.delta = delta > 999 ? 999 : delta < -999 ? -999 : delta;
    snprintf(ev.name, sizeof ev.name, "%s", name);
    if (!s2a_coop_sharedinv_ok(&ev)) return;
    coop_w_send_sharedinv(&ev);
    LOG("coop 共享背包发送：%s %+d（%d → %d）", name, delta, before, after);
}
static void sharedinv_tick(uint64_t main) {
    if (!main || !coop_inv_shared()) return;
    uint64_t now = coop_mono_ns();
    if (now < g_sinv_poll_ns) return;
    g_sinv_poll_ns = now + 250000000ull;
    static pouch_kind cur[POUCH_KINDS_MAX];
    int cn = pouch_read(main, cur, POUCH_KINDS_MAX);
    if (cn < 0) {
        g_pouch_prev_n = -1;
        return;
    }
    if (g_pouch_prev_n < 0) {
        memcpy(g_pouch_prev, cur, sizeof cur[0] * (size_t)cn);
        g_pouch_prev_n = cn;
        LOG("coop 共享背包基线：%d 种", cn);
        return;
    }
    for (int i = 0; i < cn; i++) {
        int32_t before = 0;
        for (int j = 0; j < g_pouch_prev_n; j++)
            if (!strcmp(g_pouch_prev[j].name, cur[i].name)) {
                before = g_pouch_prev[j].count;
                break;
            }
        int32_t d = cur[i].count - before;
        if (!d) continue;
        int32_t left = sharedinv_echo_absorb(cur[i].name, d, now);
        if (left) sharedinv_send_delta(cur[i].name, left, before, cur[i].count);
    }
    for (int j = 0; j < g_pouch_prev_n; j++) {
        if (g_pouch_prev[j].count <= 0) continue;
        int found = 0;
        for (int i = 0; i < cn; i++)
            if (!strcmp(cur[i].name, g_pouch_prev[j].name)) {
                found = 1;
                break;
            }
        if (found) continue;
        int32_t left = sharedinv_echo_absorb(g_pouch_prev[j].name, -g_pouch_prev[j].count, now);
        if (left) sharedinv_send_delta(g_pouch_prev[j].name, left, g_pouch_prev[j].count, 0);
    }
    memcpy(g_pouch_prev, cur, sizeof cur[0] * (size_t)cn);
    g_pouch_prev_n = cn;
}

// W6 宝箱关闭（CHEST_SHUT）发送：本机玩家播开箱动作 AS（GetTreasurebox_*）时，在 2.5 m 内找最近的 TBox_* actor，
// 记下它（含 HashId → 世界旗标名 MainField_<name>_<HashId>）。2 秒后旗标仍为 0（背包满、物品被拒）→ 发 CHEST_SHUT；
// 旗标已置位（正常取到物品）→ 不发。只通告「开了之后又关上」，从不发「已打开」。真机未验。
#define CHEST_SHUT_WATCH_NS 12000000000ull
#define CHEST_SHUT_SETTLE_NS 2000000000ull
static struct {
    uint64_t actor;
    uint32_t hash, area;
    float pos[3];
    uint64_t start_ns;
} g_chest;
static int chest_shut_open_as(uint64_t main, uint64_t pa) {
    if (!main || !pa) return 0;
    char n0[64], n1[64];
    read_as_name(main, pa, 0, n0, sizeof n0);
    read_as_name(main, pa, 1, n1, sizeof n1);
    return !strncmp(n0, "GetTreasurebox", 14) || !strncmp(n1, "GetTreasurebox", 14);
}
static void chest_shut_tick(uint64_t main, uint64_t pa, const float me[3]) {
    uint64_t now = coop_mono_ns();
    if (!g_chest.actor) {
        if (!chest_shut_open_as(main, pa) || !in_window(pa + PROC_UNIT, 8)) return;
        uint64_t start = ld64(pa + PROC_UNIT);
        if (!in_window(start, 0x60)) return;
        uint64_t unit_vt = ld64(start), u = start, best = 0;
        float bd = 6.25f;
        for (unsigned step = 0; step < 16384 && in_window(u, 0x60); step++) {
            uint64_t next = ld64(u + UNIT_NODE + 8);
            uint64_t a = ld64(u) == unit_vt ? ld64(u + UNIT_ACTOR) : 0;
            if (proc_alive(a) && in_window(a + 0x1c, 64) && in_window(a + ACTOR_MTX, 0x30) &&
                !strncmp((const char *)(uintptr_t)(a + 0x1c), "TBox_", 5)) {
                const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
                float dx = m[3] - me[0], dy = m[7] - me[1], dz = m[11] - me[2], d = dx * dx + dy * dy + dz * dz;
                if (d < bd) bd = d, best = a;
            }
            if (!in_window(next, 8)) break;
            u = next - UNIT_NODE;
            if (u == start) break;
        }
        uint32_t hash = best ? enemy_actor_hash(main, best) : 0;
        if (!best || !hash) return;
        const float *m = (const float *)(uintptr_t)(best + ACTOR_MTX);
        g_chest.actor = best;
        g_chest.hash = hash;
        g_chest.area = g_area_hash;
        g_chest.pos[0] = m[3], g_chest.pos[1] = m[7], g_chest.pos[2] = m[11];
        g_chest.start_ns = now;
        LOG("coop 宝箱：本机开箱 hash=%u pos=(%.1f,%.1f,%.1f)，2 秒后看旗标决定是否通告关闭", hash, m[3], m[7], m[11]);
        return;
    }
    int dead = !proc_alive(g_chest.actor) || now - g_chest.start_ns > CHEST_SHUT_WATCH_NS;
    if (!dead && now - g_chest.start_ns < CHEST_SHUT_SETTLE_NS) return;
    char flag[96];
    snprintf(flag, sizeof flag, "MainField_%.32s_%u", (const char *)(uintptr_t)(g_chest.actor + 0x1c), g_chest.hash);
    int on = gdt_get_bool_flag(main, flag);
    if (on == 0 && !dead) {
        coop_w_send_chest_shut(g_chest.hash, g_chest.area, g_chest.pos, 0);
        LOG("coop 宝箱关闭发送：%s 场景结束旗标未置位（物品被拒），已通告 %08x", flag, g_chest.area);
    } else if (on == 1) {
        LOG("coop 宝箱：%s 旗标已置位（正常取到），不发", flag);
    } else if (!on) {
        LOG("coop 宝箱：%s 读不到（旗标缓冲区未就绪），不发", flag);
    }
    memset(&g_chest, 0, sizeof g_chest);
}

// B3 CHEST_SHUT 落地：判定在 s2a_coop_chest（单测覆盖）；这里找 actor、读旗标、清跳 AI 位、播 Close。
// 闭箱姿态的长期保持要真机核对（参考的 lid 状态机还没搬过来）。
static void chest_shut_apply(uint64_t main, uint64_t pa, const float me[3]) {
    if (!g_chest_rx.until_ns) return;
    uint64_t now = coop_mono_ns();
    if (now > g_chest_rx.until_ns) {
        g_chest_rx.until_ns = 0;
        LOG("coop 宝箱关闭落地：10 秒内没找到 hash=%u 的箱子，放弃", g_chest_rx.hash);
        return;
    }
    uint64_t a = 0;
    int self_opening = 0;
    char flag[64] = "";
    int opened = 0;
    if (g_chest_rx.area == g_area_hash) {
        a = find_actor_hash(main, pa, g_chest_rx.hash);
        if (a) {
            snprintf(flag, sizeof flag, "MainField_%.32s_%u", (const char *)(uintptr_t)(a + 0x1c), g_chest_rx.hash);
            opened = gdt_get_bool_flag(main, flag) == 1;
            float m[12];
            if (in_window(a + ACTOR_MTX, sizeof m)) {
                memcpy(m, (const void *)(uintptr_t)(a + ACTOR_MTX), sizeof m);
                float dx = m[3] - me[0], dz = m[11] - me[2];
                self_opening = g_chest.actor == a && g_chest.start_ns && now - g_chest.start_ns < 10000000000ull &&
                               dx * dx + dz * dz < 16.0f;
            }
        }
    }
    int r = s2a_coop_chest_shut_decide(g_chest_rx.area, g_area_hash, opened, self_opening, a != 0);
    if (r == S2A_COOP_CHEST_SKIP_AREA) return;   // 还没走到这个区域，等超时
    g_chest_rx.until_ns = 0;
    switch (r) {
    case S2A_COOP_CHEST_SKIP_NOT_LOADED:
        LOG("coop 宝箱关闭落地：本机没加载 hash=%u 的箱子，不动", g_chest_rx.hash);
        break;
    case S2A_COOP_CHEST_SKIP_OPENED:
        LOG("coop 宝箱关闭落地：%s 本机已开，保持打开", flag);
        break;
    case S2A_COOP_CHEST_SKIP_SELF:
        LOG("coop 宝箱关闭落地：%s 本机正在开，不动", flag);
        break;
    default:
        enemy_set_ai_off(a, 0);
        play_anim(main, a, "Close");
        LOG("coop 宝箱关闭落地：%s 已清跳 AI 位并播关箱动作（闭箱姿态保持待真机核对）", flag);
        break;
    }
}

// W3 掉落落地：收到同区 DROP 用游戏原生创建（create_actor_now）复制一份，DROP_GONE 删除本机副本。
#define DROP_LAND_MAX 32
// 本机原件和远端副本都登记。地址可能被复用，删除前必须再次核对进程编号。
typedef struct {
    uint32_t id, proc_id;
    uint64_t actor;
    char name[48];
    int local;
    uint8_t pending_reason;
} tracked_drop;
static tracked_drop g_drops[DROP_LAND_MAX];
static int g_drop_n;
static uint64_t g_drop_tick_ns;
static uint32_t g_drop_uid;
static pouch_kind drop_prev[POUCH_KINDS_MAX];
static int drop_prev_n;
#define DROP_LOCAL_MAX 64
static struct {
    uint64_t actor, seen_ns;
    uint32_t proc_id, id;
    char name[48];
    float pos[3];
} local_drop[DROP_LOCAL_MAX];
static int local_drop_n;

static void drop_reset(void) {
    g_drop_n = local_drop_n = drop_prev_n = 0;
    g_drop_tick_ns = 0;
    g_pouch_prev_n = -1;
    memset(g_sinv_echo, 0, sizeof g_sinv_echo);
}
static uint32_t drop_local_id(void) {
    // 同一地点可以反复丢出同种物品。以会话和递增序号区分每次丢弃。
    return S2A_COOP_DROP_ID | ((uint32_t)(s2a_coop_net_session() + ++g_drop_uid) & 0x7fffffffu);
}
static int drop_alive(const tracked_drop *d) {
    return proc_alive(d->actor) && ld32(d->actor + PROC_ID) == d->proc_id;
}
static void track_drop(uint64_t actor, uint32_t id, const char *name, int local) {
    tracked_drop *d = &g_drops[g_drop_n++];
    *d = (tracked_drop){.id = id, .actor = actor, .proc_id = ld32(actor + PROC_ID), .local = local};
    snprintf(d->name, sizeof d->name, "%.47s", name);
}
static uint32_t drop_count_of(const pouch_kind *cur, int cn, const char *name) {
    for (int i = 0; i < cn; i++)
        if (!strcmp(cur[i].name, name)) return (uint32_t)(cur[i].count > 0 ? cur[i].count : 0);
    return 0;
}
static int drop_registered(uint64_t a) {
    for (int i = 0; i < g_drop_n; i++)
        if (g_drops[i].actor == a && drop_alive(&g_drops[i])) return 1;
    return 0;
}
static void drop_land_event(uint64_t main, const s2a_coop_drop *e) {
    for (int i = 0; i < g_drop_n; i++)
        if (g_drops[i].id == e->id) return;
    if (g_drop_n >= DROP_LAND_MAX) {
        LOG("coop 掉落落地：表满，忽略 %s id=%08x", e->name, e->id);
        return;
    }
    uint64_t a = (main && e->name[0]) ? create_actor_now(main, e->name, e->pos) : 0;
    if (!in_window(a, 0x40)) {
        LOG("coop 掉落落地：游戏拒绝 %s id=%08x pos=(%.1f,%.1f,%.1f)", e->name, e->id, e->pos[0], e->pos[1], e->pos[2]);
        return;
    }
    track_drop(a, e->id, e->name, 0);
    LOG("coop 掉落落地：生成 %s id=%08x pos=(%.1f,%.1f,%.1f)", e->name, e->id, e->pos[0], e->pos[1], e->pos[2]);
}
static void drop_gone_land_event(uint64_t main, const s2a_coop_drop_gone *e) {
    for (int i = 0; i < g_drop_n; i++) {
        if (g_drops[i].id != e->id) continue;
        if (main && drop_alive(&g_drops[i])) {
            fn2_t del = (fn2_t)(uintptr_t)(main + A_DELETE_ACTOR);
            del(g_drops[i].actor, 0);
        }
        LOG("coop 掉落移除：%s id=%08x reason=%u", g_drops[i].name, e->id, e->reason);
        g_drops[i] = g_drops[--g_drop_n];
        return;
    }
}

// 独立于共享背包。比较相邻快照，只有实体消失才判拾取，避免已有同名物品触发误删。
static void drop_scan(uint64_t now) {
    uint64_t main = g_main_cache, pa = 0;
    if (!main || !in_window(main + BOTW_PINFO_OFF, 8)) return;
    uint64_t pi = ld64(main + BOTW_PINFO_OFF);
    if (in_window(pi + 0x60, 8)) pa = ld64(pi + 0x60);
    if (!in_window(pa + PROC_UNIT, 8)) return;
    static pouch_kind cur[POUCH_KINDS_MAX];
    int cn = pouch_read(main, cur, POUCH_KINDS_MAX);
    if (cn < 0) return;
    for (int i = 0; i < g_drop_n; i++) {
        tracked_drop *d = &g_drops[i];
        if (!d->pending_reason) {
            if (drop_alive(d)) continue;
            if (drop_count_of(cur, cn, d->name) > drop_count_of(drop_prev, drop_prev_n, d->name))
                d->pending_reason = S2A_COOP_DROP_PICKED;
            else if (d->local)
                d->pending_reason = S2A_COOP_DROP_VANISHED;
        }
        if (d->pending_reason && !coop_w_send_drop_gone(d->id, d->pending_reason)) continue;
        g_drops[i--] = g_drops[--g_drop_n];
    }
    uint64_t start = ld64(pa + PROC_UNIT);
    if (!in_window(start, 0x60)) return;
    uint64_t unit_vt = ld64(start), u = start;
    const float *pm = (const float *)(uintptr_t)(pa + ACTOR_MTX);
    int seen[DROP_LOCAL_MAX];
    memset(seen, 0, sizeof seen);
    for (unsigned step = 0; step < 16384 && in_window(u, 0x60); step++) {
        uint64_t next = ld64(u + UNIT_NODE + 8);
        uint64_t a = ld64(u) == unit_vt ? ld64(u + UNIT_ACTOR) : 0;
        if (proc_alive(a) && in_window(a + 0x1c, 48) && in_window(a + ACTOR_MTX, 0x30) && a != pa && !drop_registered(a)) {
            const char *nm = (const char *)(uintptr_t)(a + 0x1c);
            if (!strncmp(nm, "Item_", 5) || !strncmp(nm, "Animal_Insect_", 14) || strstr(nm, "Arrow") || !strncmp(nm, "Weapon_", 7)) {
                const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
                float dx = m[3] - pm[3], dy = m[7] - pm[7], dz = m[11] - pm[11];
                if (dx * dx + dy * dy + dz * dz < 64.0f) {
                    int k = 0;
                    uint32_t proc_id = ld32(a + PROC_ID);
                    while (k < local_drop_n && (local_drop[k].actor != a || local_drop[k].proc_id != proc_id)) k++;
                    if (k == local_drop_n && k < DROP_LOCAL_MAX) {
                        // 也记录先前已在地上的实体，避免把后来消耗同名物品误判为丢出。
                        local_drop_n++;
                        local_drop[k].actor = a;
                        local_drop[k].proc_id = proc_id;
                        local_drop[k].seen_ns = now;
                        local_drop[k].id = 0;
                        snprintf(local_drop[k].name, sizeof local_drop[k].name, "%.47s", nm);
                        uint32_t count = drop_count_of(cur, cn, local_drop[k].name);
                        for (int j = 0; j < drop_prev_n; j++) {
                            if (strcmp(drop_prev[j].name, local_drop[k].name) || drop_prev[j].count <= (int32_t)count) continue;
                            drop_prev[j].count--;
                            local_drop[k].id = drop_local_id();
                            break;
                        }
                    }
                    if (k < local_drop_n) {
                        local_drop[k].pos[0] = m[3];
                        local_drop[k].pos[1] = m[7];
                        local_drop[k].pos[2] = m[11];
                        seen[k] = 1;
                    }
                }
            }
        }
        if (!in_window(next, 8)) break;
        u = next - UNIT_NODE;
        if (u == start) break;
    }
    memcpy(drop_prev, cur, sizeof cur[0] * (size_t)cn);
    drop_prev_n = cn;
    for (int k = local_drop_n - 1; k >= 0; k--) {
        if (seen[k]) {
            if (!local_drop[k].id) continue;
            if (now - local_drop[k].seen_ns < 2000000000ull || g_drop_n == DROP_LAND_MAX) continue;
            s2a_coop_drop d = {.id = local_drop[k].id, .area = g_area_hash, .life = -1};
            memcpy(d.pos, local_drop[k].pos, sizeof d.pos);
            d.rot[3] = 1.0f;
            snprintf(d.name, sizeof d.name, "%s", local_drop[k].name);
            if (!coop_w_send_drop(&d)) continue;
            track_drop(local_drop[k].actor, d.id, d.name, 1);
            LOG("coop 掉落发送：%s id=%08x", d.name, d.id);
        }
        local_drop[k] = local_drop[--local_drop_n];
    }
}

static void drop_pouch_tick(void) {
    uint64_t now = coop_mono_ns();
    if (now - g_drop_tick_ns < 1000000000ull) return;
    g_drop_tick_ns = now;
    drop_scan(now);
}

// W3 树木砍倒（TREE）：扫描 LumberjackTree AI，倒伏位 0→1 发送 EvTree{hash,area,dir,instant}；
// 落地调用原生 A_TREE_FELL(ai) 让本机同一 hash 的树倒下；未加载的 32 条 60 s 挂起。真机未验。
#define TREE_MAX 32
#define TREE_PEND_MAX 16
typedef struct {
    uint64_t actor, ai;
    uint32_t unit_id, hash;
    uint8_t fell, sent;
    int32_t life, life_sent;
    uint64_t found_ns, echo_until_ns;
} tree_slot;
static tree_slot g_tr_trees[TREE_MAX];
static int g_tr_n;
static struct { uint32_t hash, area; int32_t life; uint64_t until_ns; } g_th_pend[8];
static int g_th_pend_n;
static uint32_t g_tr_area;
static struct { uint32_t hash, area; float dir[3]; uint8_t instant; uint64_t until_ns; } g_tr_pend[TREE_PEND_MAX];
static int g_tr_pend_n;

static uint64_t tree_ai_of(uint64_t main, uint64_t a) {
    if (!main || !in_window(a, 8)) return 0;
    uint64_t ai = ((fn1_t)(uintptr_t)(main + A_TREE_AI))(a);
    if (!in_window(ai, TREE_AI_INSTANT + 1)) return 0;
    if (!seg_ok(ai, TREE_AI_INSTANT, 1)) {
        seg_bad("TREE_AI_*", ai, TREE_AI_INSTANT);
        return 0;
    }
    if (ld64(ai) != main + TREE_AI_VT) return 0;
    return ai;
}
static tree_slot *tree_find(uint32_t hash) {
    for (int i = 0; i < g_tr_n; i++)
        if (g_tr_trees[i].hash == hash) return &g_tr_trees[i];
    return NULL;
}
static uint64_t tree_life_ptr(uint64_t main, uint64_t a) {
    if (!main || !in_window(a, 8)) return 0;
    uint64_t vt = ld64(a);
    if (!in_window(vt, ACTOR_LIFE_VF + 8)) return 0;
    uint64_t fn = ld64(vt + ACTOR_LIFE_VF);
    if (fn < main || fn >= main + 0x3000000ull) return 0;
    uint64_t p = ((fn1_t)(uintptr_t)fn)(a);
    return in_window(p, 4) ? p : 0;
}
static void tree_hit_apply(uint64_t main, const s2a_coop_tree_hit *h);
static void tree_hit_apply(uint64_t main, const s2a_coop_tree_hit *h) {
    tree_slot *s = tree_find(h->hash);
    (void)main;
    if (!s || !s->actor) {
        if (g_th_pend_n < 8) {
            g_th_pend[g_th_pend_n].hash = h->hash, g_th_pend[g_th_pend_n].area = h->area;
            g_th_pend[g_th_pend_n].life = h->life;
            g_th_pend[g_th_pend_n].until_ns = coop_mono_ns() + 2000000000ull;
            g_th_pend_n++;
        }
        return;
    }
    if (s->fell) return;
    uint64_t lp = tree_life_ptr(g_main_cache, s->actor);
    if (!lp) return;
    int32_t cur = (int32_t)ld32(lp);
    if (h->life > 0 && h->life < cur) {
        *(volatile int32_t *)(uintptr_t)lp = h->life;
        s->life = h->life;
        s->life_sent = h->life;
        LOG("coop 树受击落地：hash=%u 生命 %d → %d", h->hash, cur, h->life);
    }
}

static void tree_apply(uint64_t main, tree_slot *s) {
    if (!s || !s->actor) return;
    uint64_t ai = s->ai ? s->ai : tree_ai_of(main, s->actor);
    if (!ai) return;
    fn1_t fell = (fn1_t)(uintptr_t)(main + A_TREE_FELL);
    fell(ai);
    s->fell = 1;
    s->sent = 1;
    s->echo_until_ns = coop_mono_ns() + 5000000000ull;
}
static void tree_land_event(uint64_t main, const s2a_coop_tree *e) {
    uint64_t now = coop_mono_ns();
    tree_slot *s = tree_find(e->hash);
    if (s && s->actor) {
        if (!*(volatile uint8_t *)(uintptr_t)(s->ai + TREE_AI_FELL)) {
            tree_apply(main, s);
            LOG("coop 树落地：本机树已砍倒");
        }
        return;
    }
    if (g_tr_pend_n >= TREE_PEND_MAX) g_tr_pend_n--;
    g_tr_pend[g_tr_pend_n].hash = e->hash, g_tr_pend[g_tr_pend_n].area = e->area;
    memcpy(g_tr_pend[g_tr_pend_n].dir, e->dir, sizeof g_tr_pend[g_tr_pend_n].dir);
    g_tr_pend[g_tr_pend_n].instant = e->instant;
    g_tr_pend[g_tr_pend_n].until_ns = now + 60000000000ull;
    g_tr_pend_n++;
}
static void tree_tick(uint64_t main, uint64_t pa) {
    if (!coop_feature_on(COOP_F_WORLD)) return;
    if (g_tr_area != g_area_hash) {
        g_tr_area = g_area_hash;
        memset(g_tr_trees, 0, sizeof g_tr_trees);
        g_tr_n = 0;
        g_tr_pend_n = 0;
        g_th_pend_n = 0;
    }
    uint64_t now = coop_mono_ns();
    for (int i = 0; i < g_th_pend_n; i++) {
        if (now > g_th_pend[i].until_ns) {
            g_th_pend[i] = g_th_pend[--g_th_pend_n];
            i--;
            continue;
        }
        tree_slot *s = tree_find(g_th_pend[i].hash);
        if (!s || !s->actor) continue;
        s2a_coop_tree_hit hit;
        memset(&hit, 0, sizeof hit);
        hit.hash = g_th_pend[i].hash, hit.area = g_th_pend[i].area, hit.life = g_th_pend[i].life;
        tree_hit_apply(main, &hit);
        g_th_pend[i] = g_th_pend[--g_th_pend_n];
        i--;
    }
    for (int i = 0; i < g_tr_pend_n; i++) {
        if (now > g_tr_pend[i].until_ns) {
            g_tr_pend[i] = g_tr_pend[--g_tr_pend_n];
            i--;
            continue;
        }
        tree_slot *s = tree_find(g_tr_pend[i].hash);
        if (!s || !s->actor) continue;
        tree_apply(main, s);
        g_tr_pend[i] = g_tr_pend[--g_tr_pend_n];
        i--;
    }
    static uint64_t last;
    if (last && now - last < 500000000ull) return;
    last = now;
    if (!pa || !in_window(pa + PROC_UNIT, 8)) return;
    uint64_t start = ld64(pa + PROC_UNIT);
    if (!in_window(start, 0x60)) return;
    uint64_t u = start, unit_vt = ld64(start);
    for (unsigned step = 0; step < 16384 && in_window(u, 0x60); step++) {
        uint64_t next = ld64(u + UNIT_NODE + 8);
        uint64_t a = ld64(u) == unit_vt ? ld64(u + UNIT_ACTOR) : 0;
        if (proc_alive(a) && in_window(a + 0x1c, 48) && in_window(a + ACTOR_MTX, 48)) {
            const char *nm = (const char *)(uintptr_t)(a + 0x1c);
            if (botw_tree_name(nm)) {
                uint64_t ai = tree_ai_of(main, a);
                if (ai) {
                    uint32_t uid = ld32(a + PROC_ID);
                    tree_slot *s = NULL;
                    for (int i = 0; i < g_tr_n; i++)
                        if (g_tr_trees[i].actor == a && g_tr_trees[i].unit_id == uid) { s = &g_tr_trees[i]; break; }
                    uint8_t fell = *(volatile uint8_t *)(uintptr_t)(ai + TREE_AI_FELL);
                    uint64_t lp = fell ? 0 : tree_life_ptr(main, a);
                    int32_t life = lp ? (int32_t)ld32(lp) : 0;
                    if (life < 0 || life > 100000) life = 0;
                    if (!s && g_tr_n < TREE_MAX) {
                        s = &g_tr_trees[g_tr_n++];
                        memset(s, 0, sizeof *s);
                        s->actor = a, s->ai = ai, s->unit_id = uid;
                        s->hash = enemy_actor_hash(main, a);
                        s->fell = fell;
                        s->life = life;
                        s->life_sent = life;
                        s->found_ns = now;
                    } else if (s) {
                        s->ai = ai;
                        if (life > 0 && s->life > life && now > s->echo_until_ns) {
                            const float *m = (const float *)(uintptr_t)(a + ACTOR_MTX);
                            float from[2] = {m[3], m[11]};
                            coop_w_send_tree_hit(s->hash, g_area_hash, life, from);
                            LOG("coop 树受击发送：hash=%u 生命 %d → %d", s->hash, s->life, life);
                        }
                        if (life > 0) s->life = life;
                        if (!fell) s->sent = 0;
                        if (!s->fell && fell && s->found_ns && now - s->found_ns > 1000000000ull &&
                            now > s->echo_until_ns) {
                            float d[3];
                            memcpy(d, (const void *)(uintptr_t)(ai + TREE_AI_DIR), 12);
                            if (!isfinite(d[0]) || !isfinite(d[1]) || !isfinite(d[2])) d[0] = 0, d[1] = 0, d[2] = 1;
                            int inst = *(volatile uint8_t *)(uintptr_t)(ai + TREE_AI_INSTANT) ? 1 : 0;
                            coop_w_send_tree(s->hash, g_area_hash, d, inst);
                            LOG("coop 树发送：hash=%u 已砍倒", s->hash);
                            s->sent = 1;
                        }
                        s->fell = fell;
                    }
                }
            }
        }
        if (next == u || !in_window(next, 0x60)) break;
        u = next;
    }
}

// W6 共享过场（STORY）：读事件管理器活动事件（mgr+0x1d2b8；flow 指针 +0x68、entry 指针 +0xc0），
// 新出现 Demo*/SDemo_*/Npc_King_* 过场时发送 EvStory{flow,entry,pos,area}；主机的接收入口暂只记账（原生 event_start 待接）。
// W6 过场落地：以本机玩家为 actor 启动对端同一过场（参考 story.inc event_start_args）。meta 与请求排在 g_p2_mem 参数页
// 0x600 起（不跨帧保留）；事件管理器不可用 / 本机在事件中时 call 回 0。真机未验。
#define STORY_MEM_OFF 0x600ull
static int story_native_start(uint64_t main, uint8_t from, const char *flow, const char *entry) {
    if (!main || !flow || !*flow || !entry || !*entry || !g_p2_mem) return 0;
    uint64_t mgr = in_window(main + A_EVENT_MGR, 8) ? ld64(main + A_EVENT_MGR) : 0;
    if (!in_window(mgr, 0x1d2c0)) return 0;
    uint64_t pi = in_window(main + BOTW_PINFO_OFF, 8) ? ld64(main + BOTW_PINFO_OFF) : 0;
    uint64_t pa = in_window(pi + 0x60, 8) ? ld64(pi + 0x60) : 0;
    if (!in_window(pa + ACTOR_MTX, 0x30)) return 0;
    uint64_t svt = in_window(main + A_SAFESTRING_VT_SLOT, 8) ? ld64(main + A_SAFESTRING_VT_SLOT) : 0;
    if (!in_window(svt, 8)) return 0;
    uint64_t mem = g_p2_mem + STORY_MEM_OFF;
    s2a_coop_story_start_req r;
    memset(&r, 0, sizeof r);
    memcpy(r.actor_mtx, (const void *)(uintptr_t)(pa + ACTOR_MTX), 0x30);
    {   // 对端的起始矩阵优先（同名、10 秒内、有限）：镜头的取景要两边一致
        float use[12];
        if (s2a_coop_story_matrix(flow, g_story_req[from].flow, g_story_req[from].m, g_story_req[from].at_ns, coop_mono_ns(), use)) {
            memcpy(r.actor_mtx, use, sizeof r.actor_mtx);
            LOG("coop 过场落地：%s 用对端起始矩阵 (%.2f, %.2f, %.2f)", flow, use[3], use[7], use[11]);
        }
    }
    r.safestring_vt = svt;
    r.flow = flow;
    r.entry = entry;
    if (!s2a_coop_story_build(&r, (uint8_t *)(uintptr_t)mem, S2A_COOP_STORY_MEM)) return 0;
    uint64_t meta = mem + S2A_COOP_STORY_META_OFF, req = mem + S2A_COOP_STORY_REQ_OFF;
    st64(req + 0x40, 0);
    st64(req + 0x48, pa);
    fn1_vctor ctor = (fn1_vctor)(uintptr_t)(main + A_EVT_META_CTOR);
    ctor(meta);
    fn4_t names = (fn4_t)(uintptr_t)(main + A_EVT_META_NAMES);
    names(meta, mem + S2A_COOP_STORY_FLOW_OFF, mem + S2A_COOP_STORY_ENTRY_OFF, main + A_EMPTY_STR);
    fn2_t call = (fn2_t)(uintptr_t)(main + A_EVT_CALL);
    call(mgr, req);
    fn1_vctor dtor = (fn1_vctor)(uintptr_t)(main + A_EVT_META_DTOR);
    dtor(meta);
    return 1;
}

static void story_tick(uint64_t main, uint64_t pa, const float me[3]) {
    if (!coop_feature_on(COOP_F_WORLD) || !main || !in_window(main + A_EVENT_MGR, 8)) return;
    uint64_t mgr = ld64(main + A_EVENT_MGR);
    uint64_t ev = (mgr && in_window(mgr + 0x1d2b8, 8)) ? ld64(mgr + 0x1d2b8) : 0;
    char flow[48] = "", entry[48] = "";
    if (ev && in_window(ev + 0xc8, 8)) {
        uint64_t fp = ld64(ev + 0x68), ep = ld64(ev + 0xc0);
        if (fp && in_window(fp, 2)) read_guest_cstr(fp, flow, sizeof flow);
        if (ep && in_window(ep, 2)) read_guest_cstr(ep, entry, sizeof entry);
    }
    if (!strcmp(flow, g_story_flow) && !strcmp(entry, g_story_entry)) return;
    snprintf(g_story_flow, sizeof g_story_flow, "%s", flow);
    snprintf(g_story_entry, sizeof g_story_entry, "%s", entry);
    if (!flow[0]) return;
    // 个人传送及加载后的到达过场不能向其他玩家发送起始矩阵或播放请求。
    if (buddy_personal_flow(flow)) return;
    int cutscene = !strncmp(flow, "Demo", 4) || !strncmp(flow, "SDemo_", 6) || !strncmp(flow, "Npc_King_", 9);
    if (!cutscene) return;
    uint64_t now = coop_mono_ns();
    if (now < g_story_rx_echo_ns) return;   // 刚由对端事件启动的过场不回发
    if (s2a_coop_pvp_host_rules(s2a_coop_net_host_revive_hi()).story_off) return;
    if (pa && in_window(pa + ACTOR_MTX, 12 * sizeof(float))) {
        float m[12];
        memcpy(m, (const void *)(uintptr_t)(pa + ACTOR_MTX), sizeof m);
        coop_w_send_story_req(flow, m);   // B4：先给起始矩阵，对端起同一段时站位/镜头才对得上
    }
    coop_w_send_story(flow, entry, me, g_area_hash);
    LOG("coop 过场发送：%s / %s", flow, entry);
}

// W 线发送入口（本机采集调用）：完整走校验/去重/编码 → 网络层可靠事件。
void coop_w_send_switch(uint32_t hash, uint32_t area, int on) {
    s2a_coop_w_send_switch(&g_w_sender, w_send_to_net, hash, area, on);
}
void coop_w_send_switch_hit(uint32_t hash, uint32_t area, int on) {
    s2a_coop_w_send_switch_hit(&g_w_sender, w_send_to_net, hash, area, on);
}
void coop_w_send_story(const char *flow, const char *entry, const float pos[3], uint32_t area) {
    s2a_coop_w_send_story(&g_w_sender, w_send_to_net, flow, entry, pos, area);
}
void coop_w_send_story_req(const char *flow, const float m[12]) {
    s2a_coop_w_send_story_req(&g_w_sender, w_send_to_net, flow, m);
}
void coop_w_send_story_ack(const char *flow, const char *entry, int started) {
    s2a_coop_w_send_story_ack(&g_w_sender, w_send_to_net, flow, entry, started);
}
int coop_w_send_chest_shut(uint32_t hash, uint32_t area, const float pos[3], uint32_t flags) {
    return s2a_coop_w_send_chest_shut(&g_w_sender, w_send_to_net, hash, area, pos, flags);
}
void coop_w_send_gate_ride(const float pos[3], const char *event) {
    s2a_coop_w_send_gate_ride(&g_w_sender, w_send_to_net, pos, event);
}
void coop_w_send_gate_leave(uint32_t area, const char *name) {
    s2a_coop_w_send_gate_leave(&g_w_sender, w_send_to_net, area, name);
}
void coop_w_send_tree(uint32_t hash, uint32_t area, const float dir[3], int instant) {
    s2a_coop_w_send_tree(&g_w_sender, w_send_to_net, hash, area, dir, instant);
}
void coop_w_send_tree_hit(uint32_t hash, uint32_t area, int32_t life, const float from[2]) {
    s2a_coop_w_send_tree_hit(&g_w_sender, w_send_to_net, hash, area, life, from);
}
void coop_w_send_fire(uint32_t hash, uint32_t area, const float pos[3], int on, uint8_t flags) {
    s2a_coop_w_send_fire(&g_w_sender, w_send_to_net, hash, area, pos, on, flags);
}
int coop_w_send_drop(const s2a_coop_drop *d) { return s2a_coop_w_send_drop(&g_w_sender, w_send_to_net, d); }
int coop_w_send_drop_gone(uint32_t id, uint8_t reason) {
    return s2a_coop_w_send_drop_gone(&g_w_sender, w_send_to_net, id, reason);
}
void coop_w_send_sharedinv(const s2a_coop_sharedinv *e) {
    s2a_coop_w_send_sharedinv(&g_w_sender, w_send_to_net, e);
}

/* g_duel / g_duel_on 定义在文件开头（C2 的挥剑上报要用） */

// 进入条件：配置 duel=1。peer 为空 → 房主（RXD1 本地 47001，等访客 HELLO）；
// peer=ip[:port] → 访客（默认端口 47001）。独立 UDP 会话，不碰 SW129 47000 房间。
static void botw_duel_tick(void);
static void botw_duel_open(const s2a_coop_config *cfg) {
    if (!cfg || !cfg->duel) return;
    uint32_t ip = 0;
    int port = 0;   // 房主尚无对端，只绑定本地决斗端口
    int role = S2A_DUEL_ENTRY_HOST;
    if (cfg->peer[0]) {
        // 合作地址框缺省带着 :47000（SW129 端口）。决斗固定走 47001：把合作端口原样当决斗端口时，RXD1 帧会发到
        // SW129 房间，对端决斗 socket 一个字节都收不到。只有地址本身合法就够，端口不再取自合作字段。
        port = (int)S2A_DUEL_UDP_PORT;
        char host[64] = "";
        const char *colon = strchr(cfg->peer, ':');
        size_t n = colon ? (size_t)(colon - cfg->peer) : strlen(cfg->peer);
        if (n >= sizeof host) return;
        memcpy(host, cfg->peer, n);
        host[n] = 0;
        if (inet_pton(AF_INET, host, &ip) != 1) return;
        role = S2A_DUEL_ENTRY_GUEST;
    }
    // C1 编号由房主生成、在 HELLO 里广播；访客传 0，等房主那一条对齐（不再各自用本机时钟生成）。
    uint64_t gen = 0;
    uint32_t mid = 0;
    if (role == S2A_DUEL_ENTRY_HOST) {
        gen = (uint64_t)coop_mono_ns() ^ 0x5a2a0000ull;
        mid = (uint32_t)(coop_mono_ns() >> 20) ^ 0x1234u;
        if (!gen) gen = 1;
        if (!mid) mid = 1;
    }
    if (s2a_coop_duel_entry_open(&g_duel, role, ip, (uint16_t)port, S2A_DUEL_UDP_PORT, gen, mid, 1)) {
        g_duel_on = 1;
        LOG("coop 决斗：已按 duel=1 起独立 RXD1 会话（%s，本地端口 %u；房规与编号由房主定，角色姿态仍由合作通道提供）",
            role == S2A_DUEL_ENTRY_HOST ? "房主" : "访客", (unsigned)g_duel.local_port);
    } else {
        LOG("coop 决斗：按 duel=1 起会话失败（端口/地址）");
    }
}
// C3 决斗界面：每帧取一次状态模型，阶段/比分/生命变化时落一行日志；结束只播一次结算。
// 游戏内绘制（overlay）没有通路，这里先把界面模型的文本落到日志，供真机核对。
static void duel_ui_tick(void) {
    if (!g_duel_on) return;
    uint64_t now_ms = coop_mono_ns() / 1000000ull;
    const s2a_coop_duel_ui_state *u = s2a_coop_duel_entry_ui(&g_duel, now_ms);
    if (!u) return;
    static int last_phase = -1, last_score[2], last_hp[2], settled;
    if (u->phase != last_phase || u->score[0] != last_score[0] || u->score[1] != last_score[1] ||
        u->hp[0] != last_hp[0] || u->hp[1] != last_hp[1]) {
        LOG("coop 决斗界面：阶段=%d 比分=%d:%d 生命=%d/%d 第 %d/%d 局 剩余 %.1f s 结果=%d", u->phase, u->score[0],
            u->score[1], u->hp[0], u->hp[1], u->round_no, u->max_rounds, u->remain_ms / 1000.0, u->result);
        last_phase = u->phase;
        last_score[0] = u->score[0], last_score[1] = u->score[1];
        last_hp[0] = u->hp[0], last_hp[1] = u->hp[1];
    }
    if (u->phase == 6 && !settled) {
        settled = 1;
        char buf[256];
        s2a_coop_duel_ui_format(u, buf, sizeof buf);
        LOG("coop 决斗结算：%s（主 %d : %d 客）%s", u->result == 1 ? "主胜" : u->result == 2 ? "客胜" :
            u->result == 3 ? "平" : "未定", u->score[0], u->score[1],
            u->aborted_reason ? "（中止）" : "");
    }
}

static void botw_duel_tick(void) {
    if (!g_duel_on) return;
    s2a_coop_duel_entry_tick(&g_duel, coop_mono_ns() / 1000000ull);
    duel_ui_tick();
}

static int botw_match(const char *build_id, const char *program_id, const char *version) {
    (void)version;
    return build_id && !strcasecmp(build_id, BOTW_BUILD_ID) && program_id && !strcasecmp(program_id, BOTW_PROGRAM_ID);
}

// 站点只读核对表：addr 相对主程序；word 非 0 = 参考 1.9.0 函数首字期望值（不匹配即拒绝安装）。
// word=0 的站点没有公开参考首字（或为数据槽/字符串），只核对可读（按 06「调用后验证」记为待真机确认）。
typedef struct {
    const char *name;
    uint64_t off;
    uint32_t word;
    uint8_t kind;   // 0 指令字期望 1 指令只核可读 2 数据槽 8 字节 3 字符串
    const char *str;
} botw_site;

static const botw_site g_botw_sites[] = {
    {"A_CREATE_NOW", A_CREATE_NOW, 0xa9be7bfdu, 0, NULL},
    {"A_PARAMS_INIT", A_PARAMS_INIT, 0x52801882u, 0, NULL},
    {"A_PARAMS_ADD", A_PARAMS_ADD, 0x79c00408u, 0, NULL},
    {"A_MATERIAL_GROUPS", A_MATERIAL_GROUPS, 0xb9403828u, 0, NULL},
    {"A_PLAY_AS", A_PLAY_AS, 0xf9406c08u, 0, NULL},
    {"A_DELETE_ACTOR", A_DELETE_ACTOR, 0xa9bb7bfdu, 0, NULL},
    {"A_EQUIP_GET", A_EQUIP_GET, 0xa9bd7bfdu, 0, NULL},
    {"A_BYML_GET_U32", A_BYML_GET_U32, 0xd10103ffu, 0, NULL},
    {"A_ACTOR_TYPE", A_ACTOR_TYPE, 0xa9bf7bfdu, 0, NULL},
    // 以下站点没有公开参考首字：只核对可读（真机调用后再定值）
    {"A_CURRENT_AS", A_CURRENT_AS, 0, 1, NULL},
    {"A_FIRE_IGNITE", A_FIRE_IGNITE, 0, 1, NULL},
    {"A_FIRE_EXTINGUISH", A_FIRE_EXTINGUISH, 0, 1, NULL},
    {"A_SET_OUT_SIGNAL", A_SET_OUT_SIGNAL, 0, 1, NULL},
    {"A_RB_SET_LINVEL", A_RB_SET_LINVEL, 0, 1, NULL},
    {"A_RB_SET_FIXED", A_RB_SET_FIXED, 0, 1, NULL},
    {"A_ELEMARROW_START", A_ELEMARROW_START, 0, 1, NULL},
    {"A_ELEMARROW_DAMAGE", A_ELEMARROW_DAMAGE, 0, 1, NULL},
    {"A_HANDLE_RELEASE", A_HANDLE_RELEASE, 0, 1, NULL},
    // 数据槽 / 常量字符串
    {"A_CREATOR_SLOT", A_CREATOR_SLOT, 0, 2, NULL},
    {"A_HEAPS_SLOT", A_HEAPS_SLOT, 0, 2, NULL},
    {"A_PARAMS_VT_SLOT", A_PARAMS_VT_SLOT, 0, 2, NULL},
    {"A_SAFESTRING_VT_SLOT", A_SAFESTRING_VT_SLOT, 0, 2, NULL},
    {"A_MATERIAL_GROUPS_ARG", A_MATERIAL_GROUPS_ARG, 0, 2, NULL},
    {"A_SAFESTRING_VT", A_SAFESTRING_VT, 0, 2, NULL},
    {"A_KEY_POS", A_KEY_POS, 0, 3, "@P"},
    {"A_STR_HASHID", A_STR_HASHID, 0, 3, "HashId"},
    {"A_PAUSE_STATE", A_PAUSE_STATE, 0, 4, NULL},
    {"A_POUCH_MGR", A_POUCH_MGR, 0, 2, NULL},
    {"A_POUCH_ADD", A_POUCH_ADD, 0, 1, NULL},
    {"A_POUCH_REMOVE1", A_POUCH_REMOVE1, 0, 1, NULL},
    {"A_TREE_AI", A_TREE_AI, 0, 1, NULL},
    {"A_TREE_FELL", A_TREE_FELL, 0, 1, NULL},
    {"A_BONE_MTX", A_BONE_MTX, 0, 1, NULL},
    {"A_AS_RES_CTX", A_AS_RES_CTX, 0, 1, NULL},
    {"A_STOP_AS", A_STOP_AS, 0, 1, NULL},
    {"A_AS_SYNC_LAYER", A_AS_SYNC_LAYER, 0, 1, NULL},
    {"A_AS_SET_FRAME", A_AS_SET_FRAME, 0, 1, NULL},
    {"A_AS_SET_FRAME_ARG", A_AS_SET_FRAME_ARG, 0, 2, NULL},
    {"A_XLINK_EVENT", A_XLINK_EVENT, 0, 1, NULL},
    {"A_FX_KILL", A_FX_KILL, 0, 1, NULL},
    {"A_MAP_TYPE", A_MAP_TYPE, 0, 2, NULL},
    {"A_MAP_NAME", A_MAP_NAME, 0, 2, NULL},
    {"A_RB_SET_TRANSFORM", A_RB_SET_TRANSFORM, 0, 1, NULL},
    {"A_EVENT_MGR", A_EVENT_MGR, 0, 2, NULL},
    {"A_GDT_MGR", A_GDT_MGR, 0, 2, NULL},
    {"A_GDT_SET_BOOL", A_GDT_SET_BOOL, 0, 1, NULL},
    // W6 过场启动（结构表里核 main 段；这里再按首字可读核一遍，清单可见）
    {"A_EVT_META_CTOR", A_EVT_META_CTOR, 0, 1, NULL},
    {"A_EVT_META_NAMES", A_EVT_META_NAMES, 0, 1, NULL},
    {"A_EVT_META_DTOR", A_EVT_META_DTOR, 0, 1, NULL},
    {"A_EVT_CALL", A_EVT_CALL, 0, 1, NULL},
    {"A_EVT_PARAM_STR", A_EVT_PARAM_STR, 0, 1, NULL},
    {"A_EVT_PARAM_BOOL", A_EVT_PARAM_BOOL, 0, 1, NULL},
    // 小地图（E1）：先借图章面板定位，再找玩家旋转 pane。管理器未创建时指针为 0，安装时只核数据槽 8 字节可读
    {"A_MAPICON_MGR", A_MAPICON_MGR, 0, 2, NULL},
    {"A_SCREEN_MGR", A_SCREEN_MGR, 0, 2, NULL},
    {"A_APP_MAP_VT", A_APP_MAP_VT, 0, 2, NULL},
    {"A_MAP_PANE", A_MAP_PANE, 0, 1, NULL},
    {"A_RAY_CTOR", A_RAY_CTOR, 0, 1, NULL},
    {"A_RAY_LAYERS_WORLD", A_RAY_LAYERS_WORLD, 0, 1, NULL},
    {"A_RAY_SET_SEG", A_RAY_SET_SEG, 0, 1, NULL},
    {"A_RAY_CAST", A_RAY_CAST, 0, 1, NULL},
    {"A_RAY_HIT_POS", A_RAY_HIT_POS, 0, 1, NULL},
    {"A_RAY_DTOR", A_RAY_DTOR, 0, 1, NULL},
    {"A_WARP_EVENT", A_WARP_EVENT, 0, 1, NULL},
};

// 站点结构核对（06 B1「站点的下落」）：actor / 玩家信息这类内部偏移没有独立首字，不能按指令字核。
// 这里只核**结构关系**，前提是 main 段（构造指针都在 main 段内），逐项：
//   BOTW_PINFO_OFF / BOTW_VFR_OFF：指针落点（PINFO 槽、VFR 入口）；BOTW_POS_OFF：PlayerInfo 内 12 B 可读；
//   TREE_AI_VT：vtable 槽值落 main 段；TREE_AI_*：树 AI 对象内；ACTOR_* / ELEMARROW_*：actor 内。
// actor 内偏移的落点靠运行期拿到对象后校验：见 seg_check() 与 adapter.c 里各 tick 的 seg() 调用
// （真机运行时校验点：首次见到玩家信息 / 敌人 / 树 / 元素箭时，失败日志「coop 站点结构：…」并跳过该项，不写内存）。
typedef struct {
    const char *name;
    uint64_t off;
    uint8_t kind;   // 5 主程序内地址 6 指针槽指向 main 段内 7 兜底区间（见下）
    uint64_t lo, hi;  // kind 5/7 的可接受区间；kind 6 为 0
} botw_seg;

static const botw_seg g_botw_segs[] = {
    {"BOTW_PINFO_OFF", BOTW_PINFO_OFF, 6, 0, 0},
    {"BOTW_VFR_OFF", BOTW_VFR_OFF, 5, 0, 0},   // 首字另在函数开头单核
    {"BOTW_POS_OFF", BOTW_POS_OFF, 5, 0, 0},
    // W6 过场启动：main 段内函数 / 常量字符串；meta 与请求缓冲排在适配层自己的参数页里，由 story 落地检查
    {"A_EVT_META_CTOR", A_EVT_META_CTOR, 5, 0, 0},
    {"A_EVT_META_NAMES", A_EVT_META_NAMES, 5, 0, 0},
    {"A_EVT_META_DTOR", A_EVT_META_DTOR, 5, 0, 0},
    {"A_EVT_CALL", A_EVT_CALL, 5, 0, 0},
    {"A_EVT_PARAM_STR", A_EVT_PARAM_STR, 5, 0, 0},
    {"A_EVT_PARAM_BOOL", A_EVT_PARAM_BOOL, 5, 0, 0},
};

static int botw_segs_verify(const s2a_mod_mem *mem, char *why, size_t cap) {
    // 站点结构核对只核「不依赖游戏状态」的部分：条目地址可读、跳板与临时页位置合法。
    //   不核 PlayerInfo 指针与 PlayerInfo 里的坐标——起局时玩家信息还没建（宿主先按零核一遍再安装），核查会恒红。
    //   玩家信息 / 对象里的偏移由运行时核（coop P0′ 首帧读 pinfo、各 tick 的 in_window 守卫；失败记「coop 站点结构」）。
    for (unsigned i = 0; i < sizeof g_botw_segs / sizeof g_botw_segs[0]; i++) {
        const botw_seg *g = &g_botw_segs[i];
        uint64_t a = mem->main_base + g->off;
        if (g->kind == 6) {
            // 指针槽：只核可读（值为 0 = 还没建，合法）
            uint64_t p = 0;
            if (!mem->read(mem, a, &p, sizeof p)) {
                if (why && cap) snprintf(why, cap, "结构站点 %s（%#llx）指针槽不可读", g->name, (unsigned long long)g->off);
                return 1;
            }
            continue;
        }
        uint32_t w = 0;
        if (!mem->read(mem, a, &w, sizeof w)) {
            if (why && cap) snprintf(why, cap, "结构站点 %s（%#llx）不可读", g->name, (unsigned long long)g->off);
            return 1;
        }
    }
    return 0;
}

// 运行期结构校验：对象指针 + 段名 + [off, off+len) 必须落在 main / 窗口内（对象已由调用方 in_window 过一遍时用于复核内部偏移）。
static int seg_ok(uint64_t base, uint64_t off, uint64_t len) {
    if (!base || !in_window(base + off, len)) return 0;
    return 1;
}
static void seg_bad(const char *what, uint64_t base, uint64_t off) {
    static uint32_t logs;
    if (logs++ < 16)
        LOG("coop 站点结构：%s 在 %#llx+%#llx 不可读（真机运行时校验失败，跳过该项）", what, (unsigned long long)base,
            (unsigned long long)off);
}

static int botw_sites_verify(const s2a_mod_mem *mem, char *why, size_t cap) {
    if (!mem || !mem->read) {
        if (why && cap) snprintf(why, cap, "内存视图不可用");
        return 1;
    }
    uint32_t w = 0;
    if (!mem->read(mem, mem->main_base + BOTW_VFR_OFF, &w, sizeof w)) {
        if (why && cap) snprintf(why, cap, "VFR 站点读失败");
        return 1;
    }
    if (w != BOTW_VFR_ORIG) {
        if (why && cap) snprintf(why, cap, "VFR 首字 %08x 与原指令不符", w);
        return 1;
    }
    if (botw_segs_verify(mem, why, cap) != 0) return 1;
    {
        char z = 1;   // 空 cstring 站点：首字节必须是 0（不按首字指令核）
        if (!mem->read(mem, mem->main_base + A_EMPTY_STR, &z, 1) || z != 0) {
            if (why && cap) snprintf(why, cap, "空字符串站点 A_EMPTY_STR（%#llx）首字节不是 0", (unsigned long long)A_EMPTY_STR);
            return 1;
        }
    }
    for (unsigned i = 0; i < sizeof g_botw_sites / sizeof g_botw_sites[0]; i++) {
        const botw_site *st = &g_botw_sites[i];
        if (!strcmp(st->name, "A_EMPTY_STR")) continue;
        uint64_t a = mem->main_base + st->off;
        if (st->kind == 0 || st->kind == 1) {
            uint32_t word = 0;
            if (!mem->read(mem, a, &word, sizeof word)) {
                if (why && cap) snprintf(why, cap, "站点 %s（%#llx）不可读", st->name, (unsigned long long)st->off);
                return 1;
            }
            if (st->kind == 0 && word != st->word) {
                if (why && cap)
                    snprintf(why, cap, "站点 %s 首字 %08x != 期望 %08x", st->name, word, st->word);
                return 1;
            }
        } else if (st->kind == 2) {
            uint64_t v = 0;
            if (!mem->read(mem, a, &v, sizeof v)) {
                if (why && cap) snprintf(why, cap, "数据槽 %s（%#llx）不可读", st->name, (unsigned long long)st->off);
                return 1;
            }
        } else if (st->kind == 3) {
            char buf[16] = {0};
            size_t n = st->str ? strlen(st->str) : 0;   // NULL = 空串：核一个 0 字节
            if (!n) {
                char z = 1;
                if (!mem->read(mem, a, &z, 1) || z != 0) {
                    if (why && cap) snprintf(why, cap, "空字符串站点 %s 首字节不是 0", st->name);
                    return 1;
                }
                continue;
            }
            if (!mem->read(mem, a, buf, n)) {
                if (why && cap) snprintf(why, cap, "字符串站点 %s（%#llx）不可读", st->name, (unsigned long long)st->off);
                return 1;
            }
            if (memcmp(buf, st->str, n) != 0) {
                if (why && cap) snprintf(why, cap, "字符串站点 %s 内容不符", st->name);
                return 1;
            }
        } else if (st->kind == 4) {
            uint32_t v = 0;
            if (!mem->read(mem, a, &v, sizeof v)) {
                if (why && cap) snprintf(why, cap, "状态站点 %s（%#llx）不可读", st->name, (unsigned long long)st->off);
                return 1;
            }
        }
    }
    return 0;
}

// 1.9.0 NPC::更新 AS 输入（astree.inc A_NPC_AS_INPUTS），x0 是 actor。
// 在同一独占代码页内先调用原函数，再用通用 ABI 保存原返回现场并回调插件。
#define NPC_INPUTS_OFF 0x585a3cull
static bool build_npc_inputs(const s2a_mod_mem *mem, uint64_t dst, size_t cap, uint32_t *branch) {
    struct npc_bridge {
        uint32_t call[4], post[S2A_MOD_ABI_WORDS], done[3];
    } *b = (void *)(uintptr_t)dst;
    uint64_t entry = mem->main_base + NPC_INPUTS_OFF;
    uint32_t orig, back;
    if (cap < sizeof *b || mem->text_size < NPC_INPUTS_OFF + 8 ||
        !mem->read(mem, entry, &orig, sizeof orig) || orig != 0xd10143ffu ||
        !s2a_mod_abi_branch(entry, dst, branch) ||
        !s2a_mod_abi_branch((uintptr_t)&b->call[2], entry + 4, &back)) return false;
    s2a_mod_abi_blob post;
    // 原函数返回后把 x1 另存一层，ldr x1,[sp,#16] 取回 actor，x0 由 ABI 保护。
    if (!s2a_mod_abi_build(0xf9400be1u, g_generation, (uintptr_t)&npc_inputs_updated,
                           (uintptr_t)b->done, S2A_MOD_ABI_DEFAULT, &post)) return false;
    b->call[0] = 0xa9bf7be0u;        // stp x0,x30,[sp,#-16]!
    b->call[1] = orig;               // sub sp,sp,#80
    b->call[2] = back | 0x80000000u; // bl entry+4
    b->call[3] = 0xf81f0fe1u;        // str x1,[sp,#-16]!
    memcpy(b->post, post.w, post.n * sizeof(uint32_t));
    b->done[0] = 0xf84107e1u;        // ldr x1,[sp],#16
    b->done[1] = 0xa8c17bffu;        // ldp xzr,x30,[sp],#16
    b->done[2] = 0xd65f03c0u;        // ret
    s2a_mod_abi_flush(b, sizeof *b);
    return true;
}

static int install_frame(const s2a_mod_mem *mem, char *why, size_t cap) {
    s2a_coop_config_reset();
    // 只对 BOTW 1.9.0 与「有联机配置」的局装跳板：环境变量 / coop.ini 任一存在
    char docs[1200], csrc[1200];
    docs[0] = 0;
    // 会话配置（S2A_COOP_CONFIG，pack/jobs/build.py 每局写在本局世界根）旁边找：宿主把那一边的世界根作为 S2A_DOCS 交进来，
    //   没有就退回全局 docs 根（老的 coop.ini）。
    if (s2a_docs_path(docs, sizeof docs, "coop.ini") >= (int)sizeof docs) docs[0] = 0;
    s2a_coop_config boot_cfg;
    if (!s2a_coop_config_get(docs, &boot_cfg, csrc, sizeof csrc)) {
        if (why && cap) snprintf(why, cap, "未配置联机（不装跳板）");
        return 1;
    }
    // 旧包模块段只有 56 MiB。主程序之后的固定 64/65 MiB 已属尾部分配器，
    // 只能使用装载器在模块段首交付的两页，不能根据 PROT_NONE 判断所有权。
    const uint64_t page = 0x4000;
    uint64_t main = mem->main_base, tramp = mem->workspace, vfr = main + BOTW_VFR_OFF;
    uint32_t branch;
    if (!tramp || (tramp & (page - 1)) || mem->workspace_size < 2 * page ||
        !mem->in_window(mem, tramp, 2 * page) || tramp + 2 * page > main ||
        mem->text_size < BOTW_VFR_OFF + 4 || mem->text_size > mem->main_size ||
        !mem->in_window(mem, main, mem->text_size) || !mem->write ||
        !s2a_mod_abi_branch(vfr, tramp, &branch)) {
        snprintf(why, cap, "宿主未提供可达的独占跳板和参数页");
        return 1;
    }
    uint32_t now;
    if (!mem->read(mem, vfr, &now, sizeof now) || now != BOTW_VFR_ORIG) {
        snprintf(why, cap, "联机入口已被其他补丁改写");
        return 1;
    }
    void *m = (void *)(uintptr_t)tramp;
    s2a_mod_abi_blob tb;
    if (!++g_generation) ++g_generation;
    uint32_t npc_branch;
    bool npc = build_npc_inputs(mem, tramp + sizeof tb.w, page - sizeof tb.w, &npc_branch);
    if (!s2a_mod_abi_build(now, g_generation, (uintptr_t)&guest_frame, vfr + 4,
                           S2A_MOD_ABI_DEFAULT, &tb) ||
        !s2a_mod_abi_write(&tb, m, page) || mprotect(m, page, PROT_READ | PROT_EXEC)) {
        snprintf(why, cap, "生成联机跳板或设置执行权限失败（errno=%d）", errno);
        return 1;
    }
    if (!mem->write(mem, vfr, &branch, sizeof branch)) {
        snprintf(why, cap, "联机入口写入失败");
        return 1;
    }
    s2a_mod_abi_flush((void *)(uintptr_t)vfr, sizeof branch);
    uint64_t inputs = main + NPC_INPUTS_OFF;
    if (npc && mem->write(mem, inputs, &npc_branch, sizeof npc_branch))
        s2a_mod_abi_flush((void *)(uintptr_t)inputs, sizeof npc_branch);
    else
        LOG("coop：NPC 输入入口核对或写入失败，保留原路径，移动持握仅在帧回调写入");
    g_wb = mem->win_base;
    g_ws = mem->win_size;
    g_ctx = (coop_ctx){.main = main};
    g_features_ready = 0;
    g_p2_mem = tramp + page;
    map_find_pane = (fn3_t)(main + A_MAP_PANE);
    buddy_warp_event = (fn3_t)(main + A_WARP_EVENT);
    avatar_reset_retries();
    g_tramp_live = 0;
    // 注册目标游戏的动画表情表 / 武器名表 / 掉落名前缀（通用层不含这些专用名）
    s2a_coop_face_set_table(BOTW_FACE_AS, (int)(sizeof BOTW_FACE_AS / sizeof BOTW_FACE_AS[0]));
    s2a_coop_pvp_set_weapon_policy(&g_botw_weapon_policy);
    s2a_coop_obj_events_set_drop_name_validator(botw_drop_name_ok);
    s2a_coop_worldev_set_name_validators(botw_gone_flag_ok, botw_weapon_name_ok);
    s2a_coop_inv_set_dish_name_validator(botw_dish_name_ok);
    s2a_coop_species_set_tables(BOTW_WILD_NAMES, BOTW_WILD_N, BOTW_FAUNA_NAMES, BOTW_FAUNA_N);
    s2a_coop_anim_set_policy(&g_botw_anim_policy);
    botw_duel_open(&boot_cfg);
    s2a_coop_net_prepare();   // join-code 派生（1<<20 轮）放游戏线程之外做
    g_active = g_generation;
    LOG("coop P0′：跳板 %#llx（VFR %#llx，main %#llx，窗口 %#llx；main−窗口=%#llx）",
        (unsigned long long)tramp, (unsigned long long)vfr, (unsigned long long)main,
        (unsigned long long)g_wb, (unsigned long long)(main - g_wb));
    return 0;
}

static int botw_install(const s2a_mod_mem *mem, char *why, size_t cap) {
    pthread_mutex_lock(&g_frame_lock);
    int rc = 1;
    if (g_active || g_closing) snprintf(why, cap, "上一局联机仍在运行");
    else rc = install_frame(mem, why, cap);
    pthread_mutex_unlock(&g_frame_lock);
    return rc;
}

// 映像可能已经失效，只丢弃引用。不能在卸载线程调用游戏的删除函数或写回上一帧的命中状态。
static void forget_world(void) {
    buddy_reset();
    map_find_pane = NULL;
    buddy_warp_event = NULL;
    memset(g_bow, 0, sizeof g_bow);
    g_bow_used = 0;
    g_grip = (grip_input){0};
    g_body_pose = (pose_identity){0};
    g_ctx = (coop_ctx){0};
    g_main_cache = g_wb = g_ws = 0;
    g_frames = g_tramp_live = g_last_rx_frame = 0;
    g_area_hash = g_p2_area = 0;
    g_area_txt[0] = 0;
    g_warp_left = g_seek_addr = g_seek_state = g_leave.on = 0;
    g_p2_mem = g_p2_actor = g_champ_actor = g_hit_restore_r = 0;
    g_p2_state = g_p2_frame = g_p2_anim_done = g_p2_as_check = 0;
    g_pose_started = false;
    g_upper_saved = g_lower_saved = 0;
    g_anim_n = g_anim_idx = g_avatar_show = g_hit_restore_frames = 0;
    g_outfit_key[0] = 0;
    memset(g_gear_pup, 0, sizeof g_gear_pup);
    memset(g_armor_pup, 0, sizeof g_armor_pup);
    memset(g_held_pup, 0, sizeof g_held_pup);
    memset(g_champ_on, 0, sizeof g_champ_on);
    memset(&g_pvp_rec, 0, sizeof g_pvp_rec);
    memset(g_arrows, 0, sizeof g_arrows);
    memset(g_shots, 0, sizeof g_shots);
    memset(g_throws, 0, sizeof g_throws);
    memset(g_bombs, 0, sizeof g_bombs);
    memset(g_afly, 0, sizeof g_afly);
    g_arrow_done_n = g_shot_done_n = g_throw_done_n = 0;
    g_local_track = (s2a_coop_track){0};
    g_anim_seq = (s2a_coop_anim_seq){0};
    g_equip = (s2a_coop_equip){0};
    if (g_equip_page) munmap((void *)(uintptr_t)g_equip_page, 0x1000);
    g_equip_page = 0;
    g_enemy_n = g_obj_n = g_fire_n = g_swh_n = g_swp_n = g_gate_n = g_tr_n = 0;
    g_enemy_area = g_obj_area = g_fire_area = g_swh_area = g_swp_area = g_gate_area = g_tr_area = 0;
    g_enemy_scan_ns = g_obj_scan_ns = g_elem_pa = 0;
    g_fire_pend_n = g_swh_pend_n = g_swp_pend_n = g_gate_pend_on = g_tr_pend_n = g_th_pend_n = 0;
    g_ev_apply_ready = g_pings_ready = 0;
    memset(&g_w_sender, 0, sizeof g_w_sender);
    memset(g_story_req, 0, sizeof g_story_req);
    memset(&g_chest, 0, sizeof g_chest);
    g_chest_rx.until_ns = 0;
    drop_reset();
    g_players_max = 1;
}

static void botw_uninstall(void) {
    pthread_mutex_lock(&g_frame_lock);
    if (!g_active) {
        pthread_mutex_unlock(&g_frame_lock);
        return;
    }
    g_closing = 1;
    g_active = 0;
    while (g_in_frame) pthread_cond_wait(&g_frame_idle, &g_frame_lock);
    if (g_duel_on) {
        s2a_coop_duel_entry_close(&g_duel);
        g_duel_on = 0;
    }
    coop_hud_publish(&(coop_hud){0});
    s2a_coop_net_stop();
    s2a_coop_config_reset();
    g_features_ready = 0;
    g_features = (s2a_coop_config){0};
    forget_world();
    g_closing = 0;
    pthread_mutex_unlock(&g_frame_lock);
}

static void botw_frame(uint64_t frame_no) { (void)frame_no; }

static uint64_t botw_call3(uint64_t a, uint64_t b, uint64_t c) { return a + b + c; }

const s2a_mod_desc s2a_mod_botw_coop = {
    .api_version = S2A_MOD_API_VERSION,
    .id = "botw.coop",
    .program_id = BOTW_PROGRAM_ID,
    .game_version = BOTW_GAME_VERSION,
    .build_id = BOTW_BUILD_ID,
    .platform = "mac",
    .match = botw_match,
    .sites_verify = botw_sites_verify,
    .install = botw_install,
    .uninstall = botw_uninstall,
    .frame = botw_frame,
    .call3 = botw_call3,
};

// 通用宿主 dlsym 入口名（模块描述符）。
const s2a_mod_desc *s2a_mod_module_desc(void) { return &s2a_mod_botw_coop; }

#endif
