// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// B2 跟随对端离开副本（COOP_EV_GATE_LEAVE 4）的目标点选择。纯逻辑：不读游戏内存、不算站点。
// 参考技能文档 gate.inc leave_follow 的三种落法：
//   1. 神兽内部（MainFieldDungeon/Remains*）没有出口电梯，落到该神兽的入口点，由终端的 A 走离开过场；
//   2. 本机已通过的神庙落到 DgnObj_GoalExit 出口台（站上去游戏自己问「离开？」）；
//   3. 其余落到 DgnObj_EntranceElevator 电梯上方 1.5 m（按 A 升上去）。
// 目标 actor 是否加载由调用方判断（has_exit / has_lift），这里只在有目标时给点。
#ifndef S2A_COOP_LEAVE_H
#define S2A_COOP_LEAVE_H

#ifdef __cplusplus
extern "C" {
#endif

enum {
    S2A_COOP_LEAVE_NONE = 0,   // 不动
    S2A_COOP_LEAVE_BEAST,      // 神兽入口点
    S2A_COOP_LEAVE_EXIT,       // 神庙出口台
    S2A_COOP_LEAVE_LIFT,       // 出口电梯
};

#define S2A_COOP_LEAVE_LIFT_UP 1.5f   // 站在电梯顶上：电梯模型原点在下沿
#define S2A_COOP_LEAVE_EXIT_UP 0.5f   // 出口台面中心

// 返回 S2A_COOP_LEAVE_*，并在 out 写目标点（NONE 时不写）。
int s2a_coop_leave_target(const char *area_name, int cleared, int has_exit, const float exit_pos[3],
                          int has_lift, const float lift_pos[3], float out[3]);

#ifdef __cplusplus
}
#endif

#endif
