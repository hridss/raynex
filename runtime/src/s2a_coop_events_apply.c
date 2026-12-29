// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_events_apply.h"

#include <string.h>

#include <stdio.h>

#include "s2a_coop_misc_events.h"
#include "s2a_coop_obj_events.h"
#include "s2a_coop_progev.h"

void s2a_coop_events_apply_init(s2a_coop_events_apply *a, int players, uint32_t gen) {
    if (!a) return;
    memset(a, 0, sizeof *a);
    a->gen = gen;
    s2a_coop_gone_set_init(&a->gone, gen);
    s2a_coop_weapon_state_init(&a->weapons, gen);
    s2a_coop_down_init(&a->down, players);
    s2a_coop_prog_state_init(&a->prog, gen);
    s2a_coop_fx_init(&a->fx);
    a->tree_n = 0;
    a->drop_n = 0;
    a->drop_next = 0;
}

void s2a_coop_events_apply_generation(s2a_coop_events_apply *a, uint32_t gen) {
    if (!a || a->gen == gen) return;
    a->gen = gen;
    s2a_coop_gone_set_generation(&a->gone, gen);
    s2a_coop_weapon_state_generation(&a->weapons, gen);
    s2a_coop_down_init(&a->down, a->down.n);
    s2a_coop_prog_state_generation(&a->prog, gen);
    s2a_coop_fx_init(&a->fx);
    a->tree_n = 0;
    a->drop_n = 0;
    a->drop_next = 0;
}

