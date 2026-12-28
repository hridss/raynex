// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W2 敌人共享包（SWCE）布局 / 校验单测。
#include "../src/s2a_coop_enemy.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    CHECK(sizeof(s2a_coop_enemy_entry) == S2A_COOP_ENEMY_ENTRY_SIZE, "条目 72 字节");
    CHECK(sizeof(s2a_coop_enemy_packet) == S2A_COOP_ENEMY_BODY_SIZE, "正文 1280 字节");
    s2a_coop_enemy_packet p;
    memset(&p, 0, sizeof p);
    p.magic = S2A_COOP_ENEMY_MAGIC;
    p.version = 129;
    p.count = 2;
    p.generation = 7;
    p.seq = 42;
    p.hour = 12.5f;
    p.session = 0x1122334455667788ull;
    p.echo = 0x99aabbccddeeff00ull;
    p.e[0].hash = 1001;
    p.e[0].damage = 20;
    p.e[0].flags = S2A_COOP_ENEMY_POS | S2A_COOP_ENEMY_LOADED;
    p.e[0].pos[0] = 1.5f; p.e[0].pos[1] = 2.5f; p.e[0].pos[2] = 3.5f;
    p.e[0].rot[3] = 1.0f;
    memcpy(p.e[0].as, "Enemy_Bokoblin_Junior", 21);
    p.names[0].id = 0x80000001u;
    memcpy(p.names[0].name, "Enemy_Chuchu_Junior", 19);

    uint8_t body[S2A_COOP_ENEMY_BODY_SIZE];
    CHECK(s2a_coop_enemy_pack(&p, body, sizeof body) == S2A_COOP_ENEMY_BODY_SIZE, "打包 1280 字节");
    CHECK(body[0] == 'S' && body[1] == 'W' && body[2] == 'C' && body[3] == 'E', "magic SWCE");
    CHECK(body[4] == 129 && body[5] == 2, "version / count 偏移");
    uint32_t h;
    memcpy(&h, body + 32, 4);
    CHECK(h == 1001, "条目 0 hash 偏移 32");
    uint32_t fl;
    memcpy(&fl, body + 32 + 8, 4);
    CHECK(fl == (S2A_COOP_ENEMY_POS | S2A_COOP_ENEMY_LOADED), "条目 flags 偏移 40");
    memcpy(&h, body + 32 + 16 * 72, 4);
    CHECK(h == 0x80000001u, "生成名 id 偏移 1184");
    CHECK(!memcmp(body + 1188, "Enemy_Chuchu_Junior", 19), "生成名 name 偏移 1188");
    CHECK(offsetof(s2a_coop_enemy_packet, names[1]) == 1232, "第二个生成名条目偏移 1232");
    CHECK(s2a_coop_enemy_spawn_id(0x04000000u, 5) == 0x84000005u, "访客 id 标签");
    CHECK(s2a_coop_enemy_spawn_id(0x40000000u, 5) == 0xc0000005u, "房主 id 标签");
    CHECK(s2a_coop_enemy_spawn_id(0u, 0x03ffffffu) == 0x83ffffffu, "计数器 26 位");

    s2a_coop_enemy_packet q;
    CHECK(s2a_coop_enemy_parse(body, sizeof body, 129, &q) == 1, "解析成功");
    CHECK(q.count == 2 && q.generation == 7 && q.seq == 42 && q.hour == 12.5f, "头字段回读");
    CHECK(q.session == 0x1122334455667788ull && q.echo == 0x99aabbccddeeff00ull, "session / echo 回读");
    CHECK(q.e[0].hash == 1001 && q.e[0].damage == 20 && q.e[0].pos[2] == 3.5f && q.e[0].rot[3] == 1.0f, "条目 0 回读");
    CHECK(!strcmp(q.e[0].as, "Enemy_Bokoblin_Junior"), "as 回读");
    CHECK(q.names[0].id == 0x80000001u && !strcmp(q.names[0].name, "Enemy_Chuchu_Junior"), "生成名回读");

    CHECK(s2a_coop_enemy_parse(body, sizeof body, 128, &q) == 0, "版本不符拒绝");
    body[0] = 'X';
    CHECK(s2a_coop_enemy_parse(body, sizeof body, 129, &q) == 0, "magic 不符拒绝");
    body[0] = 'S';
    CHECK(s2a_coop_enemy_parse(body, sizeof body - 1, 129, &q) == 0, "长度不符拒绝");
    body[5] = 17;
    CHECK(s2a_coop_enemy_parse(body, sizeof body, 129, &q) == 0, "count > 16 拒绝");
    body[5] = 2;
    memset(body + 32 + 40, 'A', 32);
    CHECK(s2a_coop_enemy_parse(body, sizeof body, 129, &q) == 1 && q.e[0].as[31] == 0, "as 强制 NUL 结尾");
    p.count = 17;
    CHECK(s2a_coop_enemy_pack(&p, body, sizeof body) == 0, "打包 count > 16 拒绝");
    p.count = 0;
    CHECK(s2a_coop_enemy_pack(&p, body, 100) == 0, "容量不足拒绝");

    // 共享生命目标值
    {
        int t = -1;
        CHECK(s2a_coop_enemy_share_target(13, 0, 0, 2, 0, &t) == 1 && t == 11, "满生命 13、对端伤害 2 → 11");
        CHECK(s2a_coop_enemy_share_target(13, 5, 0, 2, 0, &t) == 1 && t == 6, "本机 5 + 对端 2 → 6");
        CHECK(s2a_coop_enemy_share_target(13, 12, 0, 2, 0, &t) == 1 && t == 0, "伤害超满生命钳 0");
        CHECK(s2a_coop_enemy_share_target(13, 15, 10, 4, 2, &t) == 1 && t == 6, "revive 基线重置（各算增量）");
        CHECK(s2a_coop_enemy_share_target(1, 0, 0, 2, 0, &t) == 0 && t == 0, "休眠 base=1 不可写");
        CHECK(s2a_coop_enemy_share_target(0, 0, 0, 2, 0, &t) == 0, "base=0 不可写");
        CHECK(s2a_coop_enemy_share_target(13, 0, 0, 1, 4, &t) == 1 && t == 12, "remote < remote_base 按 remote 计");
    }

    if (fails) { printf("✗ t_s2a_coop_enemy：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_enemy\n");
    return 0;
}
