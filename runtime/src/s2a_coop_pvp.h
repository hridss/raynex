// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// 友伤 F2 近战几何（只记录 / 离线判定；参考 SavageWind-Coop runtime/coop/pvp.inc pvp_melee / pvp_guarded）：
//   - 攻击动作：COOP_ANIM_CUT1..CUT_SPIN 与跳劈 / 下落攻击；
//   - 刀段：Weapon_R 骨骼矩阵 × 武器相对矩阵，沿局部 Y 轴延伸到武器 reach；
//   - 受击胶囊：足点上方 0.25..1.50 m，半径 0.45 m；
//   - 上一帧到当前帧刀段按 t=1/4、2/4、3/4、1 采样取最短线段距离，<=0.45 m 接触；
//   - 盾牌格挡：Guard / AttentionUpper（排除 GuardBreak）且攻击者在正面（水平单位方向·前向 > 0.26）；
//   - 同一动作实例（anim_seq）最多结算一次；场景代次变化 / 矩阵不可逆 / 换武器 / 非有限值清掉旧刀轨。
#ifndef S2A_COOP_PVP_H
#define S2A_COOP_PVP_H

#include <stdint.h>

#define S2A_COOP_PVP_BODY_R 0.45f
#define S2A_COOP_PVP_BODY_LO 0.25f
#define S2A_COOP_PVP_BODY_HI 1.50f
#define S2A_COOP_PVP_RANGE 5.0f
#define S2A_COOP_PVP_DMG_MAX 8

typedef struct {
    // 远端替身状态
    uint64_t now_ns;
    uint32_t load_gen;          // 场景 / 加载代次
    int pose_ok;                // 替身存活且已更新至少 6 帧、状态年龄 < 0.5 s
    int anim;                   // 分类动作（COOP_ANIM_*）
    uint8_t anim_seq;           // 动作实例计数
    const char *weapon_name;    // 对端 gear[WEAPON].name
    int weapon_bone;            // 对端 gear[WEAPON].bone（1 = Weapon_R）
    float actor_mtx[12];        // 当前角色世界矩阵
    float prev_actor_mtx[12];   // 上一帧角色矩阵（have_prev_actor 有效时）
    int have_prev_actor;
    float weapon_bone_mtx[12];  // Weapon_R 骨骼当前世界矩阵
    float gear_rel[12];         // 武器相对骨骼矩阵
    float attacker_pos[3];      // 替身位置（快速距离剔除）
    // 受击者（本机玩家）
    float victim_pos[3];        // 足点位置
    int victim_ok;              // 在世界内、存活、无过场、不在不可受击 AS
    int victim_guarding;        // Guard / AttentionUpper 且不是 GuardBreak
    float victim_mtx[12];       // 本机角色矩阵（前向 = z 列）
} s2a_coop_pvp_sample;

typedef struct {
    uint32_t load_gen;
    uint8_t seq_cur, seq_done;
    int have_prev, hits;
    uint8_t last_anim, last_bone;
    char last_weapon[32];
    float base_prev[3], tip_prev[3];
    float last_best;           // 最近一次攻击采样的刀段到受击胶囊距离（诊断）
    float last_base[3], last_tip[3];   // 最近一次采样的刀根 / 刀尖世界坐标（诊断）
    uint64_t start_ns;
} s2a_coop_pvp_rx;

void s2a_coop_pvp_reset(s2a_coop_pvp_rx *p, uint32_t load_gen);
int s2a_coop_pvp_attack_anim(int anim);
float s2a_coop_pvp_weapon_reach(const char *weapon_name);
float s2a_coop_pvp_seg_seg(const float p0[3], const float p1[3], const float q0[3], const float q1[3]);
int s2a_coop_pvp_guarding(const char *as_all);
int s2a_coop_pvp_guard_blocks(int guarding, const float victim_mtx[12], const float attacker_pos[3], const float victim_pos[3]);

// 喂一帧采样：0 = 无接触/忽略，1 = 接触（命中），2 = 接触但被盾格挡。
int s2a_coop_pvp_feed(s2a_coop_pvp_rx *p, const s2a_coop_pvp_sample *s);

