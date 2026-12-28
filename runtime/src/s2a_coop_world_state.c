// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_world_state.h"

#include <math.h>
#include <string.h>

void s2a_coop_world_init(s2a_coop_world *w) {
    if (!w) return;
    memset(w, 0, sizeof *w);
    w->hour = -1.0f;
}

int s2a_coop_world_apply_host(s2a_coop_world *w, float hour, uint8_t weather, uint8_t moon_day, uint8_t bloodmoon,
                              uint32_t rev, int from_host) {
    if (!w || !from_host || !isfinite(hour) || hour < 0.0f || hour > 24.0f || bloodmoon > 1) return 0;
    if (w->host_valid && rev <= w->rev) return 0;   // 过期不回退
    w->host_valid = 1;
    w->rev = rev;
    w->hour = hour;
    w->weather = weather;
    w->moon_day = moon_day;
    w->bloodmoon = bloodmoon;
    return 1;
}

int s2a_coop_world_rest_commit(s2a_coop_world *w, uint8_t target_hour, uint32_t rev, int from_host) {
    if (!w || !from_host || (target_hour != 5 && target_hour != 12 && target_hour != 21)) return 0;
    if (w->host_valid && rev <= w->rev) return 0;
    w->host_valid = 1;
    w->rev = rev;
    w->hour = (float)target_hour;
    return 1;
}

int s2a_coop_world_bloodmoon_new(s2a_coop_world *w) {
    if (!w || !w->host_valid || !w->bloodmoon || w->bloodmoon_rev == w->rev) return 0;
    w->bloodmoon_rev = w->rev;
    return 1;
}
