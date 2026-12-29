// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// E1 地图上的队友标识（参考 mapicon.inc）：世界坐标先经地图面板的「世界→地图」变换落到面板坐标，
// 再判目标是否在可视区内——区外贴到边缘并给出朝向。纯数学：不读游戏内存、不画图。
// 面板变换（行主序 3x4）由探针在真机上量出后传入；本模块不假定任何偏移。
#ifndef S2A_COOP_MAPVIEW_H
#define S2A_COOP_MAPVIEW_H

#ifdef __cplusplus
extern "C" {
#endif

// 世界坐标 → 地图面板坐标（out[2]）。m 为行主序 3x4：out = (m[0..2]·w + m[3], m[4..6]·w + m[7])。
// 返回 1 成功，0 输入无效（矩阵含非有限值 / 空指针）。
int s2a_coop_map_project(const float m[12], const float world[3], float out[2]);

// 箭头：本机与目标都在面板坐标里；half_w/half_h 是可视区半宽半高。
// 目标在区内 → 返回 1，out_x/out_y 为目标坐标，angle/dist 为目标相对本机的朝向与距离。
// 目标在区外 → 返回 0，out_x/out_y 为可视区边缘上的贴合点，angle 仍指向目标。
// 输入无效（半宽/半高 <= 0、非有限值）→ 返回 -1。
int s2a_coop_map_arrow(float me_x, float me_y, float tgt_x, float tgt_y, float half_w, float half_h, float *out_x,
                       float *out_y, float *angle, float *dist);

#ifdef __cplusplus
}
#endif

#endif
