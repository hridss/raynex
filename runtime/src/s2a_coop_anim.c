// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// co-op 动作分类：参考 SavageWind-Coop runtime/coop/avatar.inc 的 classify / classify_upper
// 与 anim_seq 规则（MIT）。首版覆盖待机、走跑、冲刺、跳落、游泳、攀爬、滑翔、近战连段、蓄力、盾、弓与常见受击。
#include "s2a_coop_anim.h"

#include <math.h>
#include <string.h>
#include <stdio.h>

int s2a_coop_anim_is_action(int a) {
    return (a >= COOP_ANIM_CUT1 && a <= COOP_ANIM_CUT_SPIN) ||
           a == COOP_ANIM_GUARD_JUST || a == COOP_ANIM_BACKJUMP || a == COOP_ANIM_SIDEHOP ||
           a == COOP_ANIM_LAND || a == COOP_ANIM_DAMAGE || a == COOP_ANIM_BOW_SHOOT ||
           a == COOP_ANIM_THROW || a == COOP_ANIM_CARRY_THROW ||
           a == COOP_ANIM_SURF_JUMP || a == COOP_ANIM_SURF_LAND || a == COOP_ANIM_SURF_ON ||
           a == COOP_ANIM_SURF_OFF || a == COOP_ANIM_SURF_STAGGER ||
           a == COOP_ANIM_CLIMB_DASH || a == COOP_ANIM_BRAKE ||
           a == COOP_ANIM_GET || a == COOP_ANIM_CHEST_KICK || a == COOP_ANIM_CHEST_OPEN ||
           a == COOP_ANIM_SLATE_SET || a == COOP_ANIM_SLATE_TOUCH || a == COOP_ANIM_DIVE ||
           (a >= COOP_ANIM_TALK_HELLO && a <= COOP_ANIM_STAGGER) ||
           (a >= COOP_ANIM_IDLE_SLEEPY && a <= COOP_ANIM_HOT_FIDGET) ||
           (a >= COOP_ANIM_CUT_JUMP_ST && a <= COOP_ANIM_DEMO_TURN) ||
           a == COOP_ANIM_DIE;
}

int s2a_coop_anim_upper_is_action(int a) {
    return a == COOP_ANIM_UPPER_BOW_SHOOT || a == COOP_ANIM_UPPER_GUARD_JUST ||
           a == COOP_ANIM_UPPER_CARRY_THROW || a == COOP_ANIM_UPPER_THROW ||
           a == COOP_ANIM_UPPER_EQUIP_ON || a == COOP_ANIM_UPPER_EQUIP_OFF || a == COOP_ANIM_UPPER_WHISTLE ||
           (a >= COOP_ANIM_UPPER_EQUIP_NG && a <= COOP_ANIM_UPPER_ITEM_L_OFF);
}

static s2a_coop_anim_policy g_anim_policy;
void s2a_coop_anim_set_policy(const s2a_coop_anim_policy *p) {
    if (p) g_anim_policy = *p;
    else memset(&g_anim_policy, 0, sizeof g_anim_policy);
}

int s2a_coop_classify(const char *as, const char *all, float ground, float vertical, float lateral) {
    if (g_anim_policy.classify) return g_anim_policy.classify(as, all, ground, vertical, lateral);
    return COOP_ANIM_WAIT;
}

int s2a_coop_classify_upper(const char *as, const char *all, int holding_carried) {
    if (g_anim_policy.classify_upper) return g_anim_policy.classify_upper(as, all, holding_carried);
    return COOP_ANIM_UPPER_NONE;
}

const char *s2a_coop_anim_as(int anim) {
    if (g_anim_policy.as_name) return g_anim_policy.as_name(anim);
    return "";
}

const char *s2a_coop_anim_upper_as(int upper) {
    if (g_anim_policy.upper_as_name) return g_anim_policy.upper_as_name(upper);
    return "";
}


void s2a_coop_anim_seq_reset(s2a_coop_anim_seq *s) {
    memset(s, 0, sizeof *s);
    s->last_action_anim = -1;
    s->last_upper_action = -1;
}

void s2a_coop_anim_seq_update(s2a_coop_anim_seq *s, int anim, int upper, const char *as) {
    if (s2a_coop_anim_is_action(anim)) {
        if (anim != s->last_action_anim || strcmp(as, s->last_action_as) != 0) {
            if (++s->anim_seq == 0) s->anim_seq = 1;
            snprintf(s->last_action_as, sizeof s->last_action_as, "%s", as);
            s->last_action_anim = anim;
        }
    } else {
        s->last_action_as[0] = '\0';
        s->last_action_anim = -1;
    }
    if (s2a_coop_anim_upper_is_action(upper)) {
        if (upper != s->last_upper_action) {
            if (++s->upper_seq == 0) s->upper_seq = 1;
            s->last_upper_action = upper;
        }
    } else {
        s->last_upper_action = -1;
    }
}

// 表情 AS 表由 Mod 注册（通用层不写角色动画名）。
static const char *const *g_face_tab;
static int g_face_n;

void s2a_coop_face_set_table(const char *const *names, int count) {
    if (!names || count <= 0) {
        g_face_tab = NULL;
        g_face_n = 0;
        return;
    }
    if (count > COOP_FACE_COUNT) count = COOP_FACE_COUNT;
    g_face_tab = names;
    g_face_n = count;
}

int s2a_coop_face_index(const char *as) {
    if (!as || !as[0] || !g_face_tab) return 0;
    for (int i = 1; i < g_face_n; i++)
        if (g_face_tab[i] && !strcmp(as, g_face_tab[i])) return i;
    return 0;
}

const char *s2a_coop_face_as(int idx) {
    if (idx <= 0 || idx >= g_face_n || !g_face_tab || !g_face_tab[idx]) return "";
    return g_face_tab[idx];
}
