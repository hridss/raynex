// SPDX-License-Identifier: Apache-2.0
// 《旷野之息》可掉落 Actor 名前缀表（从通用层移入）。
#ifndef S2A_BOTW_OBJ_NAMES_H
#define S2A_BOTW_OBJ_NAMES_H
#include <stddef.h>
#include <string.h>
static int botw_drop_name_ok(const char *name, size_t cap) {
    (void)cap;
    static const char *const pref[] = {"Weapon_", "Item_", "Obj_", "Animal_Insect_", "BeeHome"};
    for (unsigned i = 0; i < sizeof pref / sizeof pref[0]; i++)
        if (!strncmp(name, pref[i], strlen(pref[i]))) return 1;
    return 0;
}
#endif
