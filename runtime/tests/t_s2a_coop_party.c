// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// PARTYHUD 生命/体力事件（COOP_EV_VITALS 45）布局与校验单测。
#include "../src/s2a_coop_party.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    s2a_coop_vitals v;
    memset(&v, 0, sizeof v);
    v.life = 8; v.life_max = 12; v.stamina = 1000; v.stamina_max = 1000; v.seq = 7;
    CHECK(s2a_coop_vitals_ok(&v) == 1, "合法生命/体力");
    uint8_t buf[S2A_COOP_VITALS_SIZE];
    s2a_coop_vitals_encode(&v, buf);
    CHECK(buf[0] == 8 && buf[1] == 0 && buf[2] == 12 && buf[3] == 0 && buf[4] == 0xE8 && buf[5] == 0x03 &&
          buf[6] == 0xE8 && buf[7] == 0x03 && buf[8] == 7 && buf[9] == 0 && buf[10] == 0 && buf[11] == 0,
          "小端布局 12 字节");
    s2a_coop_vitals q;
    CHECK(s2a_coop_vitals_decode(buf, sizeof buf, &q) == 1 && q.life == 8 && q.life_max == 12 && q.stamina == 1000 &&
          q.stamina_max == 1000 && q.seq == 7, "解码回读");
    v.life = 0; CHECK(s2a_coop_vitals_ok(&v) == 1, "生命 0（倒地）合法"); v.life = 8;
    v.life = 201; CHECK(s2a_coop_vitals_ok(&v) == 0, "生命 >200 拒绝"); v.life = 8;
    v.life_max = 0; CHECK(s2a_coop_vitals_ok(&v) == 0, "life_max 0 拒绝"); v.life_max = 12;
    v.stamina = 6001; CHECK(s2a_coop_vitals_ok(&v) == 0, "体力 >6000 拒绝"); v.stamina = 1000;
    v.stamina_max = 0; CHECK(s2a_coop_vitals_ok(&v) == 0, "stamina_max 0 拒绝"); v.stamina_max = 1000;
    v.pad[1] = 1; CHECK(s2a_coop_vitals_ok(&v) == 0, "pad 非 0 拒绝"); v.pad[1] = 0;
    CHECK(s2a_coop_vitals_decode(buf, sizeof buf - 1, &q) == 0, "长度不符拒绝");
    buf[1] = 0xFF; buf[0] = 0xFF;   // life = -1
    CHECK(s2a_coop_vitals_decode(buf, sizeof buf, &q) == 0, "负生命拒绝");
    if (fails) { printf("✗ t_s2a_coop_party：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_party\n");
    return 0;
}
