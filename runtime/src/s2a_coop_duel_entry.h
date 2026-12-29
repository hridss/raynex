// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D4 决斗会话入口：把规则（s2a_coop_duel）/ 房主裁决（s2a_coop_duel_host）/ 姿态裁决（duel_arbiter）/
// 独立 UDP 承载（RXD1，默认 47001）串成一个可运行会话；设置/界面按配置 duel=1 进入。
// 与 SW129 房间完全分离：只用独立 fd 收发 RXD1，不碰 s2a_coop_net 的 47000 会话，也不发任何 SW* 包。
// 真机画面/菜单入口未接（见 docs 16），本模块只提供会话驱动与状态读取。
#ifndef S2A_COOP_DUEL_ENTRY_H
#define S2A_COOP_DUEL_ENTRY_H

#include <netinet/in.h>
#include <stdint.h>

#include "s2a_coop_duel.h"
#include "s2a_coop_duel_arbiter.h"
#include "s2a_coop_duel_host.h"
#include "s2a_coop_duel_proto.h"
#include "s2a_coop_duel_ui.h"

enum { S2A_DUEL_ENTRY_HOST = 0, S2A_DUEL_ENTRY_GUEST = 1 };

typedef struct {
    int active, role;
    int fd;
    struct sockaddr_in peer;
    uint16_t local_port, peer_port;
    uint64_t room_gen;
    uint32_t match_id, rules_gen, seq;
    int ids_adopted;   // C1：访客已从房主 HELLO 对齐房间代号与比赛编号（房主侧恒为 1）
    int resync_sent;   // C1：对齐后请房主重发一次房规与准备（对齐前发来的帧已被丢弃）
    uint32_t rx_early; // C1：对齐前收到的帧（正常握手竞态，不计入非法帧）
    s2a_duel_cfg cfg;
    s2a_coop_duel_host host;
    s2a_coop_duel_arbiter arb;
    // 房主发送状态
    int rules_sent, ready_sent, start_sent;
    uint32_t last_score_rev;
    uint64_t last_end_ms;
    // 客侧镜像
    int ready_echoed, start_seen, ended, last_ack_type;
    uint32_t start_tick, deadline_tick, peer_seq;
    // 最近状态/计数
    s2a_coop_duel_ui_state ui;
    uint32_t tx_frames, rx_frames, rx_bad;
    uint64_t last_rx_ms, last_hello_ms;
} s2a_coop_duel_entry;

// 打开会话：绑定 local_port（0 = 系统分配），记录对端/房间/比赛号。成功返回 1。
int s2a_coop_duel_entry_open(s2a_coop_duel_entry *e, int role, uint32_t peer_ip_be, uint16_t peer_port,
                             uint16_t local_port, uint64_t room_gen, uint32_t match_id, uint32_t rules_gen);
void s2a_coop_duel_entry_close(s2a_coop_duel_entry *e);
// 推进一帧：收发、控制状态机、房主结算与重发。
void s2a_coop_duel_entry_tick(s2a_coop_duel_entry *e, uint64_t now_ms);
// C2 访客上报自机接触（guarded=1 表示被格挡）：发给房主排队；只在 FIGHT 阶段、返回 1 表示已发出。
int s2a_coop_duel_entry_report_contact(s2a_coop_duel_entry *e, int attacker, int target, int guarded,
                                      uint32_t instance, uint64_t now_ms);
// 房主注入一次接触（attacker/target 0..1，guarded=1 表示盾牌格挡）；返回 1 入队。客侧返回 0。
int s2a_coop_duel_entry_contact(s2a_coop_duel_entry *e, int attacker, int target, int guarded, uint32_t instance,
                                uint64_t now_ms);
// 取当前界面状态（host：规则状态换算；guest：线格式镜像）；返回内部指针（下一次 tick 前有效）。
const s2a_coop_duel_ui_state *s2a_coop_duel_entry_ui(s2a_coop_duel_entry *e, uint64_t now_ms);
// 整场结束（host：MATCH_END/ABORTED；guest：收到 END 或 ABORT）。
int s2a_coop_duel_entry_done(const s2a_coop_duel_entry *e);

#endif
