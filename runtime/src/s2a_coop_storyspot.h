// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// B4 共享过场的起始位置（COOP_EV_STORYREQ 51，参考 STORYSPOT）：对端在发 EV_STORY 前附上它的
// 起始矩阵（行主序 3x4，平移在 m[3]/m[7]/m[11]）。本机起同一段过场时用它，镜头和站位才对得上。
// 纯逻辑：只判断「用哪份矩阵」，不读游戏内存。
#ifndef S2A_COOP_STORYSPOT_H
#define S2A_COOP_STORYSPOT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define S2A_COOP_STORY_REQ_TTL_NS 10000000000ull   // 起始矩阵最多用 10 秒（场景在几秒内就会起）

// flow 为本机要起的过场名；req_flow/req_m/req_at_ns 是最近收到的起始矩阵与收到时间。
// 返回 1 并把 req_m 写进 out（同名且未过期、矩阵有限），0 表示调用方用自己的矩阵。
int s2a_coop_story_matrix(const char *flow, const char *req_flow, const float req_m[12], uint64_t req_at_ns,
                          uint64_t now_ns, float out[12]);

#ifdef __cplusplus
}
#endif

#endif
