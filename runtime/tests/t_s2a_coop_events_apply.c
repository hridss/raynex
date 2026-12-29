// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// W2/W7 接收事件汇聚：GONE 墓碑 / 敌人武器槽 / 倒地倒计时。
#include "../src/s2a_coop_events_apply.h"
#include "../src/s2a_coop_misc_events.h"
#include "../src/s2a_coop_obj_events.h"
#include "../src/s2a_coop_progev.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

static int test_gone_flag(const char *n, size_t cap) { (void)cap; return !strncmp(n, "MainField_", 10) && strlen(n) > 10; }
static int test_weapon_name(const char *n, size_t cap) { (void)cap; return !strncmp(n, "Weapon_", 7) && strlen(n) > 7; }

int main(void) {
    s2a_coop_worldev_set_name_validators(test_gone_flag, test_weapon_name);
    s2a_coop_events_apply a;
    s2a_coop_events_apply_init(&a, 4, 7);
    CHECK(a.gen == 7 && a.down.n == 4 && a.applied == 0, "初始化代次/席位");

    s2a_coop_gone g;
    memset(&g, 0, sizeof g);
    snprintf(g.flag, sizeof g.flag, "MainField_Enemy_A_1");
    uint8_t gb[S2A_COOP_GONE_SIZE];
    CHECK(s2a_coop_gone_encode(&g, gb) == 1, "编 GONE");
    CHECK(s2a_coop_events_apply_event(&a, S2A_COOP_EV_GONE, gb, sizeof gb, 0, 1000) == 1 &&
          a.applied == 1 && s2a_coop_gone_set_has(&a.gone, g.flag), "GONE 记入墓碑");
    CHECK(s2a_coop_events_apply_event(&a, S2A_COOP_EV_GONE, gb, sizeof gb, 0, 1000) == 0 && a.rejected == 1,
          "GONE 重复忽略");
    CHECK(s2a_coop_events_apply_event(&a, S2A_COOP_EV_GONE, gb, sizeof gb - 1, 0, 1000) == 0, "GONE 截短忽略");

    s2a_coop_enemy_weapon w;
    memset(&w, 0, sizeof w);
    w.hash = 0x12345678u; w.slot = 0;
    snprintf(w.name, sizeof w.name, "Weapon_Sword_001");
    uint8_t wb[S2A_COOP_ENEMY_WEAPON_SIZE];
    CHECK(s2a_coop_enemy_weapon_encode(&w, wb) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_ENEMY_WEAPON, wb, sizeof wb, 0, 1000) == 1,
          "敌人武器槽记入");
    const s2a_coop_enemy_weapon_slot *sl = s2a_coop_weapon_state_find(&a.weapons, w.hash);
    CHECK(sl && !strcmp(sl->name[0], "Weapon_Sword_001"), "武器槽内容");
    s2a_coop_enemy_weapon_rest r;
    memset(&r, 0, sizeof r);
    r.hash = w.hash; r.slot = 0; r.held = 0;
    snprintf(r.name, sizeof r.name, "Weapon_Sword_001");
    r.pos[0] = 1; r.rot[3] = 1;
    uint8_t rb[S2A_COOP_ENEMY_WEAPON_REST_SIZE];
    CHECK(s2a_coop_enemy_weapon_rest_encode(&r, rb) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_ENEMY_WEAPON_REST, rb, sizeof rb, 0, 1000) == 1 &&
          sl->loose == 1 && sl->loose_pos[0] == 1, "掉落姿态记入");

    s2a_coop_revive rv;
    memset(&rv, 0, sizeof rv);
    rv.what = S2A_COOP_REVIVE_EV_DOWNED; rv.seconds = 2;
    uint8_t vb[sizeof rv];
    CHECK(s2a_coop_revive_encode(&rv, vb) == 1, "编 REVIVE");
    CHECK(s2a_coop_events_apply_event(&a, S2A_COOP_EV_REVIVE, vb, sizeof vb, 2, 1000) == 1 &&
          s2a_coop_down_can_revive(&a.down, 2), "席位 2 倒地");
    CHECK(s2a_coop_events_apply_frame(&a, 2999) == 0, "未到点");
    CHECK(s2a_coop_events_apply_frame(&a, 3000) == 1 && a.down.p[2].dead, "到点死亡");

    // 换代次清空墓碑/武器槽，倒计时重新初始化
    s2a_coop_events_apply_generation(&a, 8);
    CHECK(a.gen == 8 && a.gone.n == 0 && a.weapons.n == 0 && a.down.n == 4, "换代次清空");
    CHECK(s2a_coop_gone_set_apply(&a.gone, 7, &g) == 0, "旧代次 GONE 不写回");
    CHECK(s2a_coop_events_apply_event(&a, 99, gb, sizeof gb, 0, 0) == 0, "未知事件忽略");
    CHECK(s2a_coop_events_apply_event(&a, S2A_COOP_EV_GONE, gb, sizeof gb, 0, 0) == 1,
          "新代次 GONE 重新记入");

    // W6 进度 / 机关幂等键：同一故事 / 塔 / 开关 / 呀哈哈重复不再应用；换代次清空
    s2a_coop_story st;
    memset(&st, 0, sizeof st);
    snprintf(st.flow, sizeof st.flow, "Demo040_0");
    snprintf(st.entry, sizeof st.entry, "EnemyKillAll");
    st.pos[0] = 1; st.area = 7;
    uint8_t sb[sizeof st];
    CHECK(s2a_coop_story_encode(&st, sb) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_STORY, sb, sizeof sb, 0, 1000) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_STORY, sb, sizeof sb, 0, 1000) == 0, "STORY 只应用一次");
    s2a_coop_switch sw;
    memset(&sw, 0, sizeof sw);
    sw.hash = 0x55u; sw.area = 7; sw.on = 1;
    uint8_t swb[sizeof sw];
    CHECK(s2a_coop_switch_encode(&sw, swb) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_SWITCH, swb, sizeof swb, 0, 1000) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_SWITCH, swb, sizeof swb, 0, 1000) == 0, "SWITCH 同状态只应用一次");
    sw.on = 0;
    CHECK(s2a_coop_switch_encode(&sw, swb) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_SWITCH, swb, sizeof swb, 0, 1000) == 1, "SWITCH 状态变化可应用");
    s2a_coop_korok kr;
    memset(&kr, 0, sizeof kr);
    kr.hashid = 0x1234; kr.area = 7; kr.kind = S2A_COOP_KOROK_APPEAR;
    uint8_t kb[sizeof kr];
    CHECK(s2a_coop_korok_encode(&kr, kb) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_KOROK, kb, sizeof kb, 0, 1000) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_KOROK, kb, sizeof kb, 0, 1000) == 0, "KOROK 只应用一次");
    CHECK(s2a_coop_prog_state_has(&a.prog, "story:Demo040_0/EnemyKillAll"), "STORY 键在表中");
    s2a_coop_events_apply_generation(&a, 9);
    CHECK(a.prog.n == 0 && !s2a_coop_prog_state_has(&a.prog, "story:Demo040_0/EnemyKillAll"), "换代次清空进度键");
    CHECK(s2a_coop_events_apply_event(&a, S2A_COOP_EV_STORY, sb, sizeof sb, 0, 1000) == 1, "新代次同一故事可再应用");

    // W3 终态事件也走同一幂等键：掉落消失 / 树倒 / 冰柱 / 果实被取 / 捕捉生物 / 动物消失
    s2a_coop_drop_gone dg;
    memset(&dg, 0, sizeof dg);
    dg.id = S2A_COOP_DROP_ID | 5; dg.reason = S2A_COOP_DROP_PICKED;
    uint8_t dgb[sizeof dg];
    CHECK(s2a_coop_drop_gone_encode(&dg, dgb) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_DROP_GONE, dgb, sizeof dgb, 0, 1000) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_DROP_GONE, dgb, sizeof dgb, 0, 1000) == 0,
          "DROP_GONE 只应用一次");
    s2a_coop_tree tr;
    memset(&tr, 0, sizeof tr);
    tr.hash = 0x77; tr.area = 7; tr.instant = 1;
    uint8_t trb[sizeof tr];
    CHECK(s2a_coop_tree_encode(&tr, trb) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_TREE, trb, sizeof trb, 0, 1000) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_TREE, trb, sizeof trb, 0, 1000) == 0, "TREE 只应用一次");
    s2a_coop_critter cr;
    memset(&cr, 0, sizeof cr);
    cr.hash = 0x88; cr.area = 7; cr.pos[0] = 1;
    uint8_t crb[sizeof cr];
    CHECK(s2a_coop_critter_encode(&cr, crb) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_CRITTER, crb, sizeof crb, 0, 1000) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_CRITTER, crb, sizeof crb, 0, 1000) == 0, "CRITTER 只应用一次");
    s2a_coop_ice ice;
    memset(&ice, 0, sizeof ice);
    ice.id = S2A_COOP_ICE_ID | 3; ice.area = 7; ice.kind = S2A_COOP_ICE_GONE;
    uint8_t ib[sizeof ice];
    CHECK(s2a_coop_ice_encode(&ice, ib) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_ICE, ib, sizeof ib, 0, 1000) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_ICE, ib, sizeof ib, 0, 1000) == 0, "ICE GONE 只应用一次");
    s2a_coop_events_apply_generation(&a, 11);
    CHECK(a.prog.n == 0 && s2a_coop_events_apply_event(&a, S2A_COOP_EV_CRITTER, crb, sizeof crb, 0, 1000) == 1,
          "换代次后 W3 终态可再应用");

    // W5 敌方效果：光束同键更新、掉落雷击警告→命中更新、闪电同 at_ns 只应用一次
    s2a_coop_beam bm;
    memset(&bm, 0, sizeof bm);
    bm.hash = 0x11; bm.area = 7; bm.what = S2A_COOP_BEAM_SHOT; bm.kind = 0; bm.target = 1;
    bm.pos[0] = 1; bm.aim[0] = 1; bm.speed = 50;
    uint8_t bb[sizeof bm];
    CHECK(s2a_coop_beam_encode(&bm, bb) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_BEAM, bb, sizeof bb, 0, 1000) == 1 &&
          a.fx.beam_n == 1, "BEAM 记入");
    bm.speed = 60;
    CHECK(s2a_coop_beam_encode(&bm, bb) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_BEAM, bb, sizeof bb, 0, 1000) == 1 &&
          a.fx.beam_n == 1 && a.fx.beam[0].speed == 60, "同键光束更新不新增");
    s2a_coop_dropbolt db;
    memset(&db, 0, sizeof db);
    db.id = S2A_COOP_DROPBOLT_ID | 1; db.area = 7; db.what = S2A_COOP_DROPBOLT_WARN; db.warn = 2;
    uint8_t dbb[sizeof db];
    CHECK(s2a_coop_dropbolt_encode(&db, dbb) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_DROPBOLT, dbb, sizeof dbb, 0, 1000) == 1 &&
          a.fx.drop_n == 1 && a.fx.drop[0].what == 1, "DROPBOLT 警告");
    db.what = S2A_COOP_DROPBOLT_STRIKE; db.warn = 0;
    CHECK(s2a_coop_dropbolt_encode(&db, dbb) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_DROPBOLT, dbb, sizeof dbb, 0, 1000) == 1 &&
          a.fx.drop_n == 1 && a.fx.drop[0].what == 2, "同 id 雷击命中更新");
    s2a_coop_lightning li;
    memset(&li, 0, sizeof li);
    li.at_ns = 12345; li.area = 7; li.pos[0] = 1;
    uint8_t lb[sizeof li];
    CHECK(s2a_coop_lightning_encode(&li, lb) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_LIGHTNING, lb, sizeof lb, 0, 1000) == 1 &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_LIGHTNING, lb, sizeof lb, 0, 1000) == 0,
          "闪电同 at_ns 只应用一次");

    // W7 共享背包事件进入核账账本
    s2a_coop_sharedinv si;
    memset(&si, 0, sizeof si);
    si.kind = S2A_COOP_SINV_ITEM; si.delta = 5;
    snprintf(si.name, sizeof si.name, "Item_Fruit_A");
    uint8_t sib[S2A_COOP_SHAREDINV_SIZE];
    CHECK((s2a_coop_sharedinv_encode(&si, sib), 1) &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_SHAREDINV, sib, sizeof sib, 0, 1000) == 1 &&
          a.inv_n == 1 && a.inv[0].count == 5, "共享背包 +5");
    si.delta = -2;
    CHECK((s2a_coop_sharedinv_encode(&si, sib), 1) &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_SHAREDINV, sib, sizeof sib, 0, 1000) == 1 &&
          a.inv[0].count == 3, "共享背包 -2 → 3");
    memset(&si, 0, sizeof si);
    si.kind = S2A_COOP_SINV_RUPEE_FLOOR; si.delta = 100;
    CHECK((s2a_coop_sharedinv_encode(&si, sib), 1) &&
          s2a_coop_events_apply_event(&a, S2A_COOP_EV_SHAREDINV, sib, sizeof sib, 0, 1000) == 0,
          "非物品类不进物品账本");

    // W3：树受击剩余生命 + 地面掉落落地状态
    s2a_coop_tree_hit th;
    memset(&th, 0, sizeof th);
    th.hash = 0x4444; th.area = 7; th.life = 500; th.from[0] = 1; th.from[1] = 2;
    uint8_t thb[sizeof th];
    CHECK(s2a_coop_tree_hit_encode(&th, thb) == 1 &&
              s2a_coop_events_apply_event(&a, S2A_COOP_EV_TREE_HIT, thb, sizeof thb, 0, 1000) == 1 &&
              a.tree_hit_events == 1 && a.tree_n == 1 && a.trees[0].hash == 0x4444 && a.trees[0].life == 500,
          "TREE_HIT 落地");
    th.life = 300;
    CHECK(s2a_coop_tree_hit_encode(&th, thb) == 1 &&
              s2a_coop_events_apply_event(&a, S2A_COOP_EV_TREE_HIT, thb, sizeof thb, 0, 1000) == 1 &&
              a.tree_n == 1 && a.trees[0].life == 300, "TREE_HIT 同 hash 更新生命");
    s2a_coop_drop dr;
    memset(&dr, 0, sizeof dr);
    dr.id = 0x80000010u; dr.area = 7; dr.life = 300; snprintf(dr.name, sizeof dr.name, "Item_Fruit_A");
    dr.pos[0] = 1; dr.pos[1] = 2; dr.pos[2] = 3;
    uint8_t drb[sizeof dr];
    CHECK(s2a_coop_drop_encode(&dr, drb) == 1 &&
              s2a_coop_events_apply_event(&a, S2A_COOP_EV_DROP, drb, sizeof drb, 0, 1000) == 1 &&
              a.drop_events == 1 && a.drop_n == 1 && a.drops[0].id == 0x80000010u &&
              !strcmp(a.drops[0].name, "Item_Fruit_A"), "DROP 落地");
    s2a_coop_drop_gone dg2;
    memset(&dg2, 0, sizeof dg2);
    dg2.id = 0x80000010u; dg2.reason = S2A_COOP_DROP_PICKED;
    uint8_t dgb2[sizeof dg2];
    CHECK(s2a_coop_drop_gone_encode(&dg2, dgb2) == 1 &&
              s2a_coop_events_apply_event(&a, S2A_COOP_EV_DROP_GONE, dgb2, sizeof dgb2, 0, 1000) == 1 &&
              a.drop_n == 0 && s2a_coop_prog_state_has(&a.prog, "drop-gone:80000010"), "DROP_GONE 移除掉落并记键");
    s2a_coop_events_apply_generation(&a, 6);
    CHECK(a.tree_n == 0 && a.drop_n == 0, "换代次清空树/掉落表");

    // B1 EV_OBJ：松手按 hash 记一条，同一 hash 的 gone 覆盖同一条（不新增行）。
    {
        s2a_coop_obj_ev o;
        memset(&o, 0, sizeof o);
        o.hash = 0x777u; o.gen = 3; o.kind = S2A_COOP_OBJ_RELEASE; o.rot[3] = 1.0f;
        o.pos[0] = 4; o.pos[1] = 5; o.pos[2] = 6;
        uint8_t ob[sizeof o];
        CHECK(s2a_coop_obj_ev_encode(&o, ob) == 1 &&
                  s2a_coop_events_apply_event(&a, S2A_COOP_EV_OBJ, ob, sizeof ob, 0, 1000) == 1 &&
                  a.obj_n == 1 && a.objs[0].hash == 0x777u && a.objs[0].kind == S2A_COOP_OBJ_RELEASE &&
                  a.objs[0].gen == 3 && a.obj_events == 1,
              "EV_OBJ release 落地");
        o.kind = S2A_COOP_OBJ_GONE;
        o.gen = 4;
        CHECK(s2a_coop_obj_ev_encode(&o, ob) == 1 &&
                  s2a_coop_events_apply_event(&a, S2A_COOP_EV_OBJ, ob, sizeof ob, 0, 1001) == 1 &&
                  a.obj_n == 1 && a.objs[0].kind == S2A_COOP_OBJ_GONE && a.objs[0].gen == 4,
              "EV_OBJ gone 覆盖同一 hash");
        s2a_coop_obj_ev far = o;
        far.pad = S2A_COOP_OBJ_FAR_BREAK;
        far.kind = S2A_COOP_OBJ_GONE;
        uint8_t fb[sizeof far];
        CHECK(s2a_coop_obj_ev_encode(&far, fb) == 1 &&
                  s2a_coop_events_apply_event(&a, S2A_COOP_EV_OBJ, fb, sizeof fb, 0, 1002) == 1 &&
                  a.objs[0].far_break == 1,
              "EV_OBJ 大世界破坏（pad=1）落地并记下标记");
        s2a_coop_obj_ev bad = o;
        bad.pad = 2;
        uint8_t bb[sizeof bad];
        memcpy(bb, &bad, sizeof bad);
        CHECK(s2a_coop_events_apply_event(&a, S2A_COOP_EV_OBJ, bb, sizeof bb, 0, 1003) == 0, "EV_OBJ 非法 pad 丢弃");
    }

    if (fails) { printf("✗ t_s2a_coop_events_apply：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_events_apply\n");
    return 0;
}
