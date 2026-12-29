// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_chest.h"

int s2a_coop_chest_shut_decide(uint32_t event_area, uint32_t local_area, int flag_open, int self_opening,
                               int actor_loaded) {
    if (!event_area || event_area != local_area) return S2A_COOP_CHEST_SKIP_AREA;
    if (!actor_loaded) return S2A_COOP_CHEST_SKIP_NOT_LOADED;
    if (flag_open) return S2A_COOP_CHEST_SKIP_OPENED;   // 本机这边已经拿到东西，不能关回去
    if (self_opening) return S2A_COOP_CHEST_SKIP_SELF;  // 两个人都想开：先让本机这一下走完
    return S2A_COOP_CHEST_APPLY;
}
