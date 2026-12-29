// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// F2 近战几何离线确定性样本：胶囊 / 刀段扫掠 / 场景代次 / 盾牌方向 / 实例去重 / 退化输入。
#include "../src/s2a_coop_pvp.h"
#include "../src/s2a_coop_anim.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)
static float tp_reach(const char *n) {
    if (!strcmp(n, "Weapon_Lsword_056")) return 1.3f;
    if (!strncmp(n, "Weapon_Lsword_", 14)) return 1.5f;
    if (!strncmp(n, "Weapon_Spear_", 13)) return 1.9f;
    return 1.05f;
}
static int tp_power(const char *n) {
    if (!strncmp(n, "Weapon_Lsword_", 14)) return 10;
    if (!strncmp(n, "Weapon_Spear_", 13)) return 7;
    return 5;
}
static int tp_big(const char *n) { return !strncmp(n, "Weapon_Lsword_", 14); }
static int tp_skip(const char *n) { return !strcmp(n, "Weapon_Lsword_056"); }
static const s2a_coop_weapon_policy g_tp_policy = {tp_reach, tp_power, tp_big, tp_skip};

static int nearf(float a, float b, float e) { return fabsf(a - b) <= e; }

static void ident(float m[12]) { float i[12] = {1,0,0,0, 0,1,0,0, 0,0,1,0}; memcpy(m, i, sizeof i); }
static void facing_pos_z(float m[12]) { ident(m); }  // 前向 (m[2], m[10]) = (0, 1) → 朝 +z

// 构造一个只有刀根/刀尖位置的采样：Weapon_R 骨骼矩阵沿 y 放刀，gear_rel 平移到刀根
static void blade_sample(s2a_coop_pvp_sample *s, float bx, float by, float bz, float tipx, float tipy, float tipz) {
    memset(s, 0, sizeof *s);
    s->pose_ok = 1; s->load_gen = 1; s->anim = COOP_ANIM_CUT1; s->anim_seq = 1;
    s->weapon_name = "Weapon_Sword_001"; s->weapon_bone = 1;
    ident(s->actor_mtx); ident(s->weapon_bone_mtx); ident(s->gear_rel);
    float vx = tipx - bx, vy = tipy - by, vz = tipz - bz;
    float len = sqrtf(vx * vx + vy * vy + vz * vz);
    if (len > 1e-6f) { vx /= len; vy /= len; vz /= len; } else { vx = 0; vy = 1; vz = 0; }
    // 骨骼矩阵的 y 轴列 (m[1],m[5],m[9]) 指向刀方向；gear_rel 平移到刀根
    s->weapon_bone_mtx[1] = vx; s->weapon_bone_mtx[5] = vy; s->weapon_bone_mtx[9] = vz;
    s->gear_rel[3] = bx; s->gear_rel[7] = by; s->gear_rel[11] = bz;
    s->attacker_pos[0] = 1; s->attacker_pos[1] = 0; s->attacker_pos[2] = 0;
    s->victim_pos[0] = s->victim_pos[1] = s->victim_pos[2] = 0;
    s->victim_ok = 1; s->victim_guarding = 0; facing_pos_z(s->victim_mtx);
    s->now_ns = 1000;
}

