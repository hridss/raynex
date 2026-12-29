// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W2 敌人共享包（SWCE）布局、校验与多来源汇总。
#include "../src/s2a_coop_enemy.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

static void test_spawn(void) {
    static s2a_coop_enemy_world w;
    s2a_coop_enemy_reset(&w, 22, 7);
    s2a_coop_enemy_bind(&w, 1, 101);
    s2a_coop_enemy_bind(&w, 2, 102);
    uint32_t id = s2a_coop_enemy_spawn_id(0x04000000u, 5);
    s2a_coop_enemy_packet p = {.session = 101, .generation = 7, .seq = 3, .count = 1,
        .e = {{.hash = id, .damage = 5, .flags = S2A_COOP_ENEMY_SPAWNED | S2A_COOP_ENEMY_LOADED |
               S2A_COOP_ENEMY_POS, .pos = {16}, .rot = {0, 0, 0, 1}, .as = "Run"}},
        .names = {{.id = id, .name = "Enemy_Test"}}};
    s2a_coop_enemy_update(&w, 1, 22, &p, 100);
    const s2a_coop_enemy_record *r = s2a_coop_enemy_find(&w, id);
    s2a_coop_enemy_entry e;
    uint64_t at;
    s2a_coop_enemy_packet b = {.session = 102, .generation = 7, .seq = 30, .count = 1,
                               .e = {{.hash = id, .damage = 3, .flags = S2A_COOP_ENEMY_LOADED}}};
    s2a_coop_enemy_update(&w, 2, 22, &b, 200);
    CHECK(s2a_coop_enemy_view(r, 0, 200, &e, &at) && e.damage == 8 && at == 100 &&
          e.rot[3] == 1 && !strcmp(e.as, "Run"), "观察者的伤害不覆盖生成端的旋转和动作");
    p.seq++;
    p.e[0].flags = S2A_COOP_ENEMY_SPAWNED;
    p.e[0].damage = 2;
    s2a_coop_enemy_update(&w, 1, 22, &p, 300);
    CHECK(s2a_coop_enemy_view(r, 0, 300, &e, &at) && e.damage == 8 &&
          e.flags == S2A_COOP_ENEMY_SPAWNED && at == 300, "明确卸载撤销位置，同代累计值不倒退");
    s2a_coop_enemy_bind(&w, 1, 0);
    s2a_coop_enemy_bind(&w, 1, 101);
    s2a_coop_enemy_update(&w, 1, 22, &p, 400);
    CHECK(r && !r->name.id, "同会话旧包不能恢复已撤掉的名字");
    p.seq++;
    p.count = 0;
    s2a_coop_enemy_update(&w, 1, 22, &p, 500);
    CHECK(r && r->name.id == id && r->name_at == 500 && s2a_coop_enemy_view(r, 0, 500, &e, &at) &&
          e.damage == 8 && at == 200, "独立轮换的名字不刷新报告时间");
}

static void test_capacity(void) {
    static s2a_coop_enemy_world w;
    s2a_coop_enemy_reset(&w, 22, 7);
    s2a_coop_enemy_bind(&w, 1, 101);
    s2a_coop_enemy_packet p = {.generation = 7, .session = 101, .count = S2A_COOP_ENEMY_MAX};
    // 一帧内多页共用采样时间。满表后新页中的各条目不能连续替换同一槽位。
    uint32_t hash = 0;
    for (int page = 0; page <= S2A_COOP_ENEMY_RECORDS / S2A_COOP_ENEMY_MAX; page++) {
        p.seq++;
        for (int i = 0; i < p.count; i++) p.e[i].hash = ++hash;
        s2a_coop_enemy_update(&w, 1, 22, &p, 100);
    }
    int found = 0;
    for (int i = 0; i < p.count; i++) found += s2a_coop_enemy_find(&w, p.e[i].hash) != NULL;
    CHECK(w.count == S2A_COOP_ENEMY_RECORDS && found == p.count, "表满后保留最新一页的全部条目");
}

