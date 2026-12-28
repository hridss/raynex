// SPDX-License-Identifier: Apache-2.0
// 《旷野之息》世界旗标 / 武器名前缀规则（从通用层移入）。
#ifndef S2A_BOTW_WORLD_NAMES_H
#define S2A_BOTW_WORLD_NAMES_H
#include <stddef.h>
#include <string.h>
static int botw_gone_flag_ok(const char *name, size_t cap) {
    (void)cap;
    return !strncmp(name, "MainField_", 10) && strlen(name) > 10;
}
static int botw_weapon_name_ok(const char *name, size_t cap) {
    (void)cap;
    return !strncmp(name, "Weapon_", 7) && strlen(name) > 7;
}
#endif