// F1 房规：CoopNamePacket.revive 高字节（COOP_HOST_OPT2_*）。未收到房主选项（KNOWN 位为 0）时按参考行为按友伤开处理。
#define S2A_COOP_HOST_OPT2_KNOWN 0x01u
#define S2A_COOP_HOST_OPT2_STORY_OFF 0x02u
#define S2A_COOP_HOST_OPT2_PVP_OFF 0x04u
#define S2A_COOP_HOST_OPT2_LIVEWORLD 0x40u
#define S2A_COOP_HOST_OPT2_LWHITS_OFF 0x80u
// 由房主本机配置推导 revive 高字节：KNOWN 位恒置 1，其余位按「关闭才置位」的极性（参考 send_names）。
uint8_t s2a_coop_pvp_host_opts(int pvp, int story, int liveworld, int lwhits);

// F1 房规：CoopNamePacket.share_opts（位定义与参考 coop_net.h 一致）。KNOWN 为 0 表示房主没声明。
#define S2A_COOP_SHARE_OPT_KNOWN 1u
#define S2A_COOP_SHARE_OPT_PROG 2u
#define S2A_COOP_SHARE_OPT_INV 4u
#define S2A_COOP_SHARE_OPT_VRANGE_SHIFT 3u   // 3–4 位是语音距离（0..3），5 位是休息模式，跟卢比无关
#define S2A_COOP_SHARE_OPT_RUPEES 0x40u      // 参考 coop_net.c:952：卢比是 0x40，0x08 属于语音距离
#define S2A_COOP_SHARE_OPT_HOSTSAVE 0x80u
// 由房主本机配置推导 share_opts：KNOWN 位恒置 1，其余项为开才置位。
uint8_t s2a_coop_pvp_host_share_opts(int prog, int inv, int rupees, int hostsave);
typedef struct {
    int known, damage_on, story_off, liveworld, lwhits_on;
} s2a_coop_host_rules;
s2a_coop_host_rules s2a_coop_pvp_host_rules(uint8_t revive_hi);

// F3：友伤请求（四分之一心）。非致命：max(0, min(武器威力, PVP_DMG_MAX, 生命-1))。
int s2a_coop_pvp_friendly_damage(int power, int life);

// 武器威力表（overlay 的 coop_weapon_power.txt：每行「<武器名> <威力>」；没加载到 / 没列出的走 Mod 注册策略或缺省 5）。
typedef struct {
    float (*reach)(const char *weapon_name);   // 可选；NULL 或返回 <=0 → 1.05
    int (*power)(const char *weapon_name);     // 可选（威力表未命中时）；NULL 或返回 <=0 → 5
    int (*big)(const char *weapon_name);       // 可选；1 = 重武器（双手剑等）
    int (*skip_melee)(const char *weapon_name); // 可选；1 = 该武器不参与近战判定（如只走风力逻辑的道具）
} s2a_coop_weapon_policy;
void s2a_coop_pvp_set_weapon_policy(const s2a_coop_weapon_policy *p);

int s2a_coop_pvp_load_power_table(const char *path);
int s2a_coop_pvp_weapon_power(const char *weapon_name);

// 重攻击（大反应 / 0x15 / 0x10）：旋转、终结、跳劈/下落终结或双手剑。
int s2a_coop_pvp_big_hit(int anim, const char *weapon_name);

typedef struct {
    int level;         // 1 = DamageM，2 = DamageL
    int damage;        // 四分之一心（已钳制）
    int power_field;   // 受击对象 +0x48：max(damage, 1)
    int kind;          // +0x54：0x11 轻 / 0x15 重
    int flags;         // +0x8c：0x14 轻 / 0x10 重
    int aimed;         // +0x5c：有方向 7，否则 2
} s2a_coop_pvp_hit;
s2a_coop_pvp_hit s2a_coop_pvp_hit_fields(int power, int life, int big, int have_dir);

// F4：AreAFX 事件（COOP_EV_AREAFX 的 32 字节载荷；参考 CoopAreaFx）
enum { S2A_COOP_AREAFX_ARROW = 1, S2A_COOP_AREAFX_BOMB = 2, S2A_COOP_AREAFX_THROW = 3,
       S2A_COOP_AREAFX_FOE_ARROW = 4, S2A_COOP_AREAFX_FOE_SHOT = 5 };
enum { S2A_COOP_ARROW_NORMAL, S2A_COOP_ARROW_BOMB, S2A_COOP_ARROW_ANCIENT, S2A_COOP_ARROW_FIRE,
       S2A_COOP_ARROW_ICE, S2A_COOP_ARROW_SHOCK, S2A_COOP_ARROW_TYPES };