static void test_reconnect(void) {
    static s2a_coop_enemy_world w;
    s2a_coop_enemy_reset(&w, 22, 7);
    s2a_coop_enemy_packet a = {.generation = 7, .session = 101, .seq = 14, .count = 1,
                               .e = {{.hash = 41, .damage = 7, .flags = 3, .pos = {16}}}};
    s2a_coop_enemy_entry e;
    uint64_t at;
    CHECK(!s2a_coop_enemy_update(&w, 1, 22, &a, 100) && !w.count, "未确认来源不能创建记录");
    s2a_coop_enemy_bind(&w, 1, 101);
    s2a_coop_enemy_update(&w, 1, 22, &a, 200);
    const s2a_coop_enemy_record *r = s2a_coop_enemy_find(&w, 41);
    s2a_coop_enemy_bind(&w, 1, 0);
    CHECK(!s2a_coop_enemy_update(&w, 1, 22, &a, 300), "离席后拒收原会话");
    CHECK(s2a_coop_enemy_view(r, 0, 300, &e, &at) && e.damage == 7 && !e.flags && !at,
          "离席立即撤销控制，保留已结算伤害");

    // 同一连接超时后重新确认，发送方仍用原序号和累计值。
    s2a_coop_enemy_bind(&w, 1, 101);
    CHECK(!s2a_coop_enemy_update(&w, 1, 22, &a, 400), "重连后旧包头也不能续期");
    CHECK(s2a_coop_enemy_view(r, 0, 400, &e, &at) && e.damage == 7 && !e.flags && !at,
          "同会话重连后的重发不翻倍、不恢复旧位置");
    a.seq++;
    a.e[0].damage = 9;
    a.e[0].pos[0] = 17;
    s2a_coop_enemy_update(&w, 1, 22, &a, 500);
    CHECK(s2a_coop_enemy_view(r, 0, 500, &e, &at) && e.damage == 9 && e.pos[0] == 17 && at == 500,
          "同会话只增加差额 2，新位置恢复");

    s2a_coop_enemy_bind(&w, 1, 0);
    s2a_coop_enemy_bind(&w, 1, 103);
    CHECK(!s2a_coop_enemy_update(&w, 1, 22, &a, 600), "新会话不接受上一任的后续包");
    a.session = 103;
    a.seq = 1;
    a.e[0].damage = 4;
    s2a_coop_enemy_update(&w, 1, 22, &a, 700);
    CHECK(s2a_coop_enemy_view(r, 0, 700, &e, &at) && e.damage == 13 && at == 700,
          "新会话从序号 1 开始，旧伤害 9 加新贡献 4");
    CHECK(s2a_coop_enemy_view(r, 0, 1000000700, &e, &at) && e.damage == 13 &&
          !(e.flags & S2A_COOP_ENEMY_POS) && at == 700, "唯一来源断收到 1000 ms 时位置也失效");
}

