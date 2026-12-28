// SPDX-License-Identifier: Apache-2.0
// 《旷野之息》动作 AS 分类、替身 AS 名表（从通用层移入；通用层只保留分类枚举与回调接口）。
#ifndef S2A_BOTW_ANIM_CLASSIFY_H
#define S2A_BOTW_ANIM_CLASSIFY_H
#include <math.h>
#include <string.h>
#include "../../runtime/src/s2a_coop_anim.h"

static int botw_starts(const char *s, const char *p) { return strncmp(s, p, strlen(p)) == 0; }
#define starts botw_starts
int botw_classify(const char *as, const char *all, float ground, float vertical, float lateral) {
    float speed3 = sqrtf(ground * ground + vertical * vertical);
    if (starts(as, "Dead") || starts(as, "Die")) return COOP_ANIM_DIE;
    if (starts(as, "Cut")) {
        if (!strcmp(as, "CutJumpSt") || !strcmp(as, "CutJumpHorseRide")) return COOP_ANIM_CUT_JUMP_ST;
        if (!strcmp(as, "CutJumpEd")) return COOP_ANIM_CUT_JUMP_LOOP;
        if (starts(as, "CutJumpLand")) return COOP_ANIM_CUT_JUMP_LAND;
        if (!strcmp(as, "CutFall")) return COOP_ANIM_CUT_FALL;
        if (!strcmp(as, "CutFallLand")) return COOP_ANIM_CUT_FALL_LAND;
        if (!strcmp(as, "CutChargeWaitHorseRide")) return COOP_ANIM_CUT_HORSE_CHARGE;
        if (!strcmp(as, "CutHorseRide") || !strcmp(as, "CutChargeHorseRide") || !strcmp(as, "CutZoraRide"))
            return COOP_ANIM_CUT_HORSE;
    }
    if (strstr(as, "Damage") || strstr(as, "Blow") || strstr(as, "Freeze")) return COOP_ANIM_DAMAGE;
    if (strstr(as, "BackJumpLand") || strstr(as, "StepLand") || starts(as, "Land")) return COOP_ANIM_LAND;
    if (strstr(as, "BackJump")) return COOP_ANIM_BACKJUMP;
    if (strstr(as, "Step")) return COOP_ANIM_SIDEHOP;
    if (starts(as, "Surfing")) {
        if (starts(as, "SurfingOn")) return COOP_ANIM_SURF_ON;
        if (!strcmp(as, "SurfingOff")) return COOP_ANIM_SURF_OFF;
        if (!strcmp(as, "SurfingJump")) return COOP_ANIM_SURF_JUMP;
        if (!strcmp(as, "SurfingAir")) return COOP_ANIM_SURF_AIR;
        if (!strcmp(as, "SurfingLand")) return COOP_ANIM_SURF_LAND;
        if (!strcmp(as, "SurfingStagger")) return COOP_ANIM_SURF_STAGGER;
        return COOP_ANIM_SURF;
    }
    if (starts(as, "Ladder") && strcmp(as, "LadderJump") && strcmp(as, "LadderToClimb")) {
        if (starts(as, "LadderUp") && strcmp(as, "LadderUpReadySt")) return COOP_ANIM_LADDER_UP;
        if (starts(as, "LadderDown")) return COOP_ANIM_LADDER_DOWN;
        return COOP_ANIM_LADDER_WAIT;
    }
    if (starts(as, "SlippingDown")) return COOP_ANIM_ROLLDOWN;
    if (!strcmp(as, "Slide") || !strcmp(as, "SlideBrake")) return COOP_ANIM_SLIDE;
    if (starts(as, "WallDash")) return COOP_ANIM_CLIMB_DASH;
    if (starts(as, "Push")) return COOP_ANIM_PUSH;
    if (starts(as, "StaminaOut")) return COOP_ANIM_TIRED;
    if (!strcmp(as, "Brake")) return COOP_ANIM_BRAKE;
    if (!strcmp(as, "Get")) return COOP_ANIM_GET;
    if (starts(as, "GetTreasurebox_Kick")) return COOP_ANIM_CHEST_KICK;
    if (starts(as, "GetTreasurebox_Unlock")) return COOP_ANIM_CHEST_OPEN;
    if (starts(as, "SheikPadSet")) return COOP_ANIM_SLATE_SET;
    if (starts(as, "SheikPadDownLoad")) return COOP_ANIM_SLATE_DOWNLOAD;
    if (starts(as, "SheikPadTouch")) return COOP_ANIM_SLATE_TOUCH;
    if (!strcmp(as, "SheikPadLookWaist")) return COOP_ANIM_SLATE_WAIST;
    if (starts(as, "SheikPadLook")) return COOP_ANIM_SLATE_LOOK;
    if (starts(as, "LookAround")) return COOP_ANIM_LOOK_AROUND;
    if (!strcmp(as, "WaterDiveJump")) return COOP_ANIM_DIVE;
    if (starts(as, "Swim")) return ground > 4.0f ? COOP_ANIM_SWIM_FAST : ground > 0.3f ? COOP_ANIM_SWIM : COOP_ANIM_SWIM_WAIT;
    if (starts(as, "Climb")) {
        if (speed3 < 0.3f) return COOP_ANIM_CLIMB_WAIT;
        if (fabsf(vertical) >= fabsf(lateral)) return vertical >= 0 ? COOP_ANIM_CLIMB : COOP_ANIM_CLIMB_DOWN;
        return lateral > 0 ? COOP_ANIM_CLIMB_RIGHT : COOP_ANIM_CLIMB_LEFT;
    }
    if (strstr(as, "Glide") || starts(as, "Para") || starts(as, "Float")) return COOP_ANIM_GLIDE;
    if (strstr(as, "Horse") && !strstr(as, "Call") && !strstr(as, "Dead"))
        return ground > 2.0f ? COOP_ANIM_HORSE_RUN : COOP_ANIM_HORSE_WAIT;
    if (starts(as, "Squat")) return ground > 0.3f ? COOP_ANIM_SQUAT_MOVE : COOP_ANIM_SQUAT_WAIT;
    if (starts(as, "Cut") && !strstr(as, "Jump") && !strstr(as, "Fall") && !strstr(as, "Horse") &&
        !starts(as, "CutChargeWait") && !starts(as, "CutChargeMove")) {
        if (!strcmp(as, "CutS2")) return COOP_ANIM_CUT2;
        if (!strcmp(as, "CutS3") || !strcmp(as, "CutS4")) return COOP_ANIM_CUT3;
        if (!strcmp(as, "CutSF") || strstr(as, "Finish")) return COOP_ANIM_CUT_FINISH;
        if (!strcmp(as, "CutDash")) return COOP_ANIM_CUT_DASH;
        if (starts(as, "CutCharge")) return COOP_ANIM_CUT_SPIN;
        return COOP_ANIM_CUT1;
    }
    if (strstr(as, "Jump")) return vertical > 0 ? COOP_ANIM_JUMP : COOP_ANIM_FALL;
    if (strstr(as, "Fall") || strstr(as, "SkyDive") || vertical < -4.0f) return COOP_ANIM_FALL;
    if (starts(as, "Move") || starts(as, "Turn") || strstr(as, "Move")) {
        if (ground > 6.6f) return COOP_ANIM_DASH;
        if (ground > 3.0f) return COOP_ANIM_RUN;
        return COOP_ANIM_WALK;
    }
    if (ground > 1.0f) return ground > 3.0f ? COOP_ANIM_RUN : COOP_ANIM_WALK;
    if (ground < 0.4f || !strcmp(as, "Wait") || !strcmp(as, "WaitAttention")) return COOP_ANIM_WAIT;
    if (ground < 3.0f) return COOP_ANIM_WALK;
    if (ground < 6.6f) return COOP_ANIM_RUN;
    return COOP_ANIM_DASH;
}

