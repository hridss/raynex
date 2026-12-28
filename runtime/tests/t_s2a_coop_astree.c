// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// SWCA 动作树单测：256 字节结构布局、参考校验的负对照、288+8 字节包编解码与 tag、coop_astree.dat 索引表加载。
#include "../src/s2a_coop_astree.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

static void fill_valid(s2a_coop_as_tree *t) {
    memset(t, 0, sizeof *t);
    t->normal[1] = 1.0f;
    t->flags = S2A_COOP_ASTREE_VALID;
    t->as[0] = 1;
    t->as[2] = 2;
    t->str[0] = 1;
    t->champ = 0;
}

int main(void) {
    // 结构布局（参考 coop_net.h CoopAsTree 256 字节）
    CHECK(sizeof(s2a_coop_as_tree) == 256, "CoopAsTree = 256 字节");
    CHECK(sizeof(s2a_coop_as_tree_packet) == 288, "CoopAsTreePacket = 288 字节");
    CHECK(offsetof(s2a_coop_as_tree, f) == 0 && offsetof(s2a_coop_as_tree, normal) == 80 &&
          offsetof(s2a_coop_as_tree, vel) == 92 && offsetof(s2a_coop_as_tree, bools) == 104 &&
          offsetof(s2a_coop_as_tree, charge) == 112 && offsetof(s2a_coop_as_tree, combo) == 114 &&
          offsetof(s2a_coop_as_tree, str) == 116 && offsetof(s2a_coop_as_tree, flags) == 127 &&
          offsetof(s2a_coop_as_tree, as) == 128 && offsetof(s2a_coop_as_tree, seq) == 158 &&
          offsetof(s2a_coop_as_tree, horse_aim) == 173 && offsetof(s2a_coop_as_tree, charge_lv) == 175 &&
          offsetof(s2a_coop_as_tree, fx) == 176 && offsetof(s2a_coop_as_tree, fx_mask) == 248 &&
          offsetof(s2a_coop_as_tree, eat) == 252 && offsetof(s2a_coop_as_tree, eat_seq) == 253 &&
          offsetof(s2a_coop_as_tree, champ) == 254, "CoopAsTree 字段偏移与参考一致");
    CHECK(s2a_coop_astree_float_kinds[S2A_COOP_ASIN_FLOATS - 1] == 28 &&
          s2a_coop_astree_str_kinds[0] == 44 && s2a_coop_astree_str_kinds[S2A_COOP_ASIN_STRS - 1] == 61,
          "输入 kind 表与参考一致");

    // 校验：正样本 + 负对照
    s2a_coop_as_tree t;
    fill_valid(&t);
    CHECK(s2a_coop_astree_ok(&t) == 1, "合法树通过校验");
    s2a_coop_as_tree b = t; b.flags = 0x80; CHECK(!s2a_coop_astree_ok(&b), "非法 flags 拒绝");
    b = t; b.charge_lv = 3; CHECK(!s2a_coop_astree_ok(&b), "charge_lv > 2 拒绝");
    b = t; b.eat = 8; CHECK(!s2a_coop_astree_ok(&b), "eat > MAX 拒绝");
    b = t; b.fx_mask = 1; CHECK(!s2a_coop_astree_ok(&b), "无 FX 标志却带 fx_mask 拒绝");
    b = t; b.flags |= S2A_COOP_ASTREE_FX; b.fx_mask = 1u << 18; CHECK(!s2a_coop_astree_ok(&b), "fx_mask 超出 18 位拒绝");
    b = t; b.as[3] = 400; CHECK(!s2a_coop_astree_ok(&b), "AS 索引 >= 400 拒绝");
    b = t; b.str[2] = 126; CHECK(!s2a_coop_astree_ok(&b), "字符串索引 >= 126 拒绝");
    b = t; b.f[0] = NAN; CHECK(!s2a_coop_astree_ok(&b), "float NaN 拒绝");
    b = t; b.normal[0] = 2.5f; CHECK(!s2a_coop_astree_ok(&b), "normal 越界拒绝");
    b = t; b.vel[0] = 21.0f; CHECK(!s2a_coop_astree_ok(&b), "vel 越界拒绝");
    b = t; b.charge = 1001; CHECK(!s2a_coop_astree_ok(&b), "charge 越界拒绝");
    b = t; b.champ = 0x2; CHECK(!s2a_coop_astree_ok(&b), "champ 计数位非法拒绝");
    b = t; b.flags = 0; b.champ = 1; CHECK(!s2a_coop_astree_ok(&b), "无 VALID 却带 champ 拒绝");
    b = t; b.flags = 0; b.champ = 0; b.fx_mask = 0; CHECK(s2a_coop_astree_ok(&b) == 1, "无 VALID 全零树可通过");

    // SWCA 包编解码（288 + 8 tag）
    s2a_coop_key key, other;
    s2a_coop_key_from_code(&key, "123456");
    s2a_coop_key_from_code(&other, "654321");
    s2a_coop_as_tree_packet p, q;
    memset(&p, 0, sizeof p);
    p.magic = S2A_COOP_ASTREE_MAGIC;
    p.version = (uint8_t)S2A_COOP_VERSION;
    p.origin = 1;
    p.seq = 0x01020304u;
    p.session = 0x1112131415161718ull;
    p.echo = 0x2122232425262728ull;
    fill_valid(&p.t);
    p.t.f[0] = 1.25f; p.t.vel[2] = -3.5f; p.t.bools = 0x123456789abcdef0ull;
    p.t.as[1] = 77; p.t.seq[0] = 5; p.t.str[1] = 12;
    uint8_t wire[S2A_COOP_ASTREE_WIRE];
    CHECK(s2a_coop_astree_build(&key, &p, wire) == S2A_COOP_ASTREE_WIRE, "SWCA 包长 296");
    CHECK(wire[0] == 'S' && wire[1] == 'W' && wire[2] == 'C' && wire[3] == 'A', "magic SWCA @0");
    CHECK(wire[4] == S2A_COOP_VERSION && wire[5] == 1, "version / origin @4/5");
    CHECK(wire[32 + 127] == S2A_COOP_ASTREE_VALID, "tree.flags @32+127");
    CHECK(s2a_coop_astree_parse(&key, wire, sizeof wire, &q) == 1, "解析 SWCA 成功");
    CHECK(q.origin == 1 && q.seq == 0x01020304u && q.session == p.session && q.echo == p.echo, "包头回读");
    CHECK(q.t.f[0] == 1.25f && q.t.vel[2] == -3.5f && q.t.bools == p.t.bools && q.t.as[1] == 77 && q.t.seq[0] == 5 &&
          q.t.str[1] == 12, "CoopAsTree 回读");
    CHECK(s2a_coop_astree_parse(&other, wire, sizeof wire, &q) == 0, "别的 join code 拒绝");
    wire[32 + 5] ^= 1;
    CHECK(s2a_coop_astree_parse(&key, wire, sizeof wire, &q) == 0, "正文被改后 tag 不符拒绝");
    wire[32 + 5] ^= 1;
    CHECK(s2a_coop_astree_parse(&key, wire, sizeof wire - 1, &q) == 0, "截断拒绝");
    s2a_coop_as_tree_packet bad = p;
    bad.t.as[0] = 400;
    s2a_coop_astree_build(&key, &bad, wire);
    CHECK(s2a_coop_astree_parse(&key, wire, sizeof wire, &q) == 0, "字段越界的树拒收");

    // coop_astree.dat 索引表（SWASTREE1：400 名字 + 126 字符串，各首项为空）
    static char text[8192];
    char *w = text;
    w += sprintf(w, "SWASTREE1\n\n");
    for (int i = 1; i < (int)S2A_COOP_AS_NAME_COUNT; i++) w += sprintf(w, "AS_%d\n", i);
    w += sprintf(w, "\n");
    for (int i = 1; i < (int)S2A_COOP_AS_STRING_COUNT; i++) w += sprintf(w, "STR_%d\n", i);
    CHECK(s2a_coop_astree_load_text(text, (size_t)(w - text), 0) == 1, "索引表加载成功");
    CHECK(s2a_coop_astree_ready() && !strcmp(s2a_coop_astree_name(0), "") && !strcmp(s2a_coop_astree_name(1), "AS_1") &&
          !strcmp(s2a_coop_astree_name(399), "AS_399"), "AS 名表（含空首项）");
    CHECK(!strcmp(s2a_coop_astree_string(0), "") && !strcmp(s2a_coop_astree_string(1), "STR_1") &&
          !strcmp(s2a_coop_astree_string(125), "STR_125"), "字符串表（含空首项）");
    CHECK(s2a_coop_astree_index_name("AS_7") == 7 && s2a_coop_astree_index_name("") == 0 &&
          s2a_coop_astree_index_name("nope") == 0, "AS 名查索引");
    CHECK(s2a_coop_astree_index_string("STR_9") == 9 && s2a_coop_astree_index_string("") == 0, "字符串查索引");
    CHECK(!strcmp(s2a_coop_astree_name(400), "") && !strcmp(s2a_coop_astree_string(126), ""), "越界索引返回空串");
    static char badhdr[8192];
    memcpy(badhdr, text, (size_t)(w - text));
    badhdr[0] = 'X';
    CHECK(s2a_coop_astree_load_text(badhdr, (size_t)(w - text), 0) == 0, "错头拒绝");
    CHECK(s2a_coop_astree_load_text(text, (size_t)(w - text) - 2, 0) == 0, "少行 / 截断拒绝");

    if (fails) { printf("✗ t_s2a_coop_astree：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_astree\n");
    return 0;
}
