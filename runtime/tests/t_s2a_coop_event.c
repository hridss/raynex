// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// SWCV 可靠事件单测：1024 B 包布局 / tag、128 队列 id、ACK 丢弃已确认项、按序接收与缺口、2 秒 ACK 窗口。
#include "../src/s2a_coop_event.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

static int refuse_event(const s2a_coop_event_item *item, void *ctx) {
    s2a_coop_event_link *link = ctx;
    CHECK(item->id == 2 && link->in_last == 1, "应用尝试保存时 ACK 仍在上一条");
    CHECK(link->out_count == 0, "入站受阻前已处理反向 ACK");
    return 0;
}

int main(void) {
    CHECK(sizeof(s2a_coop_event_item) == 124, "事件项 124 字节");
    CHECK(sizeof(s2a_coop_event_packet) == 1024, "事件包 1024 字节");
    CHECK(S2A_COOP_EVENT_WIRE == 1032, "带 tag 1032 字节");
    CHECK(offsetof(s2a_coop_event_packet, ack) == 8 && offsetof(s2a_coop_event_packet, session) == 16 &&
          offsetof(s2a_coop_event_packet, echo) == 24 && offsetof(s2a_coop_event_packet, e) == 32,
          "事件包头偏移");
    CHECK(offsetof(s2a_coop_event_item, type) == 4 && offsetof(s2a_coop_event_item, data) == 8, "事件项偏移");

    s2a_coop_key key, other;
    s2a_coop_key_from_code(&key, "123456");
    s2a_coop_key_from_code(&other, "654321");
    s2a_coop_event_link tx, rx;
    s2a_coop_event_link_reset(&tx);
    s2a_coop_event_link_reset(&rx);
    CHECK(tx.out_next_id == 1 && tx.in_last == 0, "复位：id 从 1、in_last 0");

    uint8_t payload[5] = {1, 2, 3, 4, 5};
    CHECK(s2a_coop_event_push(&tx, 0x0201, payload, 5) == 1, "压入事件 id1");
    CHECK(s2a_coop_event_push(&tx, 0x0007, NULL, 0) == 1, "压入空事件 id2");
    CHECK(tx.out_count == 2 && tx.out[0].id == 1 && tx.out[1].id == 2 && tx.out[0].type == 0x0201 &&
          tx.out[0].len == 5 && !memcmp(tx.out[0].data, payload, 5), "队列内容");
    CHECK(s2a_coop_event_push(&tx, 1, payload, 117) == 0, "超 116 字节拒绝");

    s2a_coop_event_packet p;
    CHECK(s2a_coop_event_prepare(&tx, &p, 0x1111, 0x2222, 100) == 1, "有待发事件 → 该发");
    CHECK(p.count == 2 && p.ack == 0 && p.session == 0x1111 && p.echo == 0x2222 && p.e[0].id == 1, "事件包内容");
    uint8_t wire[S2A_COOP_EVENT_WIRE];
    CHECK(s2a_coop_event_build(&key, &p, wire) == 1032, "编出 1032 字节");
    CHECK(wire[0] == 'S' && wire[1] == 'W' && wire[2] == 'C' && wire[3] == 'V' && wire[4] == S2A_COOP_VERSION &&
          wire[5] == 2, "magic SWCV / version / count");
    s2a_coop_event_packet q;
    CHECK(s2a_coop_event_parse(&key, wire, sizeof wire, &q) == 1 && q.count == 2 && q.e[0].id == 1, "解析回读");
    CHECK(s2a_coop_event_parse(&other, wire, sizeof wire, &q) == 0, "别的 join code 拒绝");
    wire[100] ^= 1;
    CHECK(s2a_coop_event_parse(&key, wire, sizeof wire, &q) == 0, "正文被改拒绝");
    wire[100] ^= 1;
    CHECK(s2a_coop_event_parse(&key, wire, sizeof wire - 1, &q) == 0, "截断拒绝");

    // 接收：按序收；重复/旧 id 跳过；缺口等待
    s2a_coop_event_item got[S2A_COOP_EVENT_QUEUE];
    CHECK(s2a_coop_event_take(&rx, &p, 1000, got, 128) == 2, "按序收 2 条");
    CHECK(rx.in_last == 2 && got[0].id == 1 && got[0].type == 0x0201 && got[1].id == 2, "收到内容");
    CHECK(rx.ack_until_ns == 1000 + S2A_COOP_EVENT_ACK_NS, "非空事件开启 2 秒 ACK 窗口");
    CHECK(s2a_coop_event_take(&rx, &p, 1001, got, 128) == 0, "重复包不重复收");
    // 对端缺 id3 直接发 id4 → 缺口不收
    s2a_coop_event_packet gap;
    memset(&gap, 0, sizeof gap);
    gap.magic = S2A_COOP_EVENT_MAGIC; gap.version = 129; gap.count = 1;
    gap.e[0].id = 4; gap.e[0].type = 9; gap.e[0].len = 1; gap.e[0].data[0] = 0xAA;
    CHECK(s2a_coop_event_take(&rx, &gap, 1002, got, 128) == 0 && rx.in_last == 2, "缺口（id4 先到）不推进");

    // 发送端收到对端 ACK=1：只丢 id1，id2 还在；ack_until 让空包也发
    s2a_coop_event_packet ack;
    memset(&ack, 0, sizeof ack);
    ack.magic = S2A_COOP_EVENT_MAGIC; ack.version = 129; ack.ack = 1; ack.count = 0;
    s2a_coop_event_take(&tx, &ack, 2000, got, 128);
    CHECK(tx.out_count == 1 && tx.out[0].id == 2, "ACK=1 丢掉 id1");

    // 同一条双向链：发送方暂时丢掉 ACK 后重发旧包，接收方去重；ACK 到达后只清对应方向的 out。
    s2a_coop_event_link bi, peer;
    s2a_coop_event_link_reset(&bi);
    s2a_coop_event_link_reset(&peer);
    for (int i = 0; i < 9; i++) CHECK(s2a_coop_event_push(&bi, (uint16_t)(0x30 + i), NULL, 0) == 1, "双向链压入");
    CHECK(s2a_coop_event_prepare(&bi, &p, 1, 2, 3000) == 1 && p.count == 8 && p.e[0].id == 1 && p.e[7].id == 8,
          "双向链首包 8 条");
    CHECK(s2a_coop_event_take(&peer, &p, 3001, got, 128) == 8, "双向链首包收到 8 条");
    CHECK(s2a_coop_event_take(&peer, &p, 3002, got, 128) == 0 && peer.in_last == 8, "ACK 丢失时重复包不重复收");
    CHECK(s2a_coop_event_prepare(&bi, &p, 1, 2, 3003) == 1 && p.e[0].id == 1, "ACK 丢失时重发队首");
    CHECK(s2a_coop_event_take(&peer, &p, 3004, got, 128) == 0, "重发包仍去重");
    CHECK(s2a_coop_event_prepare(&peer, &ack, 2, 1, 3005) == 1 && ack.count == 0 && ack.ack == 8,
          "双向链生成 ACK=8");
    CHECK(s2a_coop_event_take(&bi, &ack, 3006, got, 128) == 0 && bi.out_count == 1 && bi.out[0].id == 9,
          "双向链 ACK=8 只清前 8 条");
    CHECK(s2a_coop_event_prepare(&bi, &p, 1, 2, 3007) == 1 && p.count == 1 && p.e[0].id == 9,
          "双向链发最后一条");
    CHECK(s2a_coop_event_take(&peer, &p, 3008, got, 128) == 1 && peer.in_last == 9, "双向链收最后一条");
    CHECK(s2a_coop_event_prepare(&peer, &ack, 2, 1, 3009) == 1 && ack.ack == 9, "双向链生成 ACK=9");
    CHECK(s2a_coop_event_take(&bi, &ack, 3010, got, 128) == 0 && bi.out_count == 0, "双向链最终清空");
    CHECK(s2a_coop_event_take(&bi, &ack, 3011, got, 128) == 0 && bi.out_count == 0, "重复 ACK 不改变队列");

    // 同一席位换会话时必须复位两方向的序号和待发项，不能把旧会话的事件带给新访客。
    CHECK(s2a_coop_event_push(&bi, 0x60, NULL, 0) == 1 && bi.out[0].id == 10, "复用前保留旧会话事件");
    bi.in_last = 7;
    s2a_coop_event_link_reset(&bi);
    CHECK(bi.out_count == 0 && bi.out_next_id == 1 && bi.in_last == 0 && bi.ack_until_ns == 0,
          "换会话复位双向链");
    CHECK(s2a_coop_event_push(&bi, 0x61, NULL, 0) == 1 && bi.out[0].id == 1, "新会话从序号 1 开始");

    // 空 ACK 不续 ACK 窗口；ack_until 在 prepare 里决定是否该发
    s2a_coop_event_link fresh;
    s2a_coop_event_link_reset(&fresh);
    CHECK(s2a_coop_event_prepare(&fresh, &p, 1, 2, 5) == 0, "无事件、无窗口 → 不发");
    fresh.ack_until_ns = 1000;
    CHECK(s2a_coop_event_prepare(&fresh, &p, 1, 2, 999) == 1 && p.count == 0 && p.ack == 0, "ACK 窗口内发空 ACK");
    CHECK(s2a_coop_event_prepare(&fresh, &p, 1, 2, 1000) == 0, "窗口过期不发");
    // 队列容量 128：填满后拒绝
    s2a_coop_event_link full;
    s2a_coop_event_link_reset(&full);
    for (int i = 0; i < 128; i++) CHECK(s2a_coop_event_push(&full, (uint16_t)i, NULL, 0) == 1, "压满 128");
    CHECK(s2a_coop_event_push(&full, 1, NULL, 0) == 0, "第 129 条拒绝");
    CHECK(s2a_coop_event_prepare(&full, &p, 1, 2, 1) == 1 && p.count == 8 && p.e[0].id == 1 && p.e[7].id == 8,
          "每包最多 8 条最旧事件");
    // 接收队列满（cap=1）：只收 1 条、不推进第二条
    s2a_coop_event_link r2;
    s2a_coop_event_link_reset(&r2);
    s2a_coop_event_packet two;
    memset(&two, 0, sizeof two);
    two.magic = S2A_COOP_EVENT_MAGIC; two.version = 129; two.count = 2;
    two.e[0].id = 1; two.e[1].id = 2;
    CHECK(s2a_coop_event_take(&r2, &two, 10, got, 1) == 1 && r2.in_last == 1, "接收满：收 1 条即停");
    CHECK(s2a_coop_event_push(&r2, 1, NULL, 0), "反向排队 1 条");
    two.ack = 1;
    for (int i = 0; i < 10; i++) {
        CHECK(!s2a_coop_event_receive(&r2, &two, 11 + i, refuse_event, &r2), "连续满队列不确认第 2 条");
        CHECK(s2a_coop_event_prepare(&r2, &ack, 1, 2, 12 + i) && ack.ack == 1 && !ack.count,
              "反向清空，仍只回 ACK=1");
    }
    CHECK(s2a_coop_event_take(&r2, &two, 22, got, 1) == 1 && r2.in_last == 2 && got[0].id == 2,
          "腾出一格后仅补收第 2 条");
    CHECK(!s2a_coop_event_take(&r2, &two, 23, got, 1), "补收后重发不重复交付");
    if (fails) { printf("✗ t_s2a_coop_event：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_event\n");
    return 0;
}