typedef struct {
    uint8_t kind, flags;
    int16_t damage;
    float pos[3], dir[3], radius;
} s2a_coop_area_fx;
int s2a_coop_areafx_ok(const s2a_coop_area_fx *e);
// 箭矢命中判定（参考 arrows.inc arrows_ev）：
//   same_area 同区域；victim_ok 本机可受击；guarded/ victim_mtx 本机举盾与朝向；me 本机足点。
//   返回 0 忽略、1 命中、2 被盾格挡（-1 表示参数/距离不满足）。
int s2a_coop_pvp_arrow_hit(const s2a_coop_area_fx *e, int same_area, int victim_ok, int guarded,
                           const float victim_mtx[12], const float me[3]);
// 箭矢请求伤害（四分之一心）：友伤上限 8；炸弹箭至少 1 颗心（4）；敌箭不钳到 8。
typedef struct { int damage, level, kind, flags; } s2a_coop_pvp_arrow_dmg;
s2a_coop_pvp_arrow_dmg s2a_coop_pvp_arrow_damage(const s2a_coop_area_fx *e);

// F4 元素箭原生状态（参考 elemarrow.inc）：火箭→燃烧、冰箭→冻结、电箭→感电。
// 游戏内原生状态写入需要 BOTW 1.9.0 的 A_ELEMARROW_START / A_ELEMARROW_DAMAGE HLE override（本仓库尚未接）；
// 这里先实现与参考一致的离线状态与友伤预算：同一状态只启用一次，燃烧/感电/冻结的友好伤害共享 8 点预算，
// 每跳只允许 max(0, min(请求, 剩余预算, 生命-1))；敌人来源（foe）不套友伤预算。
enum { S2A_COOP_PVP_ELEM_BURN = 0, S2A_COOP_PVP_ELEM_FREEZE, S2A_COOP_PVP_ELEM_SHOCK, S2A_COOP_PVP_ELEM_COUNT };
#define S2A_COOP_PVP_ELEM_FIRE_FLAG 1u
#define S2A_COOP_PVP_ELEM_ICE_FLAG 2u
#define S2A_COOP_PVP_ELEM_SHOCK_FLAG 4u
// 线格式 state.flags 位（与参考 coop_net.h 一致）：
#define S2A_COOP_FLAG_IN_WORLD 1u
#define S2A_COOP_FLAG_LINK_FIRE 16u
#define S2A_COOP_FLAG_LINK_ICE 32u
#define S2A_COOP_FLAG_LINK_SHOCK 64u
#define S2A_COOP_FLAG_LINK_ELEM (S2A_COOP_FLAG_LINK_FIRE | S2A_COOP_FLAG_LINK_ICE | S2A_COOP_FLAG_LINK_SHOCK)
typedef struct {
    uint8_t active;     // bit i = 状态 i 进行中
    uint8_t foe;        // bit i = 该状态由敌人来源引起（不套友伤预算）
    int remaining[S2A_COOP_PVP_ELEM_COUNT];   // 友伤预算
} s2a_coop_pvp_elem;
void s2a_coop_pvp_elem_init(s2a_coop_pvp_elem *e);
// 箭种 → 状态（0..2）；非元素箭返回 -1。
int s2a_coop_pvp_elem_of_arrow(int arrow_kind);
// 命中时启动状态：1 新启动，0 已在进行 / 非元素箭。foe=1 表示敌人来源。
int s2a_coop_pvp_elem_start(s2a_coop_pvp_elem *e, int arrow_kind, int foe);
// 原生状态每跳伤害请求：返回允许的伤害（0 = 无状态 / 已结束 / 生命保底）。
int s2a_coop_pvp_elem_tick(s2a_coop_pvp_elem *e, int element, int requested, int life);
// 原生状态结束（冻结解除 / 燃烧熄灭 / 感电结束）。
void s2a_coop_pvp_elem_end(s2a_coop_pvp_elem *e, int element);
// 状态对应的玩家 flag 位（同参考 COOP_FLAG_LINK_FIRE/ICE/SHOCK 的语义；本仓库状态包暂未接）。
uint8_t s2a_coop_pvp_elem_flags(const s2a_coop_pvp_elem *e);
// 状态 → 线格式 state.flags 位（LINK_FIRE/ICE/SHOCK）：0 = 无元素状态。
uint32_t s2a_coop_pvp_elem_wire_flags(const s2a_coop_pvp_elem *e);

