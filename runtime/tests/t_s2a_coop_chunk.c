// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// SWCK 两片分片 / 重组单测（参考 0.7.7）：头部布局、756 B 两片、乱序 / 重复 / 错 tag / 越界 / 嵌套 / 槽淘汰。
#include "../src/s2a_coop_chunk.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    CHECK(sizeof(s2a_coop_chunk_rx) > 0, "重组器结构可用");
    s2a_coop_key key, other;
    s2a_coop_key_from_code(&key, "123456");
    s2a_coop_key_from_code(&other, "654321");
    uint8_t body[S2A_COOP_CHUNK_MAX], p0[1200], p1[1200], out[S2A_COOP_CHUNK_MAX];
    for (int i = 0; i < (int)sizeof body; i++) body[i] = (uint8_t)(i * 37 + 11);
    size_t n0 = s2a_coop_chunk_build(&key, body, 1464, 42, 0, p0, sizeof p0);
    size_t n1 = s2a_coop_chunk_build(&key, body, 1464, 42, 1, p1, sizeof p1);
    CHECK(n0 == 756 && n1 == 756, "1464 B 主体两片各 732 B 数据 → 线上各 756 B");
    CHECK(p0[0] == 'S' && p0[1] == 'W' && p0[2] == 'C' && p0[3] == 'K', "magic SWCK");
    CHECK(p0[4] == S2A_COOP_VERSION && p0[5] == 0 && p0[6] == 2 && p0[7] == 0, "version / part_idx / part_cnt / pad");
    CHECK(p0[8] == 42 && p0[12] == (uint8_t)(1464 & 0xff) && p0[13] == (uint8_t)(1464 >> 8), "msg_id / total_len");
    CHECK(p0[14] == (uint8_t)(732 & 0xff) && p0[15] == (uint8_t)(732 >> 8), "chunk_len");
    CHECK(s2a_coop_chunk_build(&key, body, 1464, 42, 2, p0, sizeof p0) == 0, "part 越界拒绝");
    CHECK(s2a_coop_chunk_build(&key, body, 0, 42, 0, p0, sizeof p0) == 0, "空主体拒绝");
    uint8_t big[S2A_COOP_CHUNK_MAX + 1];
    memset(big, 0, sizeof big);
    CHECK(s2a_coop_chunk_build(&key, big, sizeof big, 42, 0, p0, sizeof p0) == 0, "超过 1464 B 拒绝");
    n0 = s2a_coop_chunk_build(&key, body, 1464, 42, 0, p0, sizeof p0);

    s2a_coop_chunk_rx rx;
    s2a_coop_chunk_rx_reset(&rx);
    size_t ol = 0;
    CHECK(s2a_coop_chunk_feed(&rx, &key, p0, n0, 0x0a000001, 47000, 100, out, &ol) == 1, "单片只进槽，不完成");
    CHECK(s2a_coop_chunk_feed(&rx, &key, p1, n1, 0x0a000001, 47000, 200, out, &ol) == 2, "第二片拼齐");
    CHECK(ol == 1464 && !memcmp(out, body, 1464), "重组内容与主体逐字节一致");
    // 乱序 + 重复片
    CHECK(s2a_coop_chunk_feed(&rx, &key, p1, n1, 0x0a000001, 47000, 300, out, &ol) == 1, "后片先到");
    CHECK(s2a_coop_chunk_feed(&rx, &key, p1, n1, 0x0a000001, 47000, 301, out, &ol) == 1, "重复片不推进");
    CHECK(s2a_coop_chunk_feed(&rx, &key, p0, n0, 0x0a000001, 47000, 302, out, &ol) == 2 && ol == 1464 &&
          !memcmp(out, body, 1464), "重复后另一片到齐仍重组");
    // 错 tag / 错会话 / 错版本
    uint8_t bad[1200];
    memcpy(bad, p0, n0); bad[n0 - 1] ^= 1;
    CHECK(s2a_coop_chunk_feed(&rx, &key, bad, n0, 1, 2, 400, out, &ol) == 1, "tag 错丢弃");
    CHECK(s2a_coop_chunk_feed(&rx, &other, p0, n0, 1, 2, 400, out, &ol) == 1, "别的 join code 丢弃");
    // 长度越界 / 非 SWCK
    memcpy(bad, p0, n0); bad[12] = 0xC0; bad[13] = 0x05;   // total_len = 1472 > 1464（tag 重新算也没用：先校验 tag 后长度）
    CHECK(s2a_coop_chunk_feed(&rx, &key, bad, n0, 1, 2, 400, out, &ol) == 1, "非法 total_len 丢弃");
    CHECK(s2a_coop_chunk_feed(&rx, &key, body, 16, 1, 2, 400, out, &ol) == 0, "非 SWCK 返回 0 交回普通解析");
    // 嵌套：把完整 SWCK 当主体再包两片 → 拼齐后丢弃
    uint8_t nested[800];
    size_t a0 = s2a_coop_chunk_build(&key, p0, n0, 7, 0, nested, sizeof nested);
    uint8_t nested1[800];
    size_t a1 = s2a_coop_chunk_build(&key, p0, n0, 7, 1, nested1, sizeof nested1);
    s2a_coop_chunk_rx_reset(&rx);
    CHECK(s2a_coop_chunk_feed(&rx, &key, nested, a0, 9, 9, 1, out, &ol) == 1, "嵌套第一片");
    CHECK(s2a_coop_chunk_feed(&rx, &key, nested1, a1, 9, 9, 2, out, &ol) == 1, "嵌套拼齐丢弃（不返回 2）");
    // 槽满了淘汰最旧
    uint8_t parts[9][1200];
    size_t lens[9];
    for (int m = 0; m < 9; m++) lens[m] = s2a_coop_chunk_build(&key, body, 100, 1000 + m, 0, parts[m], sizeof parts[m]);
    s2a_coop_chunk_rx_reset(&rx);
    for (int m = 0; m < 8; m++)
        CHECK(s2a_coop_chunk_feed(&rx, &key, parts[m], lens[m], 9, 9, 10 + m, out, &ol) == 1, "8 个重组槽占满");
    CHECK(s2a_coop_chunk_feed(&rx, &key, parts[8], lens[8], 9, 9, 20, out, &ol) == 1, "第 9 条占最旧槽");
    uint8_t p0_0[1200], p1_0[1200];
    size_t p0n = s2a_coop_chunk_build(&key, body, 100, 1000, 0, p0_0, sizeof p0_0);
    size_t p1n = s2a_coop_chunk_build(&key, body, 100, 1000, 1, p1_0, sizeof p1_0);
    CHECK(s2a_coop_chunk_feed(&rx, &key, p1_0, p1n, 9, 9, 21, out, &ol) == 1, "被淘汰的 msg_id 后片重新开槽（只算一片）");
    CHECK(s2a_coop_chunk_feed(&rx, &key, p0_0, p0n, 9, 9, 22, out, &ol) == 2 && ol == 100 && !memcmp(out, body, 100),
          "被淘汰的 msg_id 两片重到后能拼齐");
    // 未拼齐槽寿命 2 秒：过期半包不与新半包拼错
    s2a_coop_chunk_rx_reset(&rx);
    uint8_t body2[300];
    for (int i = 0; i < (int)sizeof body2; i++) body2[i] = (uint8_t)(body[i] ^ 0x5a);
    size_t h0 = s2a_coop_chunk_build(&key, body, 300, 77, 0, p0, sizeof p0);
    size_t h1 = s2a_coop_chunk_build(&key, body2, 300, 77, 1, p1, sizeof p1);
    CHECK(s2a_coop_chunk_feed(&rx, &key, p0, h0, 5, 5, 1000, out, &ol) == 1, "旧半包进槽");
    CHECK(s2a_coop_chunk_feed(&rx, &key, p1, h1, 5, 5, 1000 + S2A_COOP_CHUNK_TTL_NS + 1, out, &ol) == 1,
          "超过 2 秒后旧半包作废（不与新半包拼齐）");
    size_t h0b = s2a_coop_chunk_build(&key, body2, 300, 77, 0, p0, sizeof p0);
    CHECK(s2a_coop_chunk_feed(&rx, &key, p0, h0b, 5, 5, 1000 + S2A_COOP_CHUNK_TTL_NS + 2, out, &ol) == 2 && ol == 300 &&
              !memcmp(out, body2, 300),
          "过期后同一 msg_id 重新两片拼齐且内容为新主体");
    // N5 自动 MTU 分片切换
    {
        s2a_coop_mtu m;
        s2a_coop_mtu_init(&m);
        int say = 0;
        CHECK(s2a_coop_mtu_want(&m, S2A_COOP_CHUNK_PAYLOAD, 2, 1000, &say) == 0, "<=1160 B 不分片");
        CHECK(s2a_coop_mtu_want(&m, 1200, 0, 1000, &say) == 0, "模式 0 关");
        CHECK(s2a_coop_mtu_want(&m, 1200, 1, 1000, &say) == 1, "模式 1 强制");
        s2a_coop_mtu_init(&m);
        CHECK(s2a_coop_mtu_want(&m, 1200, 2, 1000000000ull, &say) == 0 && say == 0, "自动：首次发送先不分片");
        CHECK(s2a_coop_mtu_want(&m, 1200, 2, 4000000000ull, &say) == 1 && say == 1, "2.5 s 无全尺寸包 → 切分片");
        CHECK(s2a_coop_mtu_want(&m, 1200, 2, 5000000000ull, &say) == 1 && say == 0, "已分片后不再重复报告");
        s2a_coop_mtu_rx(&m, 756, 0, 5200000000ull);
        CHECK(s2a_coop_mtu_want(&m, 1200, 2, 5400000000ull, &say) == 1, "小包不解锁");
        s2a_coop_mtu_rx(&m, 1472, 0, 5500000000ull);
        CHECK(s2a_coop_mtu_want(&m, 1200, 2, 5600000000ull, &say) == 0, "收到全尺寸包且对端未分片 → 关分片");
        s2a_coop_mtu_init(&m);
        s2a_coop_mtu_rx(&m, 1472, 0, 1000000000ull);
        int got = 0;
        for (uint64_t t = 1050000000ull; t < 8000000000ull; t += 50000000ull) {
            int s2 = 0;
            int r = s2a_coop_mtu_want(&m, 1200, 2, t, &s2);
            if (r) { got = 1; CHECK(s2 == 2, "中途停收 2.5 s → 切分片（原因 2）"); break; }
        }
        CHECK(got == 1, "中途停收最终切分片");
        s2a_coop_mtu_rx(&m, 756, 1, 7000000000ull);
        CHECK(m.peer_chunked == 1 && m.chunk_on == 1, "收到对端分片 → 保持分片");
        s2a_coop_mtu_rx(&m, 1472, 0, 7100000000ull);
        CHECK(m.chunk_on == 1, "对端仍在分片时收到全尺寸包也不关分片");
    }

    if (fails) { printf("✗ t_s2a_coop_chunk：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_chunk\n");
    return 0;
}
