// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// 旷野之息 co-op 的线协议（SavageWind-Coop 兼容，协议 129）：纯编解码，不含 socket / 线程 / 游戏内存。
//   与参考实现（SavageWind-Coop / BOTWRecompAndroid，MIT）的 CoopPacket 同布局：
//     magic "SWCO" @0、version=129 @4、flags @5、anim @6、seq @8、pos[3] @12、yaw @24、speed @28、
//     area @32、anim_seq @36、anim_upper_seq @37、anim_upper @38、session @40、echo @48、
//     origin @1424、your_id @1425、role @1426、players @1427、cookie @1432、SipHash tag @1464。
//   challenge（"SWCV"，24 字节，cookie @16）与事件包共用 magic，靠长度区分；tag 用 join-code 派生的 key。
#ifndef S2A_COOP_PROTO_H
#define S2A_COOP_PROTO_H

#include <stddef.h>
#include <stdint.h>

#define S2A_COOP_VERSION 129u
#define S2A_COOP_STATE_SIZE 1464u   // 线包正文（不含 8 字节 tag）
#define S2A_COOP_TAG_SIZE 8u
#define S2A_COOP_CHALLENGE_SIZE 24u
#define S2A_COOP_STATE_MIN 1440u    // 读 origin / your_id / cookie 至少要到的正文长度
#define S2A_COOP_MAGIC_STATE 0x4f435753u   // "SWCO"
#define S2A_COOP_MAGIC_EVENT 0x56435753u   // "SWCV"（challenge 同为该 magic，长度 24）
#define S2A_COOP_MAGIC_NAME 0x4e435753u    // "SWCN"
#define S2A_COOP_MAX_PLAYERS 8u
#define S2A_COOP_NAME_LEN 24u
#define S2A_COOP_NAME_ENTRY 28u
#define S2A_COOP_NAME_SIZE (48u + S2A_COOP_NAME_ENTRY * S2A_COOP_MAX_PLAYERS)   // 272
#define S2A_COOP_GEAR_COUNT 6u
#define S2A_COOP_ARMOR_SLOTS 3u
// E2 染色：每个 32 字节护甲槽的第 30 字节存「真实染色值 + 1」（1..16），0 = 未知；
// 名字必须短于 30 字节（留出终止符与染色字节），否则该字节必须为 0（参考 COOP_ARMOR_STAIN）。
#define S2A_COOP_ARMOR_STAIN 30
// 读一个护甲槽的染色值：-1 = 未知（旧构建 / 名字太长 / 值越界），0..15 = 染色编号。
int s2a_coop_armor_dye(const char entry[32]);
// 写染色值：dye 0..15 且名字短于 30 时写入（存 dye+1）返回 1；否则把该字节清零并返回 0。
int s2a_coop_armor_set_dye(char entry[32], int dye);
// 接收侧清理：名字太长或值越界时把第 30 字节清零，返回 1 = 做过清理。
int s2a_coop_armor_stain_mask(char entry[32]);
#define S2A_COOP_HELD_ITEMS 5u

typedef struct {
    char name[32];
    uint8_t bone;
    float rel[12];   // 3×4 相对骨骼矩阵
} s2a_coop_gear;

typedef struct {
    char name[24];     // 手上的物品 actor 名（Item_Fruit_A 等）；"" = 空
    float pos[3];      // 相对 CarryBox 的位置（米）
    int16_t rot[4];    // 相对 CarryBox 的四元数 x y z w × 32767；全 0 = 无旋转
} s2a_coop_held;

typedef struct {
    uint64_t k0, k1;
} s2a_coop_key;

