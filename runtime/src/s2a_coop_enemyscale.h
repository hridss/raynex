// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// B6 多人时敌人生命的加成（参考 enemies.inc enemy_hp_pct / enemy_hp_scale）：
//   每多一名玩家按房主设定的百分比加生命（50：两人 150%，三人 200%）；已遇到的敌人跟随新百分比，保留已受伤害。
// 纯逻辑：不读游戏内存。生命写回由适配层按这里算出的目标值执行。
#ifndef S2A_COOP_ENEMYSCALE_H
#define S2A_COOP_ENEMYSCALE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define S2A_COOP_ENEMY_HP_PER_MAX 400   // 参考 COOP_ENEMY_HP_MAX
#define S2A_COOP_ENEMY_HP_LIFE_MAX 100000

// per = 房主设定的「每多一名玩家加百分之几」（<=0 关闭）；players = 本次会话最多的玩家数（含房主，>=1）。
// 返回百分比：per<=0 或 players<=1 时为 100。
unsigned s2a_coop_enemy_hp_pct(int per, int players);

// 已遇到的敌人按新百分比换算生命：raw = 游戏原始生命，base = 上次换算后的基础生命，hp = 当前生命，
// old_pct/new_pct = 换算前后的百分比。保留已受伤害（hp - base），不低于 1。new_pct == old_pct 时原样返回。
// base 为 0（首次遇到）时按 raw 处理。
int32_t s2a_coop_enemy_hp_rescale(int32_t raw, int32_t base, int32_t hp, int old_pct, int new_pct);

#ifdef __cplusplus
}
#endif

#endif
