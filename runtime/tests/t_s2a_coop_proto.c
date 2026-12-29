// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// co-op 线协议单测（runtime/src/s2a_coop_proto.c）：SipHash 公开向量、join-code 派生、包布局、
// tag 校验与 challenge / state 的区分。期望值按 SavageWind-Coop 协议 129 的线上布局手写。
#include "../src/s2a_coop_proto.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put64(uint8_t *p, uint64_t v) { put32(p, (uint32_t)v); put32(p + 4, (uint32_t)(v >> 32)); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t get64(const uint8_t *p) { return (uint64_t)get32(p) | (uint64_t)get32(p + 4) << 32; }

static void tag(const s2a_coop_key *k, uint8_t *p, size_t payload) { put64(p + payload, s2a_coop_siphash24(k->k0, k->k1, p, payload)); }

int main(void) {
    CHECK(S2A_COOP_VERSION == 129u, "协议版本 = 129（SavageWind-Coop 0.7.7）");

    // ① SipHash-2-4 公开向量：key = 000102…0f，消息 00 01 … (n-1)
    {
        uint64_t k0 = 0x0706050403020100ull, k1 = 0x0f0e0d0c0b0a0908ull;
        uint8_t m[15];
        for (int i = 0; i < 15; i++) m[i] = (uint8_t)i;
        CHECK(s2a_coop_siphash24(k0, k1, m, 0) == 0x726fdb47dd0e0e31ull, "SipHash 空消息向量");
        CHECK(s2a_coop_siphash24(k0, k1, m, 15) == 0xa129ca6149be45e5ull, "SipHash 15 字节向量");
    }

    // ② join code：大小写 / 首尾空白不敏感、同码稳定、不同码不同
    {
        s2a_coop_key a, b, c;
        s2a_coop_key_from_code(&a, "  ABC123  ");
        s2a_coop_key_from_code(&b, "abc123");
        s2a_coop_key_from_code(&c, "abc124");
        CHECK(a.k0 == b.k0 && a.k1 == b.k1, "join code 大小写 / 空白不敏感");
        CHECK(a.k0 != c.k0 || a.k1 != c.k1, "不同 join code 派生出不同 key");
        s2a_coop_key d;
        s2a_coop_key_from_code(&d, "abc123");
        CHECK(a.k0 == d.k0 && a.k1 == d.k1, "同一 join code 每次派生一致");
    }

    s2a_coop_key key;
    s2a_coop_key_from_code(&key, "123456");

    // ③ state 包布局：magic / version / seq / pos / area / session / echo / origin / your_id / cookie / tag
    {
        s2a_coop_state st;
        memset(&st, 0, sizeof st);
        st.seq = 0x01020304u; st.pos[0] = 1.5f; st.pos[1] = -2.25f; st.pos[2] = 3.75f;
        st.yaw = 90.0f; st.speed = 0.5f; st.area = 0x0a0b0c0du;
        st.session = 0x1112131415161718ull; st.echo = 0x2122232425262728ull;
        st.flags = 1; st.cookie = 0x3132333435363738ull; st.origin = 1; st.your_id = 0; st.role = 1; st.players = 3; st.weather = 2; st.moon_day = 1; st.bloodmoon = 1; st.aim_pitch = -20; st.aim_yaw = 35; st.aim_flags = 7;
        st.face = 79;
        memcpy(st.held[0].name, "Item_Fruit_A", 13);
        st.held[0].pos[0] = 0.25f; st.held[0].pos[1] = -0.5f; st.held[0].pos[2] = 1.0f;
        st.held[0].rot[0] = 0; st.held[0].rot[1] = 0; st.held[0].rot[2] = 0; st.held[0].rot[3] = 32767;
        st.held[4].name[0] = 'X'; st.held[4].pos[2] = -2.0f; st.held[4].rot[3] = -32767;
        uint8_t buf[S2A_COOP_STATE_SIZE + S2A_COOP_TAG_SIZE];
        size_t n = s2a_coop_build_state(&key, &st, buf);
        CHECK(n == S2A_COOP_STATE_SIZE + S2A_COOP_TAG_SIZE, "state 包长度");
        CHECK(get32(buf + 0) == S2A_COOP_MAGIC_STATE, "magic @0 = SWCO");
        CHECK(buf[4] == S2A_COOP_VERSION, "version @4 = 129");
        CHECK(get32(buf + 8) == 0x01020304u, "seq @8");
        float p0; memcpy(&p0, buf + 12, 4); CHECK(p0 == 1.5f, "pos[0] @12");
        CHECK(get32(buf + 32) == 0x0a0b0c0du, "area @32");
        CHECK(buf[1428] == 2 && buf[1429] == 1 && buf[1430] == 1 && buf[1431] == 0, "weather/moon/bloodmoon @1428/1429/1430 与保留 @1431");
        CHECK(get64(buf + 40) == 0x1112131415161718ull, "session @40");
        CHECK(get64(buf + 48) == 0x2122232425262728ull, "echo @48");
        CHECK(buf[1424] == 1, "origin @1424");
        CHECK(buf[1425] == 0, "your_id @1425");
        CHECK(buf[1426] == 1 && buf[1427] == 3, "role @1426 / players @1427");
        CHECK(buf[5] == 1, "flags @5");
        CHECK(buf[689] == 0xec && buf[690] == 35 && buf[691] == 7, "aim @689/690/691");
        CHECK(buf[688] == 79, "face @688");
        CHECK(!memcmp(buf + 1120, "Item_Fruit_A", 13), "held[0].name @1120");
        float hp0; memcpy(&hp0, buf + 1120 + 24, 4); CHECK(hp0 == 0.25f, "held[0].pos[0] @1144");
        CHECK(buf[1120 + 36 + 6] == 0xff && buf[1120 + 36 + 7] == 0x7f, "held[0].rot[3] @1156 = 32767");
        CHECK(buf[1120 + 4 * 44] == 'X', "held[4].name @1296");
        CHECK(get64(buf + 1432) == 0x3132333435363738ull, "cookie @1432");
        CHECK(s2a_coop_tag_check(&key, buf, n), "tag 校验通过");

        s2a_coop_packet pkt;
        CHECK(s2a_coop_parse(&key, buf, n, &pkt) == S2A_COOP_KIND_STATE, "解析出 state");
        CHECK(pkt.state.seq == st.seq && pkt.state.area == st.area, "回读 seq / area");
        CHECK(pkt.state.pos[0] == 1.5f && pkt.state.pos[1] == -2.25f && pkt.state.pos[2] == 3.75f, "回读 pos");
        CHECK(pkt.state.session == st.session && pkt.state.echo == st.echo && pkt.state.cookie == st.cookie, "回读 session / echo / cookie");
        CHECK(pkt.state.flags == 1, "回读 flags");
        CHECK(pkt.state.origin == 1 && pkt.state.your_id == 0, "回读 origin / your_id");
        CHECK(pkt.state.role == 1 && pkt.state.players == 3, "回读 role / players");
        CHECK(pkt.state.weather == 2 && pkt.state.moon_day == 1 && pkt.state.bloodmoon == 1, "回读 weather/moon/bloodmoon");
        CHECK(pkt.state.aim_pitch == -20 && pkt.state.aim_yaw == 35 && pkt.state.aim_flags == 7, "回读 aim");
        CHECK(pkt.state.face == 79, "回读 face");
        CHECK(!memcmp(pkt.state.held[0].name, "Item_Fruit_A", 13) && pkt.state.held[0].pos[1] == -0.5f &&
              pkt.state.held[0].rot[3] == 32767, "回读 held[0]");
        CHECK(pkt.state.held[4].name[0] == 'X' && pkt.state.held[4].pos[2] == -2.0f && pkt.state.held[4].rot[3] == -32767,
              "回读 held[4]");

        buf[12] ^= 0x01;   // 改正文 → tag 不符
        CHECK(s2a_coop_parse(&key, buf, n, &pkt) == S2A_COOP_KIND_NONE, "正文被改后拒绝");
        buf[12] ^= 0x01;
        CHECK(s2a_coop_parse(&key, buf, n - 1, &pkt) == S2A_COOP_KIND_NONE, "截断一字节拒绝");

        s2a_coop_key other;
        s2a_coop_key_from_code(&other, "654321");
        CHECK(s2a_coop_parse(&other, buf, n, &pkt) == S2A_COOP_KIND_NONE, "别的 join code 拒绝");
    }

    // ③b 动作字段双向：独立参考样本 → 解析 → 重编码逐字节一致
    {
        uint8_t ref[S2A_COOP_STATE_SIZE + S2A_COOP_TAG_SIZE];
        memset(ref, 0, sizeof ref);
        put32(ref + 0, S2A_COOP_MAGIC_STATE);
        ref[4] = (uint8_t)S2A_COOP_VERSION;
        ref[5] = 1;
        put16(ref + 6, 1);                        // anim = 1
        put32(ref + 8, 0x01020304u);              // seq
        float pos[3] = {1.5f, -2.25f, 3.75f}, yaw = 90.0f, speed = 5.0f;
        memcpy(ref + 12, pos, sizeof pos);
        memcpy(ref + 24, &yaw, sizeof yaw);
        memcpy(ref + 28, &speed, sizeof speed);
        put32(ref + 32, 0x0a0b0c0du);
        ref[36] = 254; ref[37] = 7; put16(ref + 38, 1);
        put64(ref + 40, 0x1112131415161718ull);
        put64(ref + 48, 0x2122232425262728ull);
        ref[689] = 0xec; ref[690] = 35; ref[691] = 7;
        ref[1424] = 1; ref[1425] = 0; ref[1426] = 1; ref[1427] = 3;
        put64(ref + 1432, 0x3132333435363738ull);
        tag(&key, ref, S2A_COOP_STATE_SIZE);

        s2a_coop_packet pkt2;
        CHECK(s2a_coop_parse(&key, ref, sizeof ref, &pkt2) == S2A_COOP_KIND_STATE, "动作样本可解析");
        CHECK(pkt2.state.anim == 1 && pkt2.state.anim_seq == 254 && pkt2.state.anim_upper_seq == 7 &&
              pkt2.state.anim_upper == 1, "动作字段回读 anim/anim_seq/anim_upper_seq/anim_upper");

        uint8_t out[S2A_COOP_STATE_SIZE + S2A_COOP_TAG_SIZE];
        size_t n2 = s2a_coop_build_state(&key, &pkt2.state, out);
        CHECK(n2 == sizeof out, "动作样本重编码长度");
        CHECK(memcmp(out + 6, ref + 6, 6) == 0, "偏移 6–11 为 01 00 04 03 02 01（anim + seq）");
        CHECK(memcmp(out + 24, ref + 24, 8) == 0, "偏移 24–31 为 yaw=90 / speed=5 的小端字节");
        CHECK(memcmp(out + 36, ref + 36, 4) == 0, "偏移 36–39 为 fe 07 01 00（anim_seq / upper_seq / upper）");
        CHECK(memcmp(out, ref, S2A_COOP_STATE_SIZE) == 0, "重编码正文与独立参考样本逐字节一致");

        s2a_coop_state b = pkt2.state;
        b.anim = 0x1234; b.anim_upper = 0x5678;
        size_t n3 = s2a_coop_build_state(&key, &b, out);
        CHECK(n3 == sizeof out && out[6] == 0x34 && out[7] == 0x12 && out[38] == 0x78 && out[39] == 0x56,
              "anim / anim_upper 小端（0x1234 / 0x5678）");
        s2a_coop_packet pkt3;
        CHECK(s2a_coop_parse(&key, out, n3, &pkt3) == S2A_COOP_KIND_STATE && pkt3.state.anim == 0x1234 &&
              pkt3.state.anim_upper == 0x5678, "anim / anim_upper 回读");
    }

    // ③c 装备字段：weapon @56、gear @88（84 B/槽）、armor @592（32 B/槽）
    {
        s2a_coop_state st;
        memset(&st, 0, sizeof st);
        st.area = 0x01020304;
        strcpy(st.weapon, "Weapon_Sword_001");
        strcpy(st.gear[0].name, "Weapon_Sword_001");
        st.gear[0].bone = 1;
        st.gear[0].rel[3] = 0.5f;
        strcpy(st.gear[2].name, "Weapon_Bow_001");
        st.gear[2].bone = 4;
        strcpy(st.armor[1], "Armor_001_Upper");
        uint8_t buf[S2A_COOP_STATE_SIZE + S2A_COOP_TAG_SIZE];
        size_t n = s2a_coop_build_state(&key, &st, buf);
        CHECK(n == sizeof buf, "装备 state 长度");
        CHECK(strcmp((const char *)buf + 56, "Weapon_Sword_001") == 0, "weapon @56");
        CHECK(strcmp((const char *)buf + 88, "Weapon_Sword_001") == 0, "gear[0].name @88");
        CHECK(buf[88 + 32] == 1, "gear[0].bone @120");
        float rel3; memcpy(&rel3, buf + 88 + 36 + 12, 4); CHECK(rel3 == 0.5f, "gear[0].rel[3] @88+36+12");
        CHECK(strcmp((const char *)buf + 88 + 2 * 84, "Weapon_Bow_001") == 0, "gear[2].name @256");
        CHECK(buf[88 + 2 * 84 + 32] == 4, "gear[2].bone @288");
        CHECK(strcmp((const char *)buf + 592 + 32, "Armor_001_Upper") == 0, "armor[1] @624");
        s2a_coop_packet pkt;
        CHECK(s2a_coop_parse(&key, buf, n, &pkt) == S2A_COOP_KIND_STATE, "装备样本可解析");
        CHECK(strcmp(pkt.state.weapon, "Weapon_Sword_001") == 0 && strcmp(pkt.state.gear[0].name, "Weapon_Sword_001") == 0 &&
              pkt.state.gear[0].bone == 1 && pkt.state.gear[0].rel[3] == 0.5f &&
              strcmp(pkt.state.gear[2].name, "Weapon_Bow_001") == 0 && pkt.state.gear[2].bone == 4 &&
              strcmp(pkt.state.armor[1], "Armor_001_Upper") == 0, "装备字段回读");
    }

    // ④ challenge：magic SWCV、24 字节、cookie @16；同 magic 的别的长度不认
    {
        uint8_t buf[S2A_COOP_CHALLENGE_SIZE + S2A_COOP_TAG_SIZE];
        memset(buf, 0, sizeof buf);
        put32(buf + 0, S2A_COOP_MAGIC_EVENT);
        buf[4] = (uint8_t)S2A_COOP_VERSION;
        put64(buf + 8, 0x1112131415161718ull);
        put64(buf + 16, 0x4142434445464748ull);
        tag(&key, buf, S2A_COOP_CHALLENGE_SIZE);
        s2a_coop_packet pkt;
        CHECK(s2a_coop_parse(&key, buf, sizeof buf, &pkt) == S2A_COOP_KIND_CHALLENGE, "解析出 challenge");
        CHECK(pkt.cookie == 0x4142434445464748ull, "challenge cookie");
        CHECK(pkt.challenge_session == 0x1112131415161718ull, "challenge 回显访客会话");

        uint8_t shortpkt[S2A_COOP_CHALLENGE_SIZE - 1 + S2A_COOP_TAG_SIZE];
        memset(shortpkt, 0, sizeof shortpkt);
        put32(shortpkt + 0, S2A_COOP_MAGIC_EVENT);
        shortpkt[4] = (uint8_t)S2A_COOP_VERSION;
        tag(&key, shortpkt, S2A_COOP_CHALLENGE_SIZE - 1);
        CHECK(s2a_coop_parse(&key, shortpkt, sizeof shortpkt, &pkt) == S2A_COOP_KIND_NONE, "SWCV 23 字节不认");
    }

    // ④b 名册包 SWCN：272 B 正文 + tag，条目 pid/tint/ping/name 布局
    {
        s2a_coop_name nm;
        memset(&nm, 0, sizeof nm);
        nm.count = 2; nm.respawn = 1; nm.share_opts = 0x07;
        nm.session = 0x1011121314151617ull; nm.echo = 0x2021222324252627ull;
        nm.t_ns = 0x3031323334353637ull; nm.echo_t_ns = 0x4041424344454647ull;
        nm.echo_hold_us = 0x1234; nm.enemy_hp = 0x00ff; nm.revive = 0x0002;
        nm.e[0].pid = 1; nm.e[0].tint = 3; nm.e[0].ping_ms = 42; strcpy(nm.e[0].name, "Link");
        nm.e[1].pid = 2; nm.e[1].tint = 0x15; nm.e[1].ping_ms = 0xabcd; strcpy(nm.e[1].name, "Zelda");
        uint8_t buf[S2A_COOP_NAME_SIZE + S2A_COOP_TAG_SIZE];
        size_t n = s2a_coop_build_name(&key, &nm, buf);
        CHECK(n == S2A_COOP_NAME_SIZE + S2A_COOP_TAG_SIZE, "名册包长度 272 + tag");
        CHECK(get32(buf + 0) == S2A_COOP_MAGIC_NAME, "名册 magic SWCN");
        CHECK(buf[4] == S2A_COOP_VERSION && buf[5] == 2, "名册 version / count");
        CHECK(get64(buf + 8) == nm.session && get64(buf + 16) == nm.echo, "名册 session / echo");
        CHECK(get64(buf + 24) == nm.t_ns && get64(buf + 32) == nm.echo_t_ns, "名册时钟");
        CHECK(get32(buf + 40) == 0x1234, "名册 echo_hold_us");
        CHECK(buf[48] == 1 && buf[49] == 3 && buf[50] == 42 && strcmp((const char *)buf + 52, "Link") == 0, "条目 0 布局");
        CHECK(buf[76] == 2 && buf[77] == 0x15 && buf[78] == 0xcd && buf[79] == 0xab, "条目 1 pid / tint / ping");
        s2a_coop_packet pkt;
        CHECK(s2a_coop_parse(&key, buf, n, &pkt) == S2A_COOP_KIND_NAME, "解析出名册包");
        CHECK(pkt.name.count == 2 && pkt.name.session == nm.session && pkt.name.enemy_hp == 0x00ff && pkt.name.revive == 2, "名册回读");
        CHECK(pkt.name.e[0].pid == 1 && pkt.name.e[0].ping_ms == 42 && strcmp(pkt.name.e[0].name, "Link") == 0, "名册条目回读");
        CHECK(s2a_coop_parse(&key, buf, n - 1, &pkt) == S2A_COOP_KIND_NONE, "名册截断拒绝");
    }

    // ⑤ 长度边界：正文 1440（够读 cookie）可收，1439 拒；不足 tag + 8 拒
    {
        uint8_t buf[S2A_COOP_STATE_SIZE + S2A_COOP_TAG_SIZE];
        memset(buf, 0, sizeof buf);
        put32(buf + 0, S2A_COOP_MAGIC_STATE);
        buf[4] = (uint8_t)S2A_COOP_VERSION;
        tag(&key, buf, S2A_COOP_STATE_MIN);
        CHECK(s2a_coop_parse(&key, buf, S2A_COOP_STATE_MIN + S2A_COOP_TAG_SIZE, NULL) == S2A_COOP_KIND_STATE, "正文 1440 可收");
        tag(&key, buf, S2A_COOP_STATE_MIN - 1);
        CHECK(s2a_coop_parse(&key, buf, S2A_COOP_STATE_MIN - 1 + S2A_COOP_TAG_SIZE, NULL) == S2A_COOP_KIND_NONE, "正文 1439 拒");
        CHECK(!s2a_coop_tag_check(&key, buf, 15), "短于 tag + 8 的包不核 tag");
    }

    // ⑥ E2 染色字节：第 30 字节 = 染色 + 1，名字必须短于 30
    {
        char e[32];
        memset(e, 0, sizeof e);
        snprintf(e, sizeof e, "Armor_001_Upper");
        CHECK(s2a_coop_armor_dye(e) == -1, "未写染色时为未知");
        CHECK(s2a_coop_armor_set_dye(e, 0) == 1 && (uint8_t)e[S2A_COOP_ARMOR_STAIN] == 1 && s2a_coop_armor_dye(e) == 0,
              "染色 0 存成 1");
        CHECK(s2a_coop_armor_set_dye(e, 15) == 1 && s2a_coop_armor_dye(e) == 15, "染色 15 往返");
        CHECK(s2a_coop_armor_set_dye(e, 16) == 0 && (uint8_t)e[S2A_COOP_ARMOR_STAIN] == 0 && s2a_coop_armor_dye(e) == -1,
              "染色 16 越界：清零并返回 0");
        CHECK(s2a_coop_armor_set_dye(e, -1) == 0, "负染色拒绝");
        memset(e, 0, sizeof e);
        snprintf(e, sizeof e, "Armor_0123456789012345678901234567890");   // 35 字符，挤掉染色字节的位置
        CHECK(strlen(e) >= (size_t)S2A_COOP_ARMOR_STAIN, "构造长名字");
        CHECK(s2a_coop_armor_set_dye(e, 3) == 0, "名字太长不写染色");
        CHECK(s2a_coop_armor_dye(e) == -1, "名字太长读不出染色");
        memset(e, 0, sizeof e);
        snprintf(e, sizeof e, "Armor_001_Head");
        e[S2A_COOP_ARMOR_STAIN] = (char)17;
        CHECK(s2a_coop_armor_stain_mask(e) == 1 && (uint8_t)e[S2A_COOP_ARMOR_STAIN] == 0, "越界值被清理");
        CHECK(s2a_coop_armor_stain_mask(e) == 0, "已清理的不重复报");
        e[S2A_COOP_ARMOR_STAIN] = (char)4;
        CHECK(s2a_coop_armor_stain_mask(e) == 0 && s2a_coop_armor_dye(e) == 3, "合法值保持");
        CHECK(s2a_coop_armor_dye(NULL) == -1 && s2a_coop_armor_set_dye(NULL, 1) == 0, "空指针安全");
    }

    if (fails) { printf("✗ t_s2a_coop_proto：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_proto\n");
    return 0;
}
