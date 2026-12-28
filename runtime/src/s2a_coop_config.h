// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// co-op 启动配置（<文档根>/coop.ini，启动器写；环境变量覆盖）：纯文本解析，不碰 socket / 游戏内存。
//   enabled=1 / 0   peer=<ip[:port]>   code=<房间码>   name=<昵称>
// 启动器 / 测试可以直接写这个文件；S2A_COOP_PEER / S2A_COOP_CODE / S2A_COOP_NAME 仍优先。
#ifndef S2A_COOP_CONFIG_H
#define S2A_COOP_CONFIG_H

#include <stddef.h>

typedef struct {
    int enabled;          // -1 没写、0 关、1 开
    char peer[128];       // "<ip>[:port]"
    char code[64];        // join code
    char name[24];        // 昵称（空 = 用缺省）
    // R3 逐项回退开关（1 开 / 0 关，缺省全开）：动作扩展、替身、友伤/受击、世界写入
    int actions, avatar, pvp, world;
    int duel;             // D 线独立决斗模式（duel=1；不进入 SW129 房间）
} s2a_coop_config;

// 解析成功返回 0；out 先清零（enabled = -1）。未知键忽略，值按字段长度截断。
int s2a_coop_config_parse(const char *text, s2a_coop_config *out);

// 统一解析一次（hook_boot 与网络层共用，参考 docs 16 配置与生命周期契约）：
// 文件候选 S2A_COOP_CONFIG > docs_coop_ini > HOME/Library/Application Support/Raynex/coop.ini；
// 非空 S2A_COOP_PEER / S2A_COOP_CODE / S2A_COOP_NAME 覆盖文件值。
// 返回 1 = 启用（enabled 不为 0 或显式环境 PEER）且 peer、code 齐全；0 = 关闭/未配置。
// src 非空时写入实际读取的文件路径（无文件时为空串）。
int s2a_coop_config_resolve(s2a_coop_config *out, const char *docs_coop_ini, char *src, size_t src_cap);

// 进程内只解析一次并缓存（首次调用传入文档根 coop.ini 路径，之后忽略）。
int s2a_coop_config_get(const char *docs_coop_ini, s2a_coop_config *out, char *src, size_t src_cap);

#endif