int main(void) {
    s2a_coop_pvp_rx rx;
    s2a_coop_pvp_reset(&rx, 1);
    s2a_coop_pvp_sample s;

    // 胶囊位于原点；竖直刀段 y=0.5..1.2、z=0、x=0.44 → 命中，x=0.46 → 落空
    // 注意默认剑 reach=1.05：刀根 y=0.15 → 刀尖 y=1.20
    blade_sample(&s, 0.44f, 0.15f, 0.0f, 0.44f, 1.20f, 0.0f);
    CHECK(s2a_coop_pvp_feed(&rx, &s) == 1, "x=0.44 命中");
    s2a_coop_pvp_reset(&rx, 1);
    blade_sample(&s, 0.46f, 0.15f, 0.0f, 0.46f, 1.20f, 0.0f);
    CHECK(s2a_coop_pvp_feed(&rx, &s) == 0, "x=0.46 落空");
    CHECK(s2a_coop_pvp_seg_seg((float[3]){0.44f,0.5f,0}, (float[3]){0.44f,1.2f,0},
                               (float[3]){0,0.25f,0}, (float[3]){0,1.5f,0}) <= 0.45f, "线段距离 x=0.44 命中");
    CHECK(s2a_coop_pvp_seg_seg((float[3]){0.46f,0.5f,0}, (float[3]){0.46f,1.2f,0},
                               (float[3]){0,0.25f,0}, (float[3]){0,1.5f,0}) > 0.45f, "线段距离 x=0.46 落空");

    // 从 x=-1 扫到 +1：首帧无上一帧不算，第二帧按 t=1/4..1 采样命中
    s2a_coop_pvp_reset(&rx, 1);
    blade_sample(&s, -1.0f, 0.15f, 0.0f, -1.0f, 1.20f, 0.0f);
    s.now_ns = 1000;
    CHECK(s2a_coop_pvp_feed(&rx, &s) == 0, "首帧刀段在 x=-1 不命中");
    blade_sample(&s, 1.0f, 0.15f, 0.0f, 1.0f, 1.20f, 0.0f);
    s.now_ns = 2000;
    CHECK(s2a_coop_pvp_feed(&rx, &s) == 1, "两帧扫掠中间采样命中");
    // 同一 anim_seq 再喂不重复结算
    s.now_ns = 3000;
    CHECK(s2a_coop_pvp_feed(&rx, &s) == 0, "同一动作实例只结算一次");

    // 同样两帧分到不同加载代次 → 落空（跨代清掉上一帧刀轨）
    s2a_coop_pvp_reset(&rx, 1);
    blade_sample(&s, -1.0f, 0.15f, 0.0f, -1.0f, 1.20f, 0.0f);
    CHECK(s2a_coop_pvp_feed(&rx, &s) == 0, "跨代第一帧");
    blade_sample(&s, 1.0f, 0.15f, 0.0f, 1.0f, 1.20f, 0.0f);
    s.load_gen = 2;
    CHECK(s2a_coop_pvp_feed(&rx, &s) == 0 && !rx.have_prev, "换加载代次清掉旧刀轨，不命中");
    // 删掉跨代清理会失败：恢复同代并让同代扫掠命中，确认样本本身有效
    s.load_gen = 1;
    blade_sample(&s, -1.0f, 0.15f, 0.0f, -1.0f, 1.20f, 0.0f);
    s.load_gen = 1; s.anim_seq = 2; s.now_ns = 4500;
    s2a_coop_pvp_feed(&rx, &s);   // 切回代次 1：这一帧只做跨代重置
    blade_sample(&s, -1.0f, 0.15f, 0.0f, -1.0f, 1.20f, 0.0f);
    s.load_gen = 1; s.anim_seq = 2; s.now_ns = 5000;
    s2a_coop_pvp_feed(&rx, &s);
    blade_sample(&s, 1.0f, 0.15f, 0.0f, 1.0f, 1.20f, 0.0f);
    s.load_gen = 1; s.anim_seq = 2; s.now_ns = 6000;
    CHECK(s2a_coop_pvp_feed(&rx, &s) == 1, "同代两帧扫掠命中（正对照）");

    // 端点、零长度、平行、非有限值
    CHECK(nearf(s2a_coop_pvp_seg_seg((float[3]){0,0,0}, (float[3]){0,0,0}, (float[3]){0,0,0}, (float[3]){0,0,0}), 0, 1e-5f), "零长度线段距离 0");
    CHECK(nearf(s2a_coop_pvp_seg_seg((float[3]){0,0,0}, (float[3]){1,0,0}, (float[3]){0,1,0}, (float[3]){1,1,0}), 1, 1e-5f), "平行线段距离 1");
    CHECK(nearf(s2a_coop_pvp_seg_seg((float[3]){-1,0,0}, (float[3]){1,0,0}, (float[3]){0,1,0}, (float[3]){0,1,0}), 1, 1e-5f), "端点到线段距离");
    s2a_coop_pvp_reset(&rx, 1);
    blade_sample(&s, 0.0f, 0.5f, 0.0f, 0.0f, 1.2f, 0.0f);
    s.weapon_bone_mtx[1] = NAN;
    CHECK(s2a_coop_pvp_feed(&rx, &s) == 0 && !rx.have_prev, "非有限矩阵清轨迹并忽略");

    // 不同玩家同序号互不影响（两个状态对象独立）
    s2a_coop_pvp_rx rxA, rxB;
    s2a_coop_pvp_reset(&rxA, 1); s2a_coop_pvp_reset(&rxB, 1);
    blade_sample(&s, 0.0f, 0.5f, 0.0f, 0.0f, 1.2f, 0.0f);
    s.anim_seq = 7;
    CHECK(s2a_coop_pvp_feed(&rxA, &s) == 1 && s2a_coop_pvp_feed(&rxB, &s) == 1, "两个玩家同 anim_seq 各自命中一次");
    s.now_ns = 9000;
    CHECK(s2a_coop_pvp_feed(&rxA, &s) == 0 && s2a_coop_pvp_feed(&rxB, &s) == 0, "各自同实例不重复命中");

    // 盾牌：正面格挡 x=0.5 → 格挡（返回 2），背后 / 侧面不挡，距离 < 0.01 也挡；GuardBreak 不算举盾
    CHECK(s2a_coop_pvp_guarding("1.0=Guard 2.0=Wait") == 1, "Guard 举盾");
    CHECK(s2a_coop_pvp_guarding("1.1=WaitAttentionUpper") == 1, "AttentionUpper 举盾");
    CHECK(s2a_coop_pvp_guarding("1.0=GuardBreak") == 0, "GuardBreak 不算举盾");
    float fm[12];
    facing_pos_z(fm);   // 前向 +z；攻击者在 +z 方向（x=0.44,z=0）… 这里用纯方向测试
    CHECK(s2a_coop_pvp_guard_blocks(1, fm, (float[3]){0,0,2}, (float[3]){0,0,0}) == 1, "正面格挡");
    CHECK(s2a_coop_pvp_guard_blocks(1, fm, (float[3]){0,0,-2}, (float[3]){0,0,0}) == 0, "背后不格挡");
    CHECK(s2a_coop_pvp_guard_blocks(1, fm, (float[3]){2,0,0}, (float[3]){0,0,0}) == 0, "侧面不格挡");
    CHECK(s2a_coop_pvp_guard_blocks(1, fm, (float[3]){0,0,0.005f}, (float[3]){0,0,0}) == 1, "水平距离 <0.01 按格挡");
    s2a_coop_pvp_reset(&rx, 1);
    blade_sample(&s, 0.0f, 0.5f, 0.0f, 0.0f, 1.2f, 0.0f);
    s.anim_seq = 3; s.victim_guarding = 1; s.attacker_pos[0] = 0; s.attacker_pos[1] = 0; s.attacker_pos[2] = 2; s.victim_pos[2] = 0;
    // 攻击者在 +z 方向；但刀在原点 → 几何接触，正面格挡
    CHECK(s2a_coop_pvp_feed(&rx, &s) == 2, "接触 + 正面举盾 → 格挡");
    s.now_ns = 11000;
    CHECK(s2a_coop_pvp_feed(&rx, &s) == 0, "格挡也消耗动作实例");

    // 武器长度 / 攻击动作
    CHECK(nearf(s2a_coop_pvp_weapon_reach("Weapon_Lsword_001"), 1.05f, 1e-6f), "未注册武器策略时缺省 1.05");
    s2a_coop_pvp_set_weapon_policy(&g_tp_policy);
    CHECK(nearf(s2a_coop_pvp_weapon_reach("Weapon_Sword_001"), 1.05f, 1e-6f), "单手剑 1.05");
    CHECK(nearf(s2a_coop_pvp_weapon_reach("Weapon_Lsword_001"), 1.5f, 1e-6f), "双手剑 1.5");
    CHECK(nearf(s2a_coop_pvp_weapon_reach("Weapon_Spear_001"), 1.9f, 1e-6f), "枪 1.9");
    CHECK(s2a_coop_pvp_attack_anim(COOP_ANIM_CUT1) && s2a_coop_pvp_attack_anim(COOP_ANIM_CUT_SPIN) &&
          s2a_coop_pvp_attack_anim(COOP_ANIM_CUT_JUMP_LAND) && !s2a_coop_pvp_attack_anim(COOP_ANIM_RUN), "攻击动作分类");
    // 距离 > 5 m 不计算并清历史
    s2a_coop_pvp_reset(&rx, 1);
    blade_sample(&s, 0.0f, 0.5f, 0.0f, 0.0f, 1.2f, 0.0f);
    s.anim_seq = 4; s.attacker_pos[0] = 6;
    CHECK(s2a_coop_pvp_feed(&rx, &s) == 0 && !rx.have_prev, "距离 >5 m 忽略");
    // 不可受击：接触但保留未结算（victim_ok=0），下一帧仍然可以命中
    s2a_coop_pvp_reset(&rx, 1);
    blade_sample(&s, 0.0f, 0.5f, 0.0f, 0.0f, 1.2f, 0.0f);
    s.anim_seq = 5; s.victim_ok = 0;
    CHECK(s2a_coop_pvp_feed(&rx, &s) == 0 && rx.seq_done != 5, "接触但不可受击不消耗实例");
    s.now_ns = 12000; s.victim_ok = 1;
    CHECK(s2a_coop_pvp_feed(&rx, &s) == 1, "恢复可受击后同一实例命中");

    // 武器挂在 Arm_2_R（骨骼 7，双手剑 / 长枪持握）也参与判定
    s2a_coop_pvp_reset(&rx, 1);
    blade_sample(&s, 0.0f, 0.5f, 0.0f, 0.0f, 1.2f, 0.0f);
    s.anim_seq = 8; s.weapon_bone = 7; s.weapon_name = "Weapon_Lsword_001";
    CHECK(s2a_coop_pvp_feed(&rx, &s) == 1, "骨骼 7（Arm_2_R）也参与近战判定");

    // 换武器清上一帧刀轨
    s2a_coop_pvp_reset(&rx, 1);
    blade_sample(&s, -1.0f, 0.15f, 0.0f, -1.0f, 1.20f, 0.0f);
    s.anim_seq = 6;
    s2a_coop_pvp_feed(&rx, &s);
    blade_sample(&s, 1.0f, 0.15f, 0.0f, 1.0f, 1.20f, 0.0f);
    s.anim_seq = 7; s.weapon_name = "Weapon_Lsword_001"; s.now_ns = 20000;
    CHECK(s2a_coop_pvp_feed(&rx, &s) == 0, "换武器后旧刀轨不扫掠命中");

    // F1 房规：revive 高字节选项
    s2a_coop_host_rules hr = s2a_coop_pvp_host_rules(0);
    CHECK(!hr.known && hr.damage_on == 1, "未收到房主选项 → 友伤按开处理");
    hr = s2a_coop_pvp_host_rules(S2A_COOP_HOST_OPT2_KNOWN);
    CHECK(hr.known && hr.damage_on == 1 && hr.lwhits_on == 1, "KNOWN 无 PVP_OFF → 友伤开");
    hr = s2a_coop_pvp_host_rules(S2A_COOP_HOST_OPT2_KNOWN | S2A_COOP_HOST_OPT2_PVP_OFF | S2A_COOP_HOST_OPT2_LWHITS_OFF |
                                 S2A_COOP_HOST_OPT2_STORY_OFF);
    CHECK(hr.known && hr.damage_on == 0 && hr.lwhits_on == 0 && hr.story_off == 1, "PVP_OFF / LWHITS_OFF / STORY_OFF");
    hr = s2a_coop_pvp_host_rules(S2A_COOP_HOST_OPT2_PVP_OFF);
    CHECK(!hr.known && hr.damage_on == 1, "未知 KNOWN 时 PVP_OFF 不生效（按参考 -1 非零）");
    // F3 伤害与受击字段：生命 6、威力 12 → 5；生命 1 → 0；上限 8；轻重反应字段
    CHECK(s2a_coop_pvp_friendly_damage(12, 6) == 5, "友伤钳到 life-1（12,6 → 5）");
    CHECK(s2a_coop_pvp_friendly_damage(12, 100) == 8, "友伤上限 8");
    CHECK(s2a_coop_pvp_friendly_damage(12, 1) == 0, "生命 1 → 0");
    s2a_coop_pvp_hit hf = s2a_coop_pvp_hit_fields(12, 6, 0, 1);
    CHECK(hf.damage == 5 && hf.level == 1 && hf.power_field == 5 && hf.kind == 0x11 && hf.flags == 0x14 && hf.aimed == 7,
          "轻击受击字段");
    hf = s2a_coop_pvp_hit_fields(4, 1, 1, 0);
    CHECK(hf.damage == 0 && hf.level == 2 && hf.power_field == 1 && hf.kind == 0x15 && hf.flags == 0x10 && hf.aimed == 2,
          "重击 / 零伤害 / 无方向字段");
    CHECK(s2a_coop_pvp_big_hit(COOP_ANIM_CUT_SPIN, "Weapon_Sword_001") && s2a_coop_pvp_big_hit(COOP_ANIM_CUT1, "Weapon_Lsword_001") &&
          !s2a_coop_pvp_big_hit(COOP_ANIM_CUT1, "Weapon_Sword_001"), "重攻击分类");
    CHECK(s2a_coop_pvp_weapon_power("Weapon_Lsword_001") == 10 && s2a_coop_pvp_weapon_power("Weapon_Spear_001") == 7 &&
          s2a_coop_pvp_weapon_power("Weapon_Sword_001") == 5, "无威力表时的职业缺省");
    // F4：AreaFX 校验与箭矢判定
    s2a_coop_area_fx af;
    memset(&af, 0, sizeof af);
    af.kind = S2A_COOP_AREAFX_ARROW; af.flags = S2A_COOP_ARROW_NORMAL; af.damage = 4;
    af.pos[0] = 0; af.pos[1] = 1; af.pos[2] = 0; af.dir[0] = 0; af.dir[2] = -1; af.radius = 0;
    CHECK(s2a_coop_areafx_ok(&af) == 1, "合法箭矢 AreaFX");
    af.flags = S2A_COOP_ARROW_TYPES;
    CHECK(s2a_coop_areafx_ok(&af) == 0, "箭种越界拒绝");
    af.flags = 0; af.damage = 401;
    CHECK(s2a_coop_areafx_ok(&af) == 0, "伤害越界拒绝");
    af.damage = 12; af.radius = 21;
    CHECK(s2a_coop_areafx_ok(&af) == 0, "半径越界拒绝");
    af.radius = 0; af.pos[0] = NAN;
    CHECK(s2a_coop_areafx_ok(&af) == 0, "非有限位置拒绝");
    af.pos[0] = 0; af.flags = S2A_COOP_ARROW_BOMB;
    s2a_coop_pvp_arrow_dmg ad = s2a_coop_pvp_arrow_damage(&af);
    CHECK(ad.damage == 8 && ad.level == 2 && ad.kind == 0x15 && ad.flags == 0x10, "炸弹箭钳 8 / 大反应");
    af.flags = 0; af.damage = 12; ad = s2a_coop_pvp_arrow_damage(&af);
    CHECK(ad.damage == 8 && ad.level == 1, "普通箭友伤上限 8");
    af.kind = S2A_COOP_AREAFX_FOE_ARROW; ad = s2a_coop_pvp_arrow_damage(&af);
    CHECK(ad.damage == 12, "敌箭不钳 8");
    af.kind = S2A_COOP_AREAFX_ARROW; af.flags = 0; af.damage = 4; af.pos[0] = 0; af.pos[1] = 1; af.pos[2] = 0; af.dir[0] = 0; af.dir[2] = -1;
    float me[3] = {0, 0, 0}, vm[12];
    facing_pos_z(vm);
    CHECK(s2a_coop_pvp_arrow_hit(&af, 1, 1, 0, vm, me) == 1, "同区 3m 内命中");
    CHECK(s2a_coop_pvp_arrow_hit(&af, 0, 1, 0, vm, me) == 0, "不同区域不命中");
    af.pos[2] = 3.5f;
    CHECK(s2a_coop_pvp_arrow_hit(&af, 1, 1, 0, vm, me) == 0, "距离 >=3m 不命中");
    af.pos[2] = 0; af.dir[2] = -1;   // 箭从 +z 来（from = pos - dir*2 = z=2）→ 正面格挡
    CHECK(s2a_coop_pvp_arrow_hit(&af, 1, 1, 1, vm, me) == 2, "正面举盾 → 格挡");
    af.dir[2] = 1;   // 从 -z 来 → 背后不格挡
    CHECK(s2a_coop_pvp_arrow_hit(&af, 1, 1, 1, vm, me) == 1, "背后不格挡");
    // F4 投掷 / 爆炸 / 风
    s2a_coop_area_fx te;
    memset(&te, 0, sizeof te);
    te.kind = S2A_COOP_AREAFX_THROW; te.damage = 6; te.pos[0] = 0; te.pos[1] = 1; te.pos[2] = 2.0f;
    te.dir[0] = 0; te.dir[2] = 1;
    CHECK(s2a_coop_areafx_ok(&te) == 1, "合法投掷 AreaFX");
    CHECK(s2a_coop_pvp_throw_hit(&te, 1, 1, 0, vm, me) == 1, "投掷 3 m 内命中");
    CHECK(s2a_coop_pvp_throw_hit(&te, 0, 1, 0, vm, me) == 0, "投掷跨区忽略");
    te.pos[2] = 2.9f;   // body 在 y=0.9，与 pos y=1 差 0.1，z 差 2.9 → d≈2.902 < 3
    CHECK(s2a_coop_pvp_throw_hit(&te, 1, 1, 0, vm, me) == 1, "投掷 2.9 m 命中");
    te.pos[2] = 3.05f;
    CHECK(s2a_coop_pvp_throw_hit(&te, 1, 1, 0, vm, me) == 0, "投掷 >3 m 忽略");
    te.pos[2] = 2.0f; te.dir[2] = -1;   // 从 +z 方向飞来 → 正面（前向 +z）格挡
    CHECK(s2a_coop_pvp_throw_hit(&te, 1, 1, 1, vm, me) == 2, "投掷正面举盾格挡");
    te.pos[2] = 1.0f; te.dir[2] = 1;   // from = z=-1 → 背后（前向 +z）
    CHECK(s2a_coop_pvp_throw_hit(&te, 1, 1, 1, vm, me) == 1, "投掷背后不格挡");
    CHECK(s2a_coop_pvp_throw_dist((float[3]){0,1,1}, (float[3]){0,1,2}, (float[3]){0,0,0}) <= 1.2f, "投掷发射端刀段 1.2 m 内命中");
    CHECK(s2a_coop_pvp_throw_dist((float[3]){0,1,3}, (float[3]){0,1,3.5f}, (float[3]){0,0,0}) > 1.2f, "投掷发射端超出 1.2 m 落空");

    s2a_coop_area_fx be;
    memset(&be, 0, sizeof be);
    be.kind = S2A_COOP_AREAFX_BOMB; be.damage = 8; be.radius = S2A_COOP_PVP_BOMB_RADIUS; be.pos[0] = 0; be.pos[1] = 0.9f; be.pos[2] = 0;
    CHECK(s2a_coop_areafx_ok(&be) == 1, "合法爆炸 AreaFX");
    CHECK(s2a_coop_pvp_bomb_damage(&be, 1, 1, me) == 8, "爆炸中心伤害 8");
    be.pos[0] = 2.25f;   // d = 1/2 半径 → 8 × 0.75 = 6
    CHECK(s2a_coop_pvp_bomb_damage(&be, 1, 1, me) == 6, "半半径伤害 6");
    be.pos[0] = 3.0f;    // d=3, r=4.5 → 8 × (1 − 0.5×0.6667) = 5.33 → +0.5 = 5.83 → 5
    CHECK(s2a_coop_pvp_bomb_damage(&be, 1, 1, me) == 5, "3 m 处伤害 5");
    be.pos[0] = 0; be.pos[2] = 4.5f;
    CHECK(s2a_coop_pvp_bomb_damage(&be, 1, 1, me) == -1, "半径边缘外忽略");
    be.pos[2] = 1.0f;
    CHECK(s2a_coop_pvp_bomb_damage(&be, 0, 1, me) == -1, "爆炸跨区忽略");
    CHECK(s2a_coop_pvp_bomb_damage(&be, 1, 0, me) == -1, "爆炸不可受击忽略");

    float al = 0, sd = 0;
    CHECK(s2a_coop_pvp_wind_reach((float[3]){0,0,0}, 0, (float[3]){0,0,4}, &al, &sd) == 1 && nearf(al, 4, 1e-4f) && nearf(sd, 0, 1e-4f),
          "风锥正前方 4 m 命中");
    CHECK(s2a_coop_pvp_wind_reach((float[3]){0,0,0}, 0, (float[3]){0,0,9}, &al, &sd) == 0, "风锥 9 m 外不到");
    CHECK(s2a_coop_pvp_wind_reach((float[3]){0,0,0}, 0, (float[3]){0,0,-1}, &al, &sd) == 0, "风锥背后不到");
    CHECK(s2a_coop_pvp_wind_reach((float[3]){0,0,0}, 0, (float[3]){2.5f,0,5}, &al, &sd) == 1, "风锥 5 m 处侧向 2.5 m 命中（阈值 2.75）");
    CHECK(s2a_coop_pvp_wind_reach((float[3]){0,0,0}, 0, (float[3]){3.0f,0,5}, &al, &sd) == 0, "风锥 5 m 处侧向 3.0 m 不到");
    CHECK(s2a_coop_pvp_wind_reach((float[3]){0,0,0}, 90, (float[3]){4,0,0}, &al, &sd) == 1, "yaw 90 朝 +x 命中");
    CHECK(s2a_coop_pvp_wind_reach((float[3]){0,0,0}, 0, (float[3]){0,4,2}, &al, &sd) == 0, "高差 4 m 不到");

    // F4 敌弹 AreaFX 校验（kind 5：flags 低 4 位种类 0..4，0x10 击倒，其他位拒绝）
    s2a_coop_area_fx sf;
    memset(&sf, 0, sizeof sf);
    sf.kind = S2A_COOP_AREAFX_FOE_SHOT; sf.flags = S2A_COOP_SHOT_ROCK; sf.damage = 4;
    sf.pos[0] = 0; sf.pos[1] = 1; sf.pos[2] = 0; sf.dir[0] = 0; sf.dir[2] = -1; sf.radius = 0;
    CHECK(s2a_coop_areafx_ok(&sf) == 1, "合法敌弹（石头）");
    sf.flags = S2A_COOP_SHOT_BOMB | S2A_COOP_SHOT_KNOCK;
    CHECK(s2a_coop_areafx_ok(&sf) == 1, "敌弹炸弹 + 击倒合法");
    sf.flags = 5;
    CHECK(s2a_coop_areafx_ok(&sf) == 0, "敌弹种类越界拒绝");
    sf.flags = 0x20;
    CHECK(s2a_coop_areafx_ok(&sf) == 0, "敌弹未知标志位拒绝");

    // 协议 74：箭矢飞行事件校验 / 弹道 / 矩阵
    s2a_coop_arrow_fly afly;
    memset(&afly, 0, sizeof afly);
    afly.id = 42; afly.area = 0xa553aa86u; afly.kind = 0; afly.flags = 1;
    afly.pos[0] = 1; afly.pos[1] = 2; afly.pos[2] = 3; afly.vel[2] = 40; afly.gravity = -9.8f;
    CHECK(s2a_coop_arrow_fly_ok(&afly) == 1, "合法 SHOT");
    afly.id = 0; CHECK(s2a_coop_arrow_fly_ok(&afly) == 0, "id 0 拒绝"); afly.id = 42;
    afly.area = 0; CHECK(s2a_coop_arrow_fly_ok(&afly) == 0, "area 0 拒绝"); afly.area = 1;
    afly.kind = 6; CHECK(s2a_coop_arrow_fly_ok(&afly) == 0, "箭种越界拒绝"); afly.kind = 0;
    afly.vel[0] = 0; afly.vel[2] = 0.5f; CHECK(s2a_coop_arrow_fly_ok(&afly) == 0, "速度 ≤1 拒绝"); afly.vel[2] = 40;
    afly.gravity = 1; CHECK(s2a_coop_arrow_fly_ok(&afly) == 0, "正重力拒绝"); afly.gravity = -9.8f;
    afly.gravity = -60; CHECK(s2a_coop_arrow_fly_ok(&afly) == 0, "重力过小拒绝"); afly.gravity = -9.8f;
    afly.flags = 2; CHECK(s2a_coop_arrow_fly_ok(&afly) == 0, "STOP 带速度拒绝");
    memset(afly.vel, 0, 12); afly.gravity = 0;
    CHECK(s2a_coop_arrow_fly_ok(&afly) == 1, "合法 STOP");
    afly.pad[0] = 1; CHECK(s2a_coop_arrow_fly_ok(&afly) == 0, "pad 非 0 拒绝");
    float fp[3] = {0, 100, 0}, fv[3] = {0, 0, 40};
    s2a_coop_arrow_fly_step(fp, fv, -10.0f, 0.1f);
    CHECK(nearf(fp[2], 4.0f, 1e-4f) && nearf(fp[1], 100 - 0.05f, 1e-4f) && nearf(fv[2], 40.0f, 1e-4f) && nearf(fv[1], -1.0f, 1e-4f),
          "弹道一步：z+4、y-0.05、vy-1");
    float fm2[12];
    s2a_coop_arrow_fly_mtx(fm2, (float[3]){0, 0, 0}, (float[3]){0, 0, 10});
    CHECK(nearf(fm2[2], 0, 1e-4f) && nearf(fm2[6], 0, 1e-4f) && nearf(fm2[10], 1, 1e-4f), "箭矩阵 +Z 沿速度");
    s2a_coop_arrow_fly_mtx(fm2, (float[3]){5, 6, 7}, (float[3]){0, 0, 10});
    CHECK(nearf(fm2[3], 5, 1e-4f) && nearf(fm2[7], 6, 1e-4f) && nearf(fm2[11], 7, 1e-4f), "箭矩阵平移列");

    // 元素箭状态与友伤预算（参考 elemarrow.inc）：火箭→燃烧、冰箭→冻结、电箭→感电；
    // 同一状态只启动一次；友好伤害共享每状态 8 点预算并保底 1 点生命；敌人来源不套友伤预算。
    s2a_coop_pvp_elem el;
    s2a_coop_pvp_elem_init(&el);
    CHECK(s2a_coop_pvp_elem_of_arrow(S2A_COOP_ARROW_FIRE) == S2A_COOP_PVP_ELEM_BURN &&
          s2a_coop_pvp_elem_of_arrow(S2A_COOP_ARROW_ICE) == S2A_COOP_PVP_ELEM_FREEZE &&
          s2a_coop_pvp_elem_of_arrow(S2A_COOP_ARROW_SHOCK) == S2A_COOP_PVP_ELEM_SHOCK &&
          s2a_coop_pvp_elem_of_arrow(S2A_COOP_ARROW_NORMAL) == -1, "元素箭 → 原生状态映射");
    CHECK(s2a_coop_pvp_elem_start(&el, S2A_COOP_ARROW_FIRE, 0) == 1 && el.active == 1 && el.remaining[0] == 8,
          "燃烧启动 + 预算 8");
    CHECK(s2a_coop_pvp_elem_start(&el, S2A_COOP_ARROW_FIRE, 0) == 0, "同一状态不重复启动");
    CHECK(s2a_coop_pvp_elem_tick(&el, S2A_COOP_PVP_ELEM_BURN, 3, 20) == 3 && el.remaining[0] == 5,
          "燃烧跳 3");
    CHECK(s2a_coop_pvp_elem_wire_flags(&el) == S2A_COOP_FLAG_LINK_FIRE, "元素状态 → 线格式 flags 位");
    CHECK(s2a_coop_pvp_elem_tick(&el, S2A_COOP_PVP_ELEM_BURN, 9, 20) == 5 && el.remaining[0] == 0,
          "燃烧跳只给剩余预算");
    CHECK(s2a_coop_pvp_elem_tick(&el, S2A_COOP_PVP_ELEM_BURN, 2, 20) == 0, "预算用完不再扣");
    s2a_coop_pvp_elem_end(&el, S2A_COOP_PVP_ELEM_BURN);
    CHECK(el.active == 0 && s2a_coop_pvp_elem_flags(&el) == 0, "状态结束后 flag 清零");
    CHECK(s2a_coop_pvp_elem_start(&el, S2A_COOP_ARROW_FIRE, 0) == 1 && el.remaining[0] == 8,
          "重新点燃重新给预算");
    CHECK(s2a_coop_pvp_elem_tick(&el, S2A_COOP_PVP_ELEM_BURN, 8, 3) == 2 && el.remaining[0] == 6,
          "生命保底：生命 3 只允许 2（剩 1）");
    CHECK(s2a_coop_pvp_elem_tick(&el, S2A_COOP_PVP_ELEM_BURN, 2, 1) == 0, "生命 1 不扣");
    s2a_coop_pvp_elem_init(&el);
    CHECK(s2a_coop_pvp_elem_start(&el, S2A_COOP_ARROW_ICE, 1) == 1 && (el.foe & 1u) == 0 && (el.foe & 2u),
          "敌人冰箭启动冻结且标 foe");
    CHECK(s2a_coop_pvp_elem_tick(&el, S2A_COOP_PVP_ELEM_FREEZE, 5, 2) == 5,
          "敌人来源不套友伤预算 / 生命保底");
    CHECK(s2a_coop_pvp_elem_flags(&el) == S2A_COOP_PVP_ELEM_ICE_FLAG, "冻结 flag");
    CHECK(s2a_coop_pvp_elem_start(&el, S2A_COOP_ARROW_SHOCK, 0) == 1 &&
          s2a_coop_pvp_elem_flags(&el) == (S2A_COOP_PVP_ELEM_ICE_FLAG | S2A_COOP_PVP_ELEM_SHOCK_FLAG),
          "多状态并存 flag");
    s2a_coop_pvp_elem_end(&el, S2A_COOP_PVP_ELEM_FREEZE);
    CHECK(s2a_coop_pvp_elem_flags(&el) == S2A_COOP_PVP_ELEM_SHOCK_FLAG, "单独结束冻结保留感电");
    CHECK(s2a_coop_pvp_elem_start(&el, S2A_COOP_ARROW_NORMAL, 0) == 0, "普通箭不启动状态");
    CHECK(s2a_coop_pvp_elem_start(&el, 99, 0) == 0, "未知箭种不启动状态");

    // F1 房规高字节：房主配置 → revive 高字节 → 访客侧规则，往返一致。
    CHECK(s2a_coop_pvp_host_opts(1, 1, 0, 1) == S2A_COOP_HOST_OPT2_KNOWN, "缺省房规只有 KNOWN 位");
    CHECK(s2a_coop_pvp_host_opts(0, 0, 1, 0) ==
              (S2A_COOP_HOST_OPT2_KNOWN | S2A_COOP_HOST_OPT2_STORY_OFF | S2A_COOP_HOST_OPT2_PVP_OFF |
               S2A_COOP_HOST_OPT2_LIVEWORLD | S2A_COOP_HOST_OPT2_LWHITS_OFF),
          "四项关闭/开启都置位");
    {
        s2a_coop_host_rules r = s2a_coop_pvp_host_rules(s2a_coop_pvp_host_opts(0, 0, 1, 1));
        CHECK(r.known == 1 && r.damage_on == 0 && r.story_off == 1 && r.liveworld == 1 && r.lwhits_on == 1,
              "关友伤 + 关共享剧情 + 菜单世界运行 → 访客侧规则");
    }
    {
        s2a_coop_host_rules r = s2a_coop_pvp_host_rules(0);
        CHECK(r.known == 0 && r.damage_on == 1, "未收到房规仍按友伤开（参考行为）");
    }
    // F1 共享选项位：只在开的时候置位，KNOWN 恒置。
    CHECK(s2a_coop_pvp_host_share_opts(0, 0, 0, 0) == S2A_COOP_SHARE_OPT_KNOWN, "共享选项缺省只有 KNOWN");
    CHECK(s2a_coop_pvp_host_share_opts(1, 1, 1, 1) == (S2A_COOP_SHARE_OPT_KNOWN | S2A_COOP_SHARE_OPT_PROG |
                                                       S2A_COOP_SHARE_OPT_INV | S2A_COOP_SHARE_OPT_RUPEES |
                                                       S2A_COOP_SHARE_OPT_HOSTSAVE),
          "共享选项全开");
    CHECK(s2a_coop_pvp_host_share_opts(0, 1, 0, 0) == (S2A_COOP_SHARE_OPT_KNOWN | S2A_COOP_SHARE_OPT_INV),
          "只开背包");
    // 复测 8.2：参考版卢比位是 0x40（0x08 属于语音距离）；开背包 + 卢比必须是 0x45。
    CHECK(s2a_coop_pvp_host_share_opts(0, 1, 1, 0) == 0x45u, "开背包 + 卢比 = 0x45（对齐参考位定义）");
    CHECK((S2A_COOP_SHARE_OPT_VRANGE_SHIFT == 3u), "语音距离从第 3 位起，不与卢比重叠");

    if (fails) { printf("✗ t_s2a_coop_pvp：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_pvp\n");
    return 0;
}
