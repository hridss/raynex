// SPDX-License-Identifier: Apache-2.0
// 《旷野之息》可砍树木 Actor 名表（从通用层移入，参考 trees.inc tree_name）。
#ifndef S2A_BOTW_TREE_NAMES_H
#define S2A_BOTW_TREE_NAMES_H
#include <string.h>
static int botw_tree_name(const char *n) {
    if (!n) return 0;
    if (strncmp(n, "Obj_Tree", 8) && strncmp(n, "FldObj_SignboardWood_", 21) &&
        strncmp(n, "FldObj_ScaffoldWood_", 20) && strncmp(n, "FldObj_EnemyLookoutBanana", 25) &&
        strncmp(n, "FldObj_RockLayerMossTree", 24))
        return 0;
    return !strstr(n, "_Stump") && !strstr(n, "_Trunk");
}
#endif
