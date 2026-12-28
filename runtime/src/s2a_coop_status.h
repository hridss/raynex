// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// 局内联机状态（U3 房间页 / 文件名：本人、队友、连接与同步状态），只读快照，不触发网络或游戏写入。
#ifndef S2A_COOP_STATUS_H
#define S2A_COOP_STATUS_H

#include <stdint.h>

typedef struct {
    int enabled;        // 配置启用且 socket 已开
    int host_mode;      // 本机开房
    int connected;      // 已确认对端（开房：至少 1 个访客；访客：已收到房主确认）
    int players;        // 本局人数（房主含自己；未连接 = 0）
    int host_running;   // 开房模式下会话机可用
    int peer_count;     // 已确认访客数（开房模式）
    int remote_age_ms;  // 对端 state 新鲜度；-1 未收到
    uint32_t area;      // 本机区域 CRC
    uint32_t remote_area;
    int same_area;      // 双方区域一致或未知按一致
} s2a_coop_status;

// 返回 1 已填；0 未启用/未初始化。任何线程可读；值来自网络层缓存。
int s2a_coop_net_status(s2a_coop_status *out);

#endif
