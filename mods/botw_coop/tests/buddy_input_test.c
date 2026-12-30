// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "../buddy_input.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    coop_hud h = {.room=15, .area=42, .owner=123, .scale=1, .full_map=1, .count=2,
        .arrows={{.id=0,.x=10,.seat={100,50,"Host"}}, {.id=7,.x=24,.seat={107,51,"Guest"}}}};
    coop_buddy_request q;
    assert(coop_map_hit(&h, -10, 0) == 0);
    assert(coop_map_hit(&h, -9.99f, 0) == 1);
    assert(coop_map_hit(&h, 24, 20) == 0);
    assert(coop_map_hit(&h, 36, 16) == 0);
    assert(coop_map_hit(&h, 18, 0) == 2);
    assert(!coop_map_hit(&h, NAN, 0));
    h.choice = 2;
    coop_buddy_sync(&h, 0);
    assert(!h.choice); // 旧宿主不显示不可用的操作
    assert(coop_buddy_buttons(1, 1) == 1);
    h.choice = 2;
    coop_buddy_sync(&h, 0);
    assert(coop_buddy_buttons(1, 2) == 1); // 按住 A 才移入
    coop_buddy_drawn(&h);
    assert(coop_buddy_buttons(1, 3) == 1);
    assert(coop_buddy_buttons(0, 4) == 0);
    h.choice = 1;
    coop_buddy_sync(&h, 0); // 下一帧已生成，屏幕上仍是 7 号
    assert(coop_buddy_buttons(5, 5) == 6);
    assert(coop_buddy_pending(&q, 1) && q.id == 7 && q.room == 15 && q.seat.joined_ns == 51);
    assert(coop_buddy_buttons(1, 200000004) == 2);
    assert(coop_buddy_buttons(1, 200000005) == 0);
    assert(coop_buddy_pending(&q, 0) && q.at == 5);
    coop_buddy_clear();
    assert(coop_buddy_buttons(1, 300000000) == 0 && !coop_buddy_pending(&q, 0));
    coop_buddy_buttons(0, 300000001);
    coop_buddy_sync(&h, 0);
    coop_buddy_drawn(&h);
    assert(coop_buddy_buttons(1, 300000002) == 2);
    assert(coop_buddy_buttons(0, 300000003) == 2);
    // 关图动画中松开又按 A，不能同时进入游戏的图章菜单。手按 B 仍能撤回。
    assert(coop_buddy_buttons(1, 300000004) == 2);
    assert(coop_buddy_pending(&q, 1) && q.at == 300000002);
    assert(coop_buddy_buttons(2, 300000005) == 2);
    assert(!coop_buddy_pending(&q, 1) && !coop_buddy_buttons(0, 300000006));
    coop_buddy_sync(&h, 0);
    coop_buddy_drawn(&h);
    assert(coop_buddy_buttons(3, 300000007) == 3 && !coop_buddy_pending(&q, 1));
    coop_buddy_buttons(0, 300000008);
    coop_buddy_sync(&h, 0);
    coop_buddy_drawn(&h);
    h.arrows[0].seat.joined_ns++;
    coop_buddy_sync(&h, 0);
    assert(coop_buddy_buttons(1, 400000000) == 1);
    coop_buddy_buttons(0, 400000001);
    coop_buddy_drawn(&h);
    coop_hud empty = {0};
    coop_buddy_sync(&empty, 0);
    coop_buddy_drawn(&h); // 退出后才完成的旧帧
    assert(coop_buddy_buttons(1, 400000002) == 1);
    assert(!coop_buddy_pending(&q, 0));
    coop_buddy_buttons(0, 400000003);
    h.full_map = 0;
    h.count = h.choice = 0;
    coop_buddy_sync(&h, 1);
    coop_buddy_drawn(&h);
    assert(coop_buddy_buttons(768, 500000000) == 0);
    coop_buddy_buttons(0, 500000001);
    coop_buddy_sync(&h, 1);
    assert(h.menu == 2);
    coop_buddy_drawn(&h);
    assert(!coop_buddy_buttons(4, 500000002));
    coop_buddy_buttons(0, 500000003);
    coop_buddy_sync(&h, 1);
    assert(h.disabled);
    coop_hud disabled_map = {.room=15, .area=42, .owner=123, .full_map=1, .choice=1, .count=1,
        .arrows={{.id=7, .seat={107,51,"Guest"}}}};
    assert(!coop_buddy_buttons(1, 500000004) && !coop_buddy_pending(&q, 1));
    coop_buddy_buttons(0, 500000005);
    coop_buddy_sync(&disabled_map, 0);
    coop_buddy_drawn(&disabled_map);
    assert(!disabled_map.choice && disabled_map.count == 1 && coop_buddy_buttons(1, 500000005) == 1);
    coop_buddy_buttons(0, 500000005);
    coop_buddy_sync(&h, 1);
    coop_buddy_drawn(&h);
    assert(!coop_buddy_buttons(768, 500000005));
    coop_buddy_buttons(0, 500000005);
    coop_buddy_sync(&h, 1);
    coop_buddy_drawn(&h);
    coop_buddy_buttons(4, 500000006);
    coop_buddy_buttons(0, 500000007);
    coop_buddy_sync(&h, 1);
    coop_buddy_drawn(&h);
    assert(!h.disabled && coop_buddy_buttons(1, 500000008) == 2);
    assert(coop_buddy_pending(&q, 0) && q.id == -1);
    assert(coop_buddy_buttons(0, 500000009) == 0);
    coop_buddy_reset();
    assert(!coop_buddy_pending(&q, 0));
    puts("ok   M4 地图边界、显示帧锁定、按键边沿、席位复用、退出、菜单开关和最近队友");
}
