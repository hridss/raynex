// SPDX-License-Identifier: Apache-2.0
#ifndef S2A_BOTW_DISH_NAME_H
#define S2A_BOTW_DISH_NAME_H
#include <stddef.h>
#include <string.h>
static int botw_dish_name_ok(const char *name, size_t cap) {
    (void)cap;
    return !strncmp(name, "Item_Cook_", 10) && strlen(name) > 10;
}
#endif