static void test_sources(int reverse) {
    static s2a_coop_enemy_world w;
    s2a_coop_enemy_reset(&w, 22, 7);
    s2a_coop_enemy_bind(&w, 1, 101);
    s2a_coop_enemy_bind(&w, 2, 102);
    s2a_coop_enemy_packet a = {.generation = 7, .session = 101, .seq = 14, .count = 1,
                               .e = {{.hash = 41, .damage = 7, .flags = 3, .pos = {16}}}};
    s2a_coop_enemy_packet b = {.generation = 7, .session = 102, .seq = 1, .count = 1,
                               .e = {{.hash = 41, .damage = 3, .flags = 2}}};
    if (reverse) s2a_coop_enemy_update(&w, 2, 22, &b, 100);
    s2a_coop_enemy_update(&w, 1, 22, &a, 200);
    if (!reverse) s2a_coop_enemy_update(&w, 2, 22, &b, 300);
    const s2a_coop_enemy_record *r = s2a_coop_enemy_find(&w, 41);
    s2a_coop_enemy_entry e;
    uint64_t at;
    CHECK(s2a_coop_enemy_view(r, 0, 300, &e, &at) && e.damage == 10 &&
          (e.flags & S2A_COOP_ENEMY_POS) && e.pos[0] == 16 && at == 200,
          "不同顺序下伤害相加，位置仍取主控");
    CHECK(!s2a_coop_enemy_update(&w, 1, 22, &a, 400), "重复包无新增数据");
    a.seq = 13;
    a.e[0].damage = 2;
    a.e[0].pos[0] = 10;
    a.count = 2;
    a.e[1].hash = 42;
    a.e[1].damage = 19;
    CHECK(s2a_coop_enemy_update(&w, 1, 22, &a, 500) == S2A_COOP_ENEMY_NEW_SAMPLE,
          "迟到包只更新新怪，包头时钟不回退");
    CHECK(s2a_coop_enemy_view(r, 0, 500, &e, &at) && e.damage == 10 && e.pos[0] == 16 && at == 200,
          "迟到和重复均不覆盖或续期");
    CHECK(s2a_coop_enemy_view(s2a_coop_enemy_find(&w, 42), 0, 500, &e, &at) &&
          e.damage == 19 && at == 500, "迟到包中没见过的另一只怪可以接收");
    s2a_coop_enemy_bind(&w, 0, 100);
    s2a_coop_enemy_packet host = b;
    host.session = 100;
    host.e[0].damage = 2;
    s2a_coop_enemy_update(&w, 0, 22, &host, 550);
    CHECK(s2a_coop_enemy_view(r, 0, 550, &e, NULL) && e.damage == 10, "房主排除本机 2");
    CHECK(s2a_coop_enemy_view(r, 1, 550, &e, NULL) && e.damage == 5 &&
          (e.flags & S2A_COOP_ENEMY_GUEST_RUNS) && !(e.flags & S2A_COOP_ENEMY_POS), "甲排除本机 7，保留主控");
    CHECK(s2a_coop_enemy_view(r, 2, 550, &e, NULL) && e.damage == 9 && e.pos[0] == 16, "乙排除本机 3，跟随甲");

    b.seq++;
    s2a_coop_enemy_update(&w, 2, 22, &b, 999000200);
    CHECK(s2a_coop_enemy_view(r, 0, 1000000199, &e, &at) && (e.flags & S2A_COOP_ENEMY_POS) &&
          e.pos[0] == 16 && at == 200, "过期前 1 ns 仍使用主控位置和原时间");
    CHECK(s2a_coop_enemy_view(r, 0, 1000000200, &e, NULL) && !(e.flags & S2A_COOP_ENEMY_POS) &&
          e.damage == 10, "1000 ms 到期，观察者不能续期，累计伤害仍在");
    s2a_coop_enemy_bind(&w, 1, 103);
    CHECK(!s2a_coop_enemy_update(&w, 1, 22, &a, 1000000600), "已离席会话失效");
    CHECK(s2a_coop_enemy_view(r, 0, 1000000600, &e, NULL) && e.damage == 10 && !(e.flags & S2A_COOP_ENEMY_POS),
          "离席保留伤害并失去控制权");
    a.session = 103;
    CHECK(!s2a_coop_enemy_update(&w, 1, 23, &a, 1000000700), "异区不混入");
    s2a_coop_enemy_reset(&w, 22, 8);
    s2a_coop_enemy_bind(&w, 1, 103);
    CHECK(!s2a_coop_enemy_update(&w, 1, 22, &a, 800) && !s2a_coop_enemy_find(&w, 41), "换代清空，旧代不回流");
    a.generation = 8;
    a.seq = UINT32_MAX;
    s2a_coop_enemy_update(&w, 1, 22, &a, 900);
    a.seq = 0;
    a.e[0].damage = 5;
    s2a_coop_enemy_update(&w, 1, 22, &a, 1000);
    CHECK(s2a_coop_enemy_view(s2a_coop_enemy_find(&w, 41), 0, 1000, &e, &at) && e.damage == 5 && at == 1000,
          "序号回绕后继续接收");
}

int main(void) {
    test_spawn();
    test_capacity();
    test_reconnect();
    test_sources(0);
    test_sources(1);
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
