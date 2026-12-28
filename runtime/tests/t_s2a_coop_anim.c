// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// co-op 动作分类 / 上身分类 / 动作实例序号单测（参考 avatar.inc 的规则）。
#include "../src/s2a_coop_anim.h"
#include "../../mods/botw_coop/botw_anim_classify.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    s2a_coop_anim_set_policy(&g_botw_anim_policy);
    // 基本移动：Move/Turn 按速度分档，静止 Wait。
    CHECK(s2a_coop_classify("Wait", "0.0=Wait", 0.0f, 0.0f, 0.0f) == COOP_ANIM_WAIT, "Wait → WAIT");
    CHECK(s2a_coop_classify("Move", "0.0=Move", 2.0f, 0.0f, 0.0f) == COOP_ANIM_WALK, "Move 2 m/s → WALK");
    CHECK(s2a_coop_classify("Move", "0.0=Move", 4.0f, 0.0f, 0.0f) == COOP_ANIM_RUN, "Move 4 m/s → RUN");
    CHECK(s2a_coop_classify("Move", "0.0=Move", 7.0f, 0.0f, 0.0f) == COOP_ANIM_DASH, "Move 7 m/s → DASH");
    CHECK(s2a_coop_classify("Turn", "0.0=Turn", 0.0f, 0.0f, 0.0f) == COOP_ANIM_WALK, "Turn 走 Move 分支 → WALK");

    // 近战：Cut 连段 / 蓄力 / 跳劈；蓄力等待仍走路。
    CHECK(s2a_coop_classify("CutS1", "0.0=CutS1", 0.0f, 0.0f, 0.0f) == COOP_ANIM_CUT1, "CutS1 → CUT1");
    CHECK(s2a_coop_classify("CutS2", "0.0=CutS2", 0.0f, 0.0f, 0.0f) == COOP_ANIM_CUT2, "CutS2 → CUT2");
    CHECK(s2a_coop_classify("CutS3", "0.0=CutS3", 0.0f, 0.0f, 0.0f) == COOP_ANIM_CUT3, "CutS3 → CUT3");
    CHECK(s2a_coop_classify("CutSF", "0.0=CutSF", 0.0f, 0.0f, 0.0f) == COOP_ANIM_CUT_FINISH, "CutSF → CUT_FINISH");
    CHECK(s2a_coop_classify("CutDash", "0.0=CutDash", 0.0f, 0.0f, 0.0f) == COOP_ANIM_CUT_DASH, "CutDash → CUT_DASH");
    CHECK(s2a_coop_classify("CutCharge", "0.0=CutCharge", 0.0f, 0.0f, 0.0f) == COOP_ANIM_CUT_SPIN, "CutCharge → CUT_SPIN");
    CHECK(s2a_coop_classify("CutChargeWait", "0.0=CutChargeWait", 2.0f, 0.0f, 0.0f) == COOP_ANIM_WALK,
          "CutChargeWait 不算攻击");
    CHECK(s2a_coop_classify("CutJumpLand", "0.0=CutJumpLand", 0.0f, 0.0f, 0.0f) == COOP_ANIM_CUT_JUMP_LAND,
          "CutJumpLand → CUT_JUMP_LAND");
    CHECK(s2a_coop_classify("CutS1", "0.0=CutS1", 0.0f, 0.0f, 0.0f) == s2a_coop_classify("CutS1", "0.0=CutS1", 0, 0, 0),
          "同输入稳定");

    // 跳落 / 受击 / 死亡 / 滑翔。
    CHECK(s2a_coop_classify("Jump", "0.0=Jump", 0.0f, 2.0f, 0.0f) == COOP_ANIM_JUMP, "Jump 上升 → JUMP");
    CHECK(s2a_coop_classify("Jump", "0.0=Jump", 0.0f, -2.0f, 0.0f) == COOP_ANIM_FALL, "Jump 下落 → FALL");
    CHECK(s2a_coop_classify("DamageM", "0.0=DamageM", 0.0f, 0.0f, 0.0f) == COOP_ANIM_DAMAGE, "DamageM → DAMAGE");
    CHECK(s2a_coop_classify("Dead", "0.0=Dead", 0.0f, 0.0f, 0.0f) == COOP_ANIM_DIE, "Dead → DIE");
    CHECK(s2a_coop_classify("Paraglider", "0.0=Paraglider", 0.0f, -1.0f, 0.0f) == COOP_ANIM_GLIDE, "Para → GLIDE");

    // 上身：盾 / 弓 / 收刀等；全身动作不叠上身。
    CHECK(s2a_coop_classify_upper("Wait", "0.0=Wait 1.0=Guard", 0) == COOP_ANIM_UPPER_GUARD, "Guard → UPPER_GUARD");
    CHECK(s2a_coop_classify_upper("Wait", "0.0=Wait 1.0=Bow", 0) == COOP_ANIM_UPPER_BOW, "Bow → UPPER_BOW");
    CHECK(s2a_coop_classify_upper("Wait", "0.0=Wait 1.0=BowShoot", 0) == COOP_ANIM_UPPER_BOW_SHOOT, "BowShoot → UPPER_BOW_SHOOT");
    CHECK(s2a_coop_classify_upper("Wait", "0.0=Wait 1.0=WeaponEquipOn", 0) == COOP_ANIM_UPPER_EQUIP_ON, "WeaponEquipOn");
    CHECK(s2a_coop_classify_upper("CutS1", "0.0=CutS1 1.0=Guard", 0) == COOP_ANIM_UPPER_NONE, "Cut 不叠上身");
    CHECK(s2a_coop_classify_upper("Move", "0.0=Move 1.0=Bow", 0) == COOP_ANIM_UPPER_BOW, "移动拉弓叠上身");

    // 序号：Wait→Cut1→保持→Wait→Cut1 为 0,1,1,1,2；255→1；上下身独立。
    {
        s2a_coop_anim_seq s;
        s2a_coop_anim_seq_reset(&s);
        s2a_coop_anim_seq_update(&s, COOP_ANIM_WAIT, COOP_ANIM_UPPER_NONE, "Wait");
        CHECK(s.anim_seq == 0, "Wait 序号 0");
        s2a_coop_anim_seq_update(&s, COOP_ANIM_CUT1, COOP_ANIM_UPPER_NONE, "CutS1");
        CHECK(s.anim_seq == 1, "Cut1 序号 1");
        s2a_coop_anim_seq_update(&s, COOP_ANIM_CUT1, COOP_ANIM_UPPER_NONE, "CutS1");
        CHECK(s.anim_seq == 1, "保持 Cut1 不递增");
        s2a_coop_anim_seq_update(&s, COOP_ANIM_WAIT, COOP_ANIM_UPPER_NONE, "Wait");
        CHECK(s.anim_seq == 1, "退出动作保留计数");
        s2a_coop_anim_seq_update(&s, COOP_ANIM_CUT1, COOP_ANIM_UPPER_NONE, "CutS1");
        CHECK(s.anim_seq == 2, "再攻击 A 序号 2");
        s.anim_seq = 255;
        s2a_coop_anim_seq_update(&s, COOP_ANIM_CUT1, COOP_ANIM_UPPER_NONE, "CutS2");
        CHECK(s.anim_seq == 1, "255→1 跳过 0");
    }
    {
        s2a_coop_anim_seq s;
        s2a_coop_anim_seq_reset(&s);
        s2a_coop_anim_seq_update(&s, COOP_ANIM_WALK, COOP_ANIM_UPPER_BOW_SHOOT, "Move");
        CHECK(s.anim_seq == 0 && s.upper_seq == 1, "上身动作独立计数");
        s2a_coop_anim_seq_update(&s, COOP_ANIM_WALK, COOP_ANIM_UPPER_BOW_SHOOT, "Move");
        CHECK(s.upper_seq == 1, "保持上身动作不递增");
        s2a_coop_anim_seq_update(&s, COOP_ANIM_WALK, COOP_ANIM_UPPER_GUARD, "Move");
        s2a_coop_anim_seq_update(&s, COOP_ANIM_WALK, COOP_ANIM_UPPER_GUARD_JUST, "Move");
        CHECK(s.upper_seq == 2, "GUARD→GUARD_JUST 序号 2");
    }
    {
        s2a_coop_anim_seq s;
        s2a_coop_anim_seq_reset(&s);
        s2a_coop_anim_seq_update(&s, COOP_ANIM_WALK, COOP_ANIM_UPPER_NONE, "Move");
        s2a_coop_anim_seq_update(&s, COOP_ANIM_CUT1, COOP_ANIM_UPPER_NONE, "CutS1");
        s2a_coop_anim_seq_update(&s, COOP_ANIM_WALK, COOP_ANIM_UPPER_NONE, "Move");
        s2a_coop_anim_seq_update(&s, COOP_ANIM_CUT1, COOP_ANIM_UPPER_NONE, "CutS1");
        CHECK(s.anim_seq == 2, "同分类不同动作重新计数");
    }
    {
        // 相同分类但主 AS 名变了（Move → MoveRun）：递增。
        s2a_coop_anim_seq s;
        s2a_coop_anim_seq_reset(&s);
        s2a_coop_anim_seq_update(&s, COOP_ANIM_CUT1, COOP_ANIM_UPPER_NONE, "CutS1");
        s2a_coop_anim_seq_update(&s, COOP_ANIM_CUT1, COOP_ANIM_UPPER_NONE, "CutS1B");
        CHECK(s.anim_seq == 2, "同分类换主 AS 递增");
    }

    CHECK(!strcmp(s2a_coop_anim_as(COOP_ANIM_WAIT), "CoopWait") && !strcmp(s2a_coop_anim_as(COOP_ANIM_RUN), "CoopRun") &&
          !strcmp(s2a_coop_anim_as(COOP_ANIM_CUT1), "CoopCut1") && !strcmp(s2a_coop_anim_as(COOP_ANIM_BOW), "CoopBow") &&
          !strcmp(s2a_coop_anim_as(COOP_ANIM_COUNT - 1), "CoopDemoTurn"), "分类动作 → 替身 AS 名（首 / 中 / 尾）");
    CHECK(!strcmp(s2a_coop_anim_as(-1), "CoopWait") && !strcmp(s2a_coop_anim_as(COOP_ANIM_COUNT), "CoopWait"),
          "分类越界 → CoopWait");
    CHECK(!strcmp(s2a_coop_anim_upper_as(COOP_ANIM_UPPER_NONE), "") && !strcmp(s2a_coop_anim_upper_as(COOP_ANIM_UPPER_BOW), "CoopBow") &&
          !strcmp(s2a_coop_anim_upper_as(COOP_ANIM_UPPER_COUNT - 1), "CoopItemLOff"), "上身分类 → 替身 AS 名");
    CHECK(COOP_FACE_COUNT == 83, "表情表 83 项（1 + 82 个 Face* AS）");
    CHECK(s2a_coop_face_index("") == 0 && s2a_coop_face_index("Nope") == 0, "空名 / 未知表情 → 0");
    CHECK(s2a_coop_face_index("FaceA") == 0 && !strcmp(s2a_coop_face_as(1), ""), "未注册表情表时恒 0 / 空串");
    static const char *const test_faces[] = {"", "FaceA", "FaceB", "FaceC"};
    s2a_coop_face_set_table(test_faces, 4);
    CHECK(s2a_coop_face_index("FaceA") == 1 && s2a_coop_face_index("FaceC") == 3 && s2a_coop_face_index("Nope") == 0,
          "注册后表情索引按表");
    CHECK(!strcmp(s2a_coop_face_as(1), "FaceA") && !strcmp(s2a_coop_face_as(3), "FaceC") &&
          !strcmp(s2a_coop_face_as(2), "FaceB"), "表情索引回读");
    CHECK(!strcmp(s2a_coop_face_as(0), "") && !strcmp(s2a_coop_face_as(4), "") && !strcmp(s2a_coop_face_as(-1), ""),
          "表情索引越界 → 空串");
    if (fails) { printf("✗ t_s2a_coop_anim：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_anim\n");
    return 0;
}