// F4 敌弹（AREAFX kind 5，参考 shots.inc shots_ev）：flags 低 4 位 = 种类，0x10 = 击倒。
enum { S2A_COOP_SHOT_ROCK = 0, S2A_COOP_SHOT_FIRE = 1, S2A_COOP_SHOT_ICE = 2, S2A_COOP_SHOT_SHOCK = 3,
       S2A_COOP_SHOT_BOMB = 4, S2A_COOP_SHOT_TYPES = 5 };
#define S2A_COOP_SHOT_CLASS 0x0fu
#define S2A_COOP_SHOT_KNOCK 0x10u

// F4 投掷武器：受击端核同区、身体（足点 +0.9 m）3 m 内、可受击与正面盾；返回 0 忽略 / 1 命中 / 2 格挡。
int s2a_coop_pvp_throw_hit(const s2a_coop_area_fx *e, int same_area, int victim_ok, int guarded,
                           const float victim_mtx[12], const float me[3]);

// F4 爆炸：身体（足点 +0.9 m）在半径内时返回按距离衰减后的伤害（round(base × (1 − 0.5 d/r))）；
// 越界 / 跨区 / 不可受击 / 非 BOMB 返回 -1。友伤上限与生命保底由调用方钳制。
#define S2A_COOP_PVP_BOMB_RADIUS 4.5f
int s2a_coop_pvp_bomb_damage(const s2a_coop_area_fx *e, int same_area, int victim_ok, const float me[3]);

// F4 呀哈哈扇子风：对端 yaw 前方 8 m、宽 2 m 起（每米外扩 0.15 m）、高差 3 m 内的锥形；返回 1 命中并给出 along/side。
int s2a_coop_pvp_wind_reach(const float attacker_pos[3], float attacker_yaw_deg, const float me[3],
                            float *along, float *side);

// F4 投掷发射端：武器 actor 速度与对端替身受击胶囊的最短距离（扫掠线段 prev→cur），<=1.2 m 判定命中。
#define S2A_COOP_PVP_THROW_BODY_R 1.2f
float s2a_coop_pvp_throw_dist(const float prev[3], const float cur[3], const float avatar_pos[3]);

// F4：AreAFX 事件编号（载荷 s2a_coop_area_fx）；房主中继时把来源访客编号写进类型高字节。
#define S2A_COOP_EV_AREAFX 9

// F4 / 协议 74：箭矢飞行可视化事件（COOP_EV_ARROW_FLY，20 字节头 + 20？总 40 字节；参考 CoopArrowFly）。
// SHOT：箭离开弓时发起始位置/速度/重力/箭种；STOP：箭停下/命中/消失时发同 id 位置。
#define S2A_COOP_EV_ARROW_FLY 22
enum { S2A_COOP_ARROW_FLY_SHOT = 1, S2A_COOP_ARROW_FLY_STOP = 2 };
typedef struct {
    uint32_t id;       // 发射端箭 PROC_ID（非 0）
    uint32_t area;     // 发射端区域 CRC（非 0）
    uint8_t kind;      // S2A_COOP_ARROW_*
    uint8_t flags;     // SHOT / STOP
    uint8_t pad[2];    // 0
    float pos[3];      // SHOT 起始位置 / STOP 停止位置
    float vel[3];      // SHOT 速度 m/s（模 ≤ 300，> 1）；STOP 全 0
    float gravity;     // SHOT 重力 m/s^2（-50..0）；STOP 0
} s2a_coop_arrow_fly;
int s2a_coop_arrow_fly_ok(const s2a_coop_arrow_fly *e);
// 视觉弹道积分一步（dt 由调用方钳到 ≤ 0.1 s）：pos += vel*dt + 0.5*g*dt²（仅 y），vel.y += g*dt。
void s2a_coop_arrow_fly_step(float pos[3], float vel[3], float gravity, float dt);
// 箭模型矩阵：局部 +Z（箭杆→箭头）沿速度方向。
void s2a_coop_arrow_fly_mtx(float m[12], const float pos[3], const float vel[3]);

#endif
