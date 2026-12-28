// SPDX-License-Identifier: Apache-2.0
// 《旷野之息》武器长度 / 威力 / 重武器判定（从通用层移入的 1.9.0 武器名表）。
#ifndef S2A_BOTW_WEAPONS_H
#define S2A_BOTW_WEAPONS_H
#include <string.h>
#include "s2a_coop_pvp.h"

static float botw_weapon_reach(const char *n) {
    if (!strcmp(n, "Weapon_Lsword_056")) return 1.3f;   // 呀哈哈扇子（只走风力逻辑，不参与近战）
    if (!strncmp(n, "Weapon_Lsword_", 14)) return 1.5f;
    if (!strncmp(n, "Weapon_Spear_", 13)) return 1.9f;
    return 1.05f;
}
static int botw_weapon_power(const char *n) {
    if (!strncmp(n, "Weapon_Lsword_", 14)) return 10;
    if (!strncmp(n, "Weapon_Spear_", 13)) return 7;
    return 5;
}
static int botw_weapon_big(const char *n) { return !strncmp(n, "Weapon_Lsword_", 14); }
static int botw_weapon_skip_melee(const char *n) { return !strcmp(n, "Weapon_Lsword_056"); }
static const s2a_coop_weapon_policy g_botw_weapon_policy = {botw_weapon_reach, botw_weapon_power, botw_weapon_big,
                                                            botw_weapon_skip_melee};
#endif