int s2a_coop_events_apply_event(s2a_coop_events_apply *a, uint16_t type, const uint8_t *data, size_t len, uint8_t from,
                                uint64_t now_ms) {
    if (!a || !data) return 0;
    a->last_type = type;
    int ok = 0;
    if (type == S2A_COOP_EV_GONE && len == S2A_COOP_GONE_SIZE) {
        s2a_coop_gone e;
        if (s2a_coop_gone_decode(data, len, &e)) ok = s2a_coop_gone_set_apply(&a->gone, a->gen, &e);
    } else if (type == S2A_COOP_EV_ENEMY_WEAPON && len == S2A_COOP_ENEMY_WEAPON_SIZE) {
        s2a_coop_enemy_weapon e;
        if (s2a_coop_enemy_weapon_decode(data, len, &e)) ok = s2a_coop_weapon_state_apply_weapon(&a->weapons, a->gen, &e);
    } else if (type == S2A_COOP_EV_ENEMY_WEAPON_REST && len == S2A_COOP_ENEMY_WEAPON_REST_SIZE) {
        s2a_coop_enemy_weapon_rest e;
        if (s2a_coop_enemy_weapon_rest_decode(data, len, &e)) ok = s2a_coop_weapon_state_apply_rest(&a->weapons, a->gen, &e);
    } else if (type == S2A_COOP_EV_DROP_GONE && len == sizeof(s2a_coop_drop_gone)) {
        s2a_coop_drop_gone e;
        char key[S2A_COOP_PROG_KEY];
        if (s2a_coop_drop_gone_decode(data, len, &e)) {
            for (int i = 0; i < a->drop_n; i++) {
                if (a->drops[i].id != e.id) continue;
                a->drops[i] = a->drops[a->drop_n - 1];
                a->drop_n--;
                break;
            }
            if (snprintf(key, sizeof key, "drop-gone:%08x", e.id) > 0) ok = s2a_coop_prog_state_mark(&a->prog, key);
        }
    } else if (type == S2A_COOP_EV_TREE_HIT && len == sizeof(s2a_coop_tree_hit)) {
        s2a_coop_tree_hit e;
        if (s2a_coop_tree_hit_decode(data, len, &e)) {
            a->tree_hit_events++;
            int k = -1;
            for (int i = 0; i < a->tree_n; i++)
                if (a->trees[i].hash == e.hash) { k = i; break; }
            if (k < 0 && a->tree_n < 16) k = a->tree_n++;
            if (k >= 0) {
                a->trees[k].hash = e.hash;
                a->trees[k].life = e.life;
            }
            ok = 1;
        }
    } else if (type == S2A_COOP_EV_DROP && len == sizeof(s2a_coop_drop)) {
        s2a_coop_drop e;
        if (s2a_coop_drop_decode(data, len, &e)) {
            a->drop_events++;
            int k = -1;
            for (int i = 0; i < a->drop_n; i++)
                if (a->drops[i].id == e.id) { k = i; break; }
            if (k < 0) {
                if (a->drop_n < 32) {
                    k = a->drop_n++;
                } else {
                    k = a->drop_next;
                    a->drop_next = (a->drop_next + 1) % 32;
                }
            }
            a->drops[k].id = e.id;
            a->drops[k].area = e.area;
            memcpy(a->drops[k].pos, e.pos, sizeof a->drops[k].pos);
            snprintf(a->drops[k].name, sizeof a->drops[k].name, "%s", e.name);
            ok = 1;
        }
    } else if (type == S2A_COOP_EV_OBJ && len == sizeof(s2a_coop_obj_ev)) {
        // B1 投放物：按 hash 记最后一次松手/碎掉。同 hash 覆盖，满了按环形替换最旧的一条。
        s2a_coop_obj_ev e;
        if (s2a_coop_obj_ev_decode(data, len, &e)) {
            int k = -1;
            for (int i = 0; i < a->obj_n; i++)
                if (a->objs[i].hash == e.hash) { k = i; break; }
            if (k < 0) {
                if (a->obj_n < (int)(sizeof a->objs / sizeof a->objs[0])) k = a->obj_n++;
                else k = a->obj_next++ % (int)(sizeof a->objs / sizeof a->objs[0]);
            }
            a->objs[k].hash = e.hash;
            a->objs[k].gen = e.gen;
            a->objs[k].kind = e.kind;
            a->objs[k].far_break = e.pad == S2A_COOP_OBJ_FAR_BREAK;
            memcpy(a->objs[k].pos, e.pos, sizeof a->objs[k].pos);
            memcpy(a->objs[k].rot, e.rot, sizeof a->objs[k].rot);
            memcpy(a->objs[k].vel, e.vel, sizeof a->objs[k].vel);
            a->obj_events++;
            ok = 1;
        }
    } else if (type == S2A_COOP_EV_TREE && len == sizeof(s2a_coop_tree)) {
        s2a_coop_tree e;
        char key[S2A_COOP_PROG_KEY];
        if (s2a_coop_tree_decode(data, len, &e) && snprintf(key, sizeof key, "tree:%08x", e.hash) > 0)
            ok = s2a_coop_prog_state_mark(&a->prog, key);
    } else if (type == S2A_COOP_EV_TRUNK && len == sizeof(s2a_coop_trunk)) {
        s2a_coop_trunk e;
        char key[S2A_COOP_PROG_KEY];
        if (s2a_coop_trunk_decode(data, len, &e) && (e.flags & S2A_COOP_TRUNK_GONE) &&
            snprintf(key, sizeof key, "trunk:%08x", e.hash) > 0)
            ok = s2a_coop_prog_state_mark(&a->prog, key);
    } else if (type == S2A_COOP_EV_ICE && len == sizeof(s2a_coop_ice)) {
        s2a_coop_ice e;
        char key[S2A_COOP_PROG_KEY];
        if (s2a_coop_ice_decode(data, len, &e) &&
            snprintf(key, sizeof key, "ice:%08x:%u", e.id, e.kind) > 0)
            ok = s2a_coop_prog_state_mark(&a->prog, key);
    } else if (type == S2A_COOP_EV_FRUIT && len == sizeof(s2a_coop_fruit)) {
        s2a_coop_fruit e;
        char key[S2A_COOP_PROG_KEY];
        if (s2a_coop_fruit_decode(data, len, &e) && snprintf(key, sizeof key, "fruit:%08x:%u", e.hash, e.kind) > 0)
            ok = s2a_coop_prog_state_mark(&a->prog, key);
    } else if (type == S2A_COOP_EV_CRITTER && len == sizeof(s2a_coop_critter)) {
        s2a_coop_critter e;
        char key[S2A_COOP_PROG_KEY];
        if (s2a_coop_critter_decode(data, len, &e) && snprintf(key, sizeof key, "critter:%08x", e.hash) > 0)
            ok = s2a_coop_prog_state_mark(&a->prog, key);
    } else if (type == S2A_COOP_EV_FAUNA_GONE && len == sizeof(s2a_coop_fauna_gone)) {
        s2a_coop_fauna_gone e;
        char key[S2A_COOP_PROG_KEY];
        if (s2a_coop_fauna_gone_decode(data, len, &e) && snprintf(key, sizeof key, "fauna-gone:%08x", e.id) > 0)
            ok = s2a_coop_prog_state_mark(&a->prog, key);
    } else if (type == S2A_COOP_EV_GATE_RIDE && len == sizeof(s2a_coop_gate_ride)) {
        s2a_coop_gate_ride e;
        char key[S2A_COOP_PROG_KEY];
        if (s2a_coop_gate_ride_decode(data, len, &e) && snprintf(key, sizeof key, "gate:%s", e.event) > 0)
            ok = s2a_coop_prog_state_mark(&a->prog, key);
    } else if (type == S2A_COOP_EV_GATE_LEAVE && len == sizeof(s2a_coop_gate_leave)) {
        s2a_coop_gate_leave e;
        char key[S2A_COOP_PROG_KEY];
        if (s2a_coop_gate_leave_decode(data, len, &e) && snprintf(key, sizeof key, "leave:%08x:%s", e.area, e.name) > 0)
            ok = s2a_coop_prog_state_mark(&a->prog, key);
    } else if ((type == S2A_COOP_EV_SWITCH || type == S2A_COOP_EV_SWITCH_HIT) && len == sizeof(s2a_coop_switch)) {
        s2a_coop_switch e;
        char key[S2A_COOP_PROG_KEY];
        if (s2a_coop_switch_decode(data, len, &e) &&
            snprintf(key, sizeof key, "%s:%08x:%u", type == S2A_COOP_EV_SWITCH ? "switch" : "switch-hit", e.hash, e.on) > 0)
            ok = s2a_coop_prog_state_mark(&a->prog, key);
    } else if (type == S2A_COOP_EV_STORY && len == sizeof(s2a_coop_story)) {
        s2a_coop_story e;
        char key[S2A_COOP_PROG_KEY];
        if (s2a_coop_story_decode(data, len, &e) && snprintf(key, sizeof key, "story:%s/%s", e.flow, e.entry) > 0)
            ok = s2a_coop_prog_state_mark(&a->prog, key);
    } else if (type == S2A_COOP_EV_CHEST_SHUT && len == sizeof(s2a_coop_chest_shut)) {
        s2a_coop_chest_shut e;
        char key[S2A_COOP_PROG_KEY];
        if (s2a_coop_chest_shut_decode(data, len, &e) && snprintf(key, sizeof key, "chest:%08x", e.hash) > 0)
            ok = s2a_coop_prog_state_mark(&a->prog, key);
    } else if (type == S2A_COOP_EV_SHRINE_RIDE && len == sizeof(s2a_coop_shrine_ride)) {
        s2a_coop_shrine_ride e;
        char key[S2A_COOP_PROG_KEY];
        if (s2a_coop_shrine_ride_decode(data, len, &e) && snprintf(key, sizeof key, "shrine-ride:%08x", e.hash) > 0)
            ok = s2a_coop_prog_state_mark(&a->prog, key);
    } else if (type == S2A_COOP_EV_SHRINE_DOOR && len == sizeof(s2a_coop_shrine_door)) {
        s2a_coop_shrine_door e;
        char key[S2A_COOP_PROG_KEY];
        if (s2a_coop_shrine_door_decode(data, len, &e) && snprintf(key, sizeof key, "shrine-door:%08x", e.dungeon) > 0)
            ok = s2a_coop_prog_state_mark(&a->prog, key);
    } else if (type == S2A_COOP_EV_KOROK && len == sizeof(s2a_coop_korok)) {
        s2a_coop_korok e;
        char key[S2A_COOP_PROG_KEY];
        if (s2a_coop_korok_decode(data, len, &e) && snprintf(key, sizeof key, "korok:%08x", e.hashid) > 0)
            ok = s2a_coop_prog_state_mark(&a->prog, key);
    } else if (type == S2A_COOP_EV_SHAREDINV && len == S2A_COOP_SHAREDINV_SIZE) {
        s2a_coop_sharedinv e;
        if (s2a_coop_sharedinv_decode(data, len, &e))
            ok = s2a_coop_inv_apply(a->inv, &a->inv_n, (int)(sizeof a->inv / sizeof a->inv[0]), &e);
    } else if (type == S2A_COOP_EV_BEAM && len == sizeof(s2a_coop_beam)) {
        s2a_coop_beam e;
        if (s2a_coop_beam_decode(data, len, &e)) {
            s2a_coop_fx_beam b = {e.hash, e.area, e.what, e.kind, e.target, {0}, {0}, 0};
            memcpy(b.pos, e.pos, sizeof b.pos);
            memcpy(b.aim, e.aim, sizeof b.aim);
            b.speed = e.speed;
            ok = s2a_coop_fx_beam_apply(&a->fx, &b);
        }
    } else if (type == S2A_COOP_EV_DROPBOLT && len == sizeof(s2a_coop_dropbolt)) {
        s2a_coop_dropbolt e;
        if (s2a_coop_dropbolt_decode(data, len, &e)) {
            s2a_coop_fx_drop d = {e.id, e.area, e.what, e.warn};
            ok = s2a_coop_fx_drop_apply(&a->fx, &d);
        }
    } else if (type == S2A_COOP_EV_LIGHTNING && len == sizeof(s2a_coop_lightning)) {
        s2a_coop_lightning e;
        if (s2a_coop_lightning_decode(data, len, &e)) {
            s2a_coop_fx_lightning l = {e.at_ns, e.area, {0}};
            memcpy(l.pos, e.pos, sizeof l.pos);
            ok = s2a_coop_fx_lightning_apply(&a->fx, &l);
        }
    } else if (type == S2A_COOP_EV_REVIVE && len == sizeof(s2a_coop_revive)) {
        s2a_coop_revive e;
        if (s2a_coop_revive_decode(data, len, &e)) ok = s2a_coop_down_apply(&a->down, &e, from, now_ms);
    }
    if (ok) a->applied++;
    else a->rejected++;
    return ok;
}

int s2a_coop_events_apply_frame(s2a_coop_events_apply *a, uint64_t now_ms) {
    return a ? s2a_coop_down_tick(&a->down, now_ms) : 0;
}