typedef struct {
    uint32_t seq;
    uint32_t flags;      // COOP_FLAG_*（参考 out[5]）：bit0 = IN_WORLD
    float pos[3];
    float yaw, speed;
    uint32_t area;
    uint16_t anim;             // 偏移 6：COOP_ANIM_*（枚举表由 A2 定义）
    uint8_t anim_seq;          // 偏移 36：动作实例计数
    uint8_t anim_upper_seq;    // 偏移 37：上身动作实例计数
    uint16_t anim_upper;       // 偏移 38：COOP_ANIM_UPPER_*
    uint64_t session, echo, cookie;
    uint32_t origin, your_id, role, players;
    uint8_t weather, moon_day, bloodmoon;   // 偏移 1428 / 1429 / 1430（房主世界时间与天气，W4）
    int8_t aim_pitch, aim_yaw;   // (45) 上半身瞄准：pitch −90..90，yaw 相对躯干 −127..127
    uint8_t aim_flags;           // COOP_AIM_*：0 = 没在瞄准
    char weapon[32];                              // 偏移 56：手持近战武器 actor 名
    s2a_coop_gear gear[S2A_COOP_GEAR_COUNT];      // 偏移 88：武器/盾/弓/伞/持物/希卡石
    char armor[S2A_COOP_ARMOR_SLOTS][32];         // 偏移 592：头/上身/下身护甲名
    uint8_t face;                                 // 偏移 688：表情 AS 索引（0 = 无）
    s2a_coop_held held[S2A_COOP_HELD_ITEMS];      // 偏移 1120：举在手上的物品（gear[4]=CarryBox 时有效）
} s2a_coop_state;

typedef struct {
    char weapon[32];
    s2a_coop_gear gear[S2A_COOP_GEAR_COUNT];
    char armor[S2A_COOP_ARMOR_SLOTS][32];
    s2a_coop_held held[S2A_COOP_HELD_ITEMS];
} s2a_coop_equip;

typedef struct {
    uint8_t pid, tint;
    uint16_t ping_ms;
    char name[S2A_COOP_NAME_LEN];
} s2a_coop_name_entry;

typedef struct {
    uint8_t count, respawn, share_opts;
    uint64_t session, echo, t_ns, echo_t_ns;
    uint32_t echo_hold_us;
    uint16_t enemy_hp, revive;
    s2a_coop_name_entry e[S2A_COOP_MAX_PLAYERS];
} s2a_coop_name;

typedef enum {
    S2A_COOP_KIND_NONE = 0,
    S2A_COOP_KIND_STATE = 1,
    S2A_COOP_KIND_CHALLENGE = 2,
    S2A_COOP_KIND_NAME = 3,
} s2a_coop_kind;

typedef struct {
    s2a_coop_kind kind;
    s2a_coop_state state;   // kind == S2A_COOP_KIND_STATE
    uint64_t cookie, challenge_session;   // CHALLENGE 回显访客本次会话
    s2a_coop_name name;     // kind == S2A_COOP_KIND_NAME
} s2a_coop_packet;

// SipHash-2-4；单测用公开向量核（key 000102…0f，消息 00 01 … (n-1)）
uint64_t s2a_coop_siphash24(uint64_t k0, uint64_t k1, const void *in, size_t len);

// join code → key：去首尾空白、A-Z 转小写后按协议 100 的拉伸做 1<<20 轮（与参考实现一致；每次起局一次）
void s2a_coop_key_from_code(s2a_coop_key *key, const char *code);

// 写一条 state 包（正文 + tag）到 out；返回总字节数（S2A_COOP_STATE_SIZE + TAG）。out 至少 1472 字节。
size_t s2a_coop_build_state(const s2a_coop_key *key, const s2a_coop_state *state, uint8_t *out);

// 写一条名册包（SWCN，272 B + tag）。out 至少 280 字节；count 超过 8 按 8 写。
size_t s2a_coop_build_name(const s2a_coop_key *key, const s2a_coop_name *name, uint8_t *out);

// 校验 tag 并解析一条包；校验不过 / 长度不够 / 版本不符返回 NONE。out 可为 NULL（只判类型）。
s2a_coop_kind s2a_coop_parse(const s2a_coop_key *key, const uint8_t *packet, size_t len, s2a_coop_packet *out);

// 只核 tag（包尾 8 字节 = SipHash(key, 前面全部字节)）
int s2a_coop_tag_check(const s2a_coop_key *key, const uint8_t *packet, size_t len);

#endif
