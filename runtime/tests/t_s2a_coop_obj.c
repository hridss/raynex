// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W3 共享对象包（SWCB）布局 / 校验单测。
#include "../src/s2a_coop_obj.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    CHECK(sizeof(s2a_coop_obj) == 48, "对象条目 48 字节");
    CHECK(sizeof(s2a_coop_obj_packet) == S2A_COOP_OBJ_BODY_SIZE, "正文 800 字节");
    s2a_coop_obj o;
    memset(&o, 0, sizeof o);
    o.hash = 12345;
    o.gen = 7;
    o.flags = S2A_COOP_OBJ_OWNED;
    o.pid = 1;
    o.pos[0] = 1.5f; o.pos[1] = 2.5f; o.pos[2] = 3.5f;
    o.rot[3] = 1.0f;
    o.vel[2] = -0.5f;
    CHECK(s2a_coop_obj_ok(&o) == 1, "合法对象条目");
    o.hash = 0; CHECK(s2a_coop_obj_ok(&o) == 0, "hash 0 拒绝"); o.hash = 12345;
    o.pid = 8; CHECK(s2a_coop_obj_ok(&o) == 0, "pid >= 8 拒绝"); o.pid = 1;
    o.rot[3] = 0; CHECK(s2a_coop_obj_ok(&o) == 0, "零四元数拒绝"); o.rot[3] = 1.0f;
    o.pos[0] = NAN; CHECK(s2a_coop_obj_ok(&o) == 0, "非有限位置拒绝"); o.pos[0] = 1.5f;
    o.vel[0] = 1001; CHECK(s2a_coop_obj_ok(&o) == 0, "速度越界拒绝"); o.vel[0] = 0;
    o.flags = S2A_COOP_OBJ_RAIL; o.rot[0] = 1; o.rot[1] = 2; o.rot[2] = 0; o.rot[3] = -1;
    CHECK(s2a_coop_obj_ok(&o) == 1, "RAIL 条目合法");
    o.rot[2] = 2; CHECK(s2a_coop_obj_ok(&o) == 0, "RAIL dir 越界拒绝");

    s2a_coop_obj_packet p;
    memset(&p, 0, sizeof p);
    p.magic = S2A_COOP_OBJ_MAGIC; p.version = 129; p.count = 1; p.seq = 9;
    p.session = 0x1111222233334444ull; p.echo = 0x5555666677778888ull;
    p.o[0] = o; p.o[0].flags = S2A_COOP_OBJ_CARRIED; p.o[0].rot[0] = p.o[0].rot[1] = p.o[0].rot[2] = 0; p.o[0].rot[3] = 1;
    uint8_t body[S2A_COOP_OBJ_BODY_SIZE];
    CHECK(s2a_coop_obj_pack(&p, body, sizeof body) == S2A_COOP_OBJ_BODY_SIZE, "打包 800 字节");
    CHECK(body[0] == 'S' && body[1] == 'W' && body[2] == 'C' && body[3] == 'B', "magic SWCB");
    CHECK(body[4] == 129 && body[5] == 1, "version / count 偏移");
    uint32_t h; memcpy(&h, body + 32, 4);
    CHECK(h == 12345, "条目 0 hash 偏移 32");
    float f; memcpy(&f, body + 32 + 8, 4);
    CHECK(f == 1.5f, "条目 0 pos 偏移 40");
    s2a_coop_obj_packet q;
    CHECK(s2a_coop_obj_parse(body, sizeof body, 129, &q) == 1, "解析成功");
    CHECK(q.count == 1 && q.seq == 9 && q.session == 0x1111222233334444ull && q.o[0].hash == 12345 &&
          q.o[0].gen == 7 && q.o[0].flags == S2A_COOP_OBJ_CARRIED && q.o[0].pid == 1 && q.o[0].pos[2] == 3.5f &&
          q.o[0].rot[3] == 1.0f && q.o[0].vel[2] == -0.5f, "字段回读");
    CHECK(s2a_coop_obj_parse(body, sizeof body, 128, &q) == 0, "版本不符拒绝");
    body[0] = 'X'; CHECK(s2a_coop_obj_parse(body, sizeof body, 129, &q) == 0, "magic 不符拒绝"); body[0] = 'S';
    CHECK(s2a_coop_obj_parse(body, sizeof body - 1, 129, &q) == 0, "长度不符拒绝");
    body[5] = 17; CHECK(s2a_coop_obj_parse(body, sizeof body, 129, &q) == 0, "count > 16 拒绝");
    p.count = 17; CHECK(s2a_coop_obj_pack(&p, body, sizeof body) == 0, "打包 count > 16 拒绝");
    if (fails) { printf("✗ t_s2a_coop_obj：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_obj\n");
    return 0;
}
