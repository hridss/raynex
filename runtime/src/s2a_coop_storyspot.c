// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_storyspot.h"

#include <math.h>
#include <string.h>

int s2a_coop_story_matrix(const char *flow, const char *req_flow, const float req_m[12], uint64_t req_at_ns,
                          uint64_t now_ns, float out[12]) {
    if (!flow || !*flow || !req_flow || !req_m || !out) return 0;
    if (strcmp(flow, req_flow)) return 0;
    if (!req_at_ns || now_ns < req_at_ns || now_ns - req_at_ns > S2A_COOP_STORY_REQ_TTL_NS) return 0;
    for (int i = 0; i < 12; i++)
        if (!isfinite(req_m[i]) || fabsf(req_m[i]) > 100000.0f) return 0;
    memcpy(out, req_m, sizeof(float) * 12);
    return 1;
}
