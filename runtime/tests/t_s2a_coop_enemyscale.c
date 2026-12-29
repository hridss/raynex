// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// B6 敌人生命加成：按人数算百分比；已遇到的敌人换百分比时保留已受伤害、不低于 1。
#include "../src/s2a_coop_enemyscale.h"

#include <stdio.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

int main(void) {
    CHECK(s2a_coop_enemy_hp_pct(0, 3) == 100, "关闭时恒 100%");
    CHECK(s2a_coop_enemy_hp_pct(-5, 3) == 100, "负数按关闭");
    CHECK(s2a_coop_enemy_hp_pct(50, 1) == 100, "单人 100%");
    CHECK(s2a_coop_enemy_hp_pct(50, 2) == 150, "两人 150%");
    CHECK(s2a_coop_enemy_hp_pct(50, 3) == 200, "三人 200%");
    CHECK(s2a_coop_enemy_hp_pct(50, 99) == 450, "超过 8 人按 8 人算");
    CHECK(s2a_coop_enemy_hp_pct(1000, 2) == 500, "每人数值封顶 400");

    CHECK(s2a_coop_enemy_hp_rescale(10, 10, 10, 100, 150) == 15, "首次遇到：10 → 15");
    CHECK(s2a_coop_enemy_hp_rescale(10, 10, 15, 100, 150) == 20, "首次遇到且已是 150% 生命：再按 150% 校准 (15 + 5)");
    CHECK(s2a_coop_enemy_hp_rescale(10, 15, 12, 150, 150) == 12, "百分比没变原样返回");
    CHECK(s2a_coop_enemy_hp_rescale(10, 15, 12, 150, 200) == 17, "已受伤：12 → 17（保留 3 点伤害）");
    CHECK(s2a_coop_enemy_hp_rescale(10, 20, 5, 200, 100) == 1, "降回 100% 且伤害超上限：不低于 1");
    CHECK(s2a_coop_enemy_hp_rescale(0, 0, 5, 100, 150) == 5, "原始生命未知：不动");
    CHECK(s2a_coop_enemy_hp_rescale(10, 0, 0, 100, 150) == 0, "已死不动");
    CHECK(s2a_coop_enemy_hp_rescale(10, 0, 7, 0, 150) == 12, "base 为 0 按原始生命算（7 + 5）");

    if (fails) { printf("✗ t_s2a_coop_enemyscale：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_enemyscale\n");
    return 0;
}
