// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#pragma once
#include "visuals.h"

typedef struct {
    uint64_t room, owner, at;
    uint32_t area;
    int id; // 只有房间菜单使用 -1
    coop_seat seat;
} coop_buddy_request;

// 游戏线程更新当前可操作的页面，绘制线程确认实际画出的目标，输入线程只排队。
void coop_buddy_sync(coop_hud *h, int inventory);
void coop_buddy_drawn(const coop_hud *h);
uint64_t coop_buddy_buttons(uint64_t buttons, uint64_t now_ns);
int coop_buddy_pending(coop_buddy_request *out, int paused);
void coop_buddy_allow_cancel(int enabled);
void coop_buddy_clear(void);
void coop_buddy_reset(void);