int botw_classify_upper(const char *as, const char *all, int holding_carried) {
    if (starts(as, "Dead") || starts(as, "Die") ||
        strstr(as, "Damage") || strstr(as, "Blow") || strstr(as, "Freeze") ||
        strstr(as, "BackJump") || strstr(as, "Step") ||
        starts(as, "Swim") || starts(as, "Climb") ||
        starts(as, "Surfing") || starts(as, "Ladder") || starts(as, "SlippingDown") || starts(as, "WallDash") ||
        starts(as, "Push") || starts(as, "StaminaOut") ||
        starts(as, "Get") || starts(as, "SheikPad") || starts(as, "LookAround") || starts(as, "WaterDive") ||
        starts(as, "Talk") || starts(as, "Door") || starts(as, "Rideon") || starts(as, "Dismount") ||
        starts(as, "WakeBoard") || !strcmp(as, "Warp") || strstr(as, "Unsteady") || !strcmp(as, "GuardBreak") ||
        !strcmp(as, "GuardFailHit") || starts(as, "Motorcycle") || starts(as, "Horse_") ||
        !strcmp(as, "GrabPut") || starts(as, "LiftPut") || starts(as, "WallOff") || starts(as, "SelfCamera") ||
        starts(as, "MasterSword") || starts(as, "Demo") || starts(as, "GroundDown") ||
        !strcmp(as, "HorseDead") || strstr(as, "HorseRide") || strstr(as, "ZoraRide") ||
        !strcmp(as, "CutJumpSt") || !strcmp(as, "CutJumpEd") || !strcmp(as, "CutFall") ||
        strstr(as, "Glide") || starts(as, "Para") || starts(as, "Float") ||
        (starts(as, "Cut") && !starts(as, "CutChargeWait") && !starts(as, "CutChargeMove")))
        return COOP_ANIM_UPPER_NONE;
    if (strstr(all, "WeaponEquipNG")) return COOP_ANIM_UPPER_EQUIP_NG;
    if (strstr(all, "BowReload")) return COOP_ANIM_UPPER_BOW_RELOAD;
    if (strstr(all, "WeaponThrowCatch")) return COOP_ANIM_UPPER_THROW_CATCH;
    if (strstr(all, "ItemEquipLeftOn")) return COOP_ANIM_UPPER_ITEM_L_ON;
    if (strstr(all, "ItemEquipLeftOff")) return COOP_ANIM_UPPER_ITEM_L_OFF;
    if (strstr(as, "WeaponThrowCharge") || strstr(all, "WeaponThrowCharge")) return COOP_ANIM_UPPER_THROW_AIM;
    if (strstr(as, "WeaponThrow") || strstr(all, "WeaponThrow")) return COOP_ANIM_UPPER_THROW;
    if (starts(as, "GrabThrow") || strstr(all, "GrabThrow")) return COOP_ANIM_UPPER_CARRY_THROW;
    if (holding_carried || starts(as, "Grab") || strstr(all, "GrabWait") || strstr(all, "GrabReady") ||
        strstr(all, "GrabUp") || strstr(all, "GrabStand"))
        return COOP_ANIM_UPPER_CARRY;
    if (strstr(all, "MagneCatch")) return COOP_ANIM_UPPER_MAGNE;
    if (strstr(all, "ItemBombReady") || strstr(all, "ItemBombStart")) return COOP_ANIM_UPPER_BOMB_READY;
    if (strstr(all, "ItemCommonReady") || strstr(all, "ItemCommonStart")) return COOP_ANIM_UPPER_RUNE_AIM;
    if (strstr(all, "ItemScopeReady")) return COOP_ANIM_UPPER_SCOPE;
    if (strstr(all, "CallComeon") || strstr(all, "CallStay")) return COOP_ANIM_UPPER_WHISTLE;
    if (strstr(all, "WeaponEquipOn")) return COOP_ANIM_UPPER_EQUIP_ON;
    if (strstr(all, "WeaponEquipOff")) return COOP_ANIM_UPPER_EQUIP_OFF;
    if (strstr(as, "BowShoot") || strstr(all, "BowShoot")) return COOP_ANIM_UPPER_BOW_SHOOT;
    if (strstr(as, "Bow") || strstr(all, "Bow")) return COOP_ANIM_UPPER_BOW;
    if (strstr(as, "GuardJust") || strstr(all, "GuardJust")) return COOP_ANIM_UPPER_GUARD_JUST;
    if (strstr(as, "Guard") || strstr(all, "Guard") || strstr(all, "AttentionUpper")) return COOP_ANIM_UPPER_GUARD;
    return COOP_ANIM_UPPER_NONE;
}
static const char *const BOTW_ANIM_AS[COOP_ANIM_COUNT] = {
    "CoopWait", "CoopWalk", "CoopRun", "CoopDash", "CoopJump", "CoopFall", "CoopGlide",
    "CoopSwimWait", "CoopSwim", "CoopSwimFast", "CoopClimbWait", "CoopClimb",
    "CoopCut1", "CoopCut2", "CoopCut3", "CoopCutFinish", "CoopCutDash", "CoopCutSpin",
    "CoopSquatWait", "CoopSquatMove", "CoopGuard", "CoopBow", "CoopHorseWait", "CoopHorseRun",
    "CoopClimbDown", "CoopClimbLeft", "CoopClimbRight",
    "CoopGuardJust", "CoopBackJump", "CoopSideHop", "CoopLand", "CoopDamage", "CoopBowShoot",
    "CoopDie",
    "CoopThrowAim", "CoopThrow", "CoopCarry", "CoopCarryThrow",
    "CoopSurf", "CoopSurfAir", "CoopSurfJump", "CoopSurfLand", "CoopSurfOn", "CoopSurfOff", "CoopSurfStagger",
    "CoopLadderWait", "CoopLadderUp", "CoopLadderDown",
    "CoopSlide", "CoopRolldown", "CoopClimbDash", "CoopPush", "CoopTired", "CoopBrake",
    "CoopGet", "CoopChestKick", "CoopChestOpen",
    "CoopSlateSet", "CoopSlateLook", "CoopSlateTouch", "CoopSlateDownload", "CoopSlateWaist",
    "CoopCookGood", "CoopCookBad", "CoopLookAround", "CoopDive",
    "CoopTalk", "CoopTalking", "CoopTalkShow", "CoopTalkSlate", "CoopHorseSoothe", "CoopHorseRodeo",
    "CoopWakeboard", "CoopWakeboardAir", "CoopFreeze", "CoopUnsteady", "CoopWaterfall", "CoopClimbSlip",
    "CoopTalkHello", "CoopTalkYes", "CoopTalkSurprise", "CoopTalkEmbarrass", "CoopTalkHandover", "CoopDoorPush",
    "CoopDoorSlide", "CoopMount", "CoopDismount", "CoopHorseJump", "CoopWarp", "CoopFreezeBreak", "CoopLandDamage",
    "CoopStandup", "CoopGuardBreak", "CoopGuardHit", "CoopSwimDie", "CoopSwimJump", "CoopSwimAttack",
    "CoopClimbJump", "CoopClimbEdge", "CoopParaOn", "CoopStagger",
    "CoopIdleSleepy", "CoopIdleRelax", "CoopIdleFlex", "CoopIdleWipe", "CoopColdFidget", "CoopHotFidget",
    "CoopColdWait", "CoopHotWait", "CoopLockonWait", "CoopHurtWait",
    "CoopCutJumpLoop", "CoopCutFall", "CoopHorseCharge", "CoopSelfie", "CoopDemoLookaround", "CoopCutJumpSt",
    "CoopCutJumpLand", "CoopCutFallLand", "CoopCutHorse", "CoopHorseCrash", "CoopHorseSlip", "CoopHorseCourbette",
    "CoopHorseDead", "CoopHorseSpur", "CoopGrabPut", "CoopParaOff", "CoopLiftPutPouch", "CoopClimbTreeTop",
    "CoopClimbTreeEd", "CoopClimbTreeTurn", "CoopGroundDownWall", "CoopLadderJump", "CoopLadderToClimb",
    "CoopWallOff", "CoopWallOffSquat", "CoopMasterDead", "CoopTurn", "CoopTurnLockon", "CoopDemoTurn",
};

static const char *botw_anim_as(int anim) {
    if (anim < 0 || anim >= COOP_ANIM_COUNT) return BOTW_ANIM_AS[COOP_ANIM_WAIT];
    return BOTW_ANIM_AS[anim];
}

static const char *const BOTW_ANIM_UPPER_AS[COOP_ANIM_UPPER_COUNT] = {
    "", "CoopBow", "CoopBowShoot", "CoopGuard", "CoopGuardJust", "CoopCarry", "CoopCarryThrow",
    "CoopThrowAim", "CoopThrow", "CoopRuneAim", "CoopBombReady", "CoopMagne", "CoopScope", "CoopEquipOn",
    "CoopEquipOff", "CoopWhistle", "CoopEquipNg", "CoopBowReload", "CoopThrowCatch", "CoopItemLOn", "CoopItemLOff",
};

static const char *botw_anim_upper_as(int upper) {
    if (upper <= 0 || upper >= COOP_ANIM_UPPER_COUNT) return "";
    return BOTW_ANIM_UPPER_AS[upper];
}

static const s2a_coop_anim_policy g_botw_anim_policy = {botw_classify, botw_classify_upper, botw_anim_as,
                                                        botw_anim_upper_as};
#undef starts
#endif
