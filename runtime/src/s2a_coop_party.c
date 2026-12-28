// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_party.h"

#include <string.h>

int s2a_coop_vitals_ok(const s2a_coop_vitals *v) {
    if (!v) return 0;
    if (v->pad[0] || v->pad[1] || v->pad[2]) return 0;
    if (v->life < 0 || v->life > 200 || v->life_max < 1 || v->life_max > 200) return 0;
    return v->stamina <= 6000 && v->stamina_max >= 1 && v->stamina_max <= 6000;
}

void s2a_coop_vitals_encode(const s2a_coop_vitals *v, uint8_t out[S2A_COOP_VITALS_SIZE]) {
    if (!v || !out) return;
    uint16_t l = (uint16_t)v->life, lm = (uint16_t)v->life_max;
    out[0] = (uint8_t)l, out[1] = (uint8_t)(l >> 8);
    out[2] = (uint8_t)lm, out[3] = (uint8_t)(lm >> 8);
    out[4] = (uint8_t)v->stamina, out[5] = (uint8_t)(v->stamina >> 8);
    out[6] = (uint8_t)v->stamina_max, out[7] = (uint8_t)(v->stamina_max >> 8);
    out[8] = v->seq, out[9] = out[10] = out[11] = 0;
}

int s2a_coop_vitals_decode(const uint8_t *in, size_t len, s2a_coop_vitals *out) {
    if (!in || !out || len != S2A_COOP_VITALS_SIZE) return 0;
    s2a_coop_vitals v;
    memset(&v, 0, sizeof v);
    v.life = (int16_t)(uint16_t)(in[0] | (in[1] << 8));
    v.life_max = (int16_t)(uint16_t)(in[2] | (in[3] << 8));
    v.stamina = (uint16_t)(in[4] | (in[5] << 8));
    v.stamina_max = (uint16_t)(in[6] | (in[7] << 8));
    v.seq = in[8];
    v.pad[0] = in[9], v.pad[1] = in[10], v.pad[2] = in[11];
    if (!s2a_coop_vitals_ok(&v)) return 0;
    *out = v;
    return 1;
}
