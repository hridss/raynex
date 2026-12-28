// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// co-op 本机快照纯值计算：角色矩阵 → yaw，相邻位置样本 → 平滑水平速度（参考 avatar.inc）。
#ifndef S2A_COOP_LOCAL_H
#define S2A_COOP_LOCAL_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    float pos[3];
    uint64_t at_ns;
    float ground;   // 平滑后的水平速度 m/s
    float vertical; // 平滑后的垂直速度 m/s
    int have;
} s2a_coop_track;

void s2a_coop_track_reset(s2a_coop_track *t);

// 参考矩阵布局下 yaw = atan2(m[2], m[0]) × 180/π。
float s2a_coop_yaw_from_matrix(const float m[12]);

// 采样一帧位置；首样本 / dt≤0 / 瞬移归零，之后每帧 old + 0.25 × (raw − old)。返回应发送的水平速度。
float s2a_coop_track_update(s2a_coop_track *t, const float pos[3], uint64_t now_ns);

// 参考 avatar.inc local_area：MainField 归为一个区；其他场景 "类型/名字"（各截 40 字节）。
// 返回文本的 CRC-32（zlib 口径），text 非空时写入用于日志的文本。
uint32_t s2a_coop_area_hash(const char *type, const char *name, char *text, size_t cap);

#endif
