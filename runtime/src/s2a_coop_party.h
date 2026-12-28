// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W7/协议 114 PARTYHUD：伙伴生命与体力事件（COOP_EV_VITALS type 45，12 字节负载）。
// 布局：int16 life @0（四分之一心 0..200）、int16 life_max @2（1..200）、uint16 stamina @4（0..6000）、
//       uint16 stamina_max @6（1..6000）、uint8 seq @8、uint8 pad[3] @9（必须为 0）。
#ifndef S2A_COOP_PARTY_H
#define S2A_COOP_PARTY_H

#include <stddef.h>
#include <stdint.h>

#define S2A_COOP_EV_VITALS 45
#define S2A_COOP_VITALS_SIZE 12u

typedef struct {
    int16_t life, life_max;
    uint16_t stamina, stamina_max;
    uint8_t seq, pad[3];
} s2a_coop_vitals;

int s2a_coop_vitals_ok(const s2a_coop_vitals *v);
void s2a_coop_vitals_encode(const s2a_coop_vitals *v, uint8_t out[S2A_COOP_VITALS_SIZE]);
int s2a_coop_vitals_decode(const uint8_t *in, size_t len, s2a_coop_vitals *out);

#endif
