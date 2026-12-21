// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
// 齿轮菜单最上面那一行「后台预热 35k/40k，约 N 秒」（#502）：预热清单还没编完、或首遇的管线还在后台编时才有，
//   全部编完且首遇在编为 0 就返回 nil（这一行消失，不留「完成」）。纯 Foundation，文案走 S2AL（RaynexHost 表）；
//   宿主单测 runtime/tests/t_warm_line.m 直接调。数从 graphics/nvn/gfx/nvn/nvn_warm.h 的 s2a_warm_progress 来（vpad.m 弱链接读）
#pragma once
#import <Foundation/Foundation.h>

// phase / total / done / rate 同 s2a_warm_state（phase：0 没清单 / 1 加载页 / 2 后台继续 / 3 全部完成）；firstPending = s2a_warm_state.pending_first（首遇已派到后台还没编完的支数）
NSString *s2a_warm_menu_line(int phase, long total, long done, double rate, long firstPending);
// 行数的短写：< 1000 原样；< 10000 一位小数的 k（1.5k，整千写 2k）；再大取整的 k。roundUp = 往上取（总数用：没编完时已完成数不会显示得和总数一样）
NSString *s2a_warm_count(long n, BOOL roundUp);
