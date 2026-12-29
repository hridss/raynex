// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// B7 倒地 / 复活事件的发送时机（COOP_EV_REVIVE 39 的 DOWNED / UP 两种）。
// 参考 downed.inc：本机生命从有到无发一次 DOWNED（带允许复活的秒数），站起来后再发一次 UP；
// 读档 / 换区期间的 0 生命（还没加载好）不算倒地。纯逻辑，不读游戏内存。
#ifndef S2A_COOP_DEATH_H
#define S2A_COOP_DEATH_H

#ifdef __cplusplus
extern "C" {
#endif

enum {
    S2A_COOP_DEATH_NONE = 0,
    S2A_COOP_DEATH_DOWNED,   // 发 DOWNED
    S2A_COOP_DEATH_UP,       // 发 UP
};

// 倒地时要发哪种事件（参考 downed.inc 的四种房规）：0 关 → 不发（正常 Game Over）；
// 2 共享 → DIE（所有人一起死）；1 限时 / 3 限时单人 → DOWNED（带 30 秒窗口）；未知/越界 → 不发。
enum { S2A_COOP_DEATH_EV_NONE = 0, S2A_COOP_DEATH_EV_DOWNED, S2A_COOP_DEATH_EV_DIE };
#define S2A_COOP_DEATH_WINDOW_SECONDS 30
int s2a_coop_death_event(int revive_mode);

// sent_downed：本机是否已通告倒地（跨帧保存，由调用方持有）。
// life_now / prev_life：本机生命（四分之一心）；两者都 > 0 才算活着。
// 返回 S2A_COOP_DEATH_*；本函数会就地更新 *sent_downed。
int s2a_coop_death_step(int *sent_downed, int life_now, int prev_life);

#ifdef __cplusplus
}
#endif

#endif
