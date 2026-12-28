// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// v3 面键定位：启动器请玩家按提示依次按下正上 / 正右 / 正下 / 正左四颗面键，宿主只认这四颗在苹果 GameController 里实际报的键名，
//   排出「任天堂位序 A B X Y 各读系统的哪颗键」，交给 runtime/src/pad.c 的 s2a_pad_face_order_set。
//   v2 按手柄类型猜苹果的键名排法（任天堂按键面字母、Xbox 按方位）；第三方壳、改造手柄、Boot Camp 中间层不保证按型号接名，
//   猜错就是 A/B、X/Y 对调或整体错位，而玩家按出来的方位不会错。
//
// 只做「量」与「存」这一小段纯状态：读玩家按的是哪颗键由宿主完成（macos/front_mac.m face_probe_sample）。
// 索引记在启动器写的 face-probe.json；一局量到完毕就停，之后每帧只做一次 int 比较。
#ifndef S2A_PAD_PROBE_H
#define S2A_PAD_PROBE_H

#include <stddef.h>
#include <stdint.h>

enum { S2A_FACE_PROBE_TOP = 0, S2A_FACE_PROBE_RIGHT, S2A_FACE_PROBE_BOTTOM, S2A_FACE_PROBE_LEFT, S2A_FACE_PROBE_DONE };

typedef struct {
    int on;                 // 1 = 启动器请玩家正在定位
    int step;               // 0 上、1 右、2 下、3 左、DONE
    int edge_key[4];        // 每个方位读到的系统键名（0..3 = Button A/B/X/Y），-1 = 还没读到
    uint64_t last_release_ns;   // 上一次读到按键后的时刻；同一颗键按住不放不算下一次读数
    uint64_t saved_at_ns;
} s2a_face_probe;

// 读路径（宿主每帧拿当前按下的面键 0..3 调）：按四步顺序推进，第四步读完写 s2a_pad_face_order_set 并进 DONE。
//   同一次按压只算一次（四颗键全部松开后才接受下一颗）；四颗里缺一颗或同一颗占了两格 → 作废本次定位、退回 v2 规则。
//   pressed = 当前按住的面键下标（0 = Button A …），n = 个数。返回 1 = 这一次推进了读数，0 = 没事发生
int s2a_face_probe_step(uint64_t now_ns, const int *pressed, int n);

// 启动器定位页：开局（重复调用不变步）、取消（回到 v2 规则）；now_ms 用单调时钟毫秒
void s2a_face_probe_begin(void);
void s2a_face_probe_cancel(void);
int s2a_face_probe_state(int *step, int edge_key[4]);   // 1 = 正在定位
// 持久化：启动器界面自己存（face-probe.json），宿主启动时读回来；只认存着的 face-probe 文件，不认包外路径
int s2a_face_probe_load(uint64_t now_ms, const char *json);   // 1 = 读到并采用
// 把四颗键的名字换成排列（同 s2a_pad_abxy_order 的写法：任天堂 A 东 / B 南 / X 北 / Y 西）；量不全返回 0
int s2a_face_probe_order(int out[4]);

#endif
