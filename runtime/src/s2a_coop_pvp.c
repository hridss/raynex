// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_coop_pvp.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdio.h>
#include "s2a_coop_anim.h"

static int finite12(const float m[12]) {
    for (int i = 0; i < 12; i++) if (!isfinite(m[i])) return 0;
    return 1;
}
static int finite3(const float v[3]) { return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]); }

static void mtx_mul(const float a[12], const float b[12], float o[12]) {
    for (int r = 0; r < 3; r++) {
        for (int k = 0; k < 4; k++)
            o[r * 4 + k] = a[r * 4] * b[k] + a[r * 4 + 1] * b[4 + k] + a[r * 4 + 2] * b[8 + k];
        o[r * 4 + 3] += a[r * 4 + 3];
    }
}
static int mtx_inv(const float m[12], float o[12]) {
    float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    float A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g, det = a * A + b * B + c * C;
    if (!isfinite(det) || fabsf(det) < 1e-6f) return 0;
    float r = 1 / det;
    o[0] = A * r, o[1] = -(b * i - c * h) * r, o[2] = (b * f - c * e) * r;
    o[4] = B * r, o[5] = (a * i - c * g) * r, o[6] = -(a * f - c * d) * r;
    o[8] = C * r, o[9] = -(a * h - b * g) * r, o[10] = (a * e - b * d) * r;
    for (int k = 0; k < 3; k++)
        o[k * 4 + 3] = -(o[k * 4] * m[3] + o[k * 4 + 1] * m[7] + o[k * 4 + 2] * m[11]);
    return 1;
}

int s2a_coop_pvp_attack_anim(int a) {
    return (a >= COOP_ANIM_CUT1 && a <= COOP_ANIM_CUT_SPIN) ||
           a == COOP_ANIM_CUT_JUMP_ST || a == COOP_ANIM_CUT_JUMP_LOOP ||
           a == COOP_ANIM_CUT_JUMP_LAND || a == COOP_ANIM_CUT_FALL || a == COOP_ANIM_CUT_FALL_LAND;
}

static s2a_coop_weapon_policy g_wpolicy;
void s2a_coop_pvp_set_weapon_policy(const s2a_coop_weapon_policy *p) {
    if (p) g_wpolicy = *p;
    else memset(&g_wpolicy, 0, sizeof g_wpolicy);
}

float s2a_coop_pvp_weapon_reach(const char *weapon_name) {
    if (weapon_name && g_wpolicy.reach) {
        float r = g_wpolicy.reach(weapon_name);
        if (r > 0.0f && isfinite(r)) return r;
    }
    return 1.05f;
}

float s2a_coop_pvp_seg_seg(const float p0[3], const float p1[3], const float q0[3], const float q1[3]) {
    float d1[3], d2[3], r[3];
    for (int k = 0; k < 3; k++) d1[k] = p1[k] - p0[k], d2[k] = q1[k] - q0[k], r[k] = p0[k] - q0[k];
    float a = d1[0] * d1[0] + d1[1] * d1[1] + d1[2] * d1[2], e = d2[0] * d2[0] + d2[1] * d2[1] + d2[2] * d2[2];
    float f = d2[0] * r[0] + d2[1] * r[1] + d2[2] * r[2], s = 0, t = 0;
    if (a < 1e-8f && e < 1e-8f) s = t = 0;
    else if (a < 1e-8f) s = 0, t = f / e;
    else {
        float c = d1[0] * r[0] + d1[1] * r[1] + d1[2] * r[2];
        if (e < 1e-8f) t = 0, s = -c / a;
        else {
            float b = d1[0] * d2[0] + d1[1] * d2[1] + d1[2] * d2[2], den = a * e - b * b;
            s = den > 1e-8f ? (b * f - c * e) / den : 0;
            if (s < 0) s = 0;
            if (s > 1) s = 1;
            t = (b * s + f) / e;
            if (t < 0) t = 0, s = -c / a;
            else if (t > 1) t = 1, s = (b - c) / a;
        }
    }
    if (s < 0) s = 0;
    else if (s > 1) s = 1;
    if (t < 0) t = 0;
    else if (t > 1) t = 1;
    float dx = p0[0] + d1[0] * s - (q0[0] + d2[0] * t);
    float dy = p0[1] + d1[1] * s - (q0[1] + d2[1] * t);
    float dz = p0[2] + d1[2] * s - (q0[2] + d2[2] * t);
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

int s2a_coop_pvp_guarding(const char *as_all) {
    if (!as_all) return 0;
    if (!strstr(as_all, "Guard") && !strstr(as_all, "AttentionUpper")) return 0;
    if (strstr(as_all, "GuardBreak")) return 0;
    return 1;
}

int s2a_coop_pvp_guard_blocks(int guarding, const float victim_mtx[12], const float attacker_pos[3], const float victim_pos[3]) {
    if (!guarding || !finite12(victim_mtx) || !finite3(attacker_pos) || !finite3(victim_pos)) return 0;
    float dx = attacker_pos[0] - victim_pos[0], dz = attacker_pos[2] - victim_pos[2];
    float d = sqrtf(dx * dx + dz * dz);
    if (d < 0.01f) return 1;
    return (victim_mtx[2] * dx + victim_mtx[10] * dz) / d > 0.26f;
}

void s2a_coop_pvp_reset(s2a_coop_pvp_rx *p, uint32_t load_gen) {
    if (!p) return;
    memset(p, 0, sizeof *p);
    p->load_gen = load_gen;
}

int s2a_coop_pvp_feed(s2a_coop_pvp_rx *p, const s2a_coop_pvp_sample *s) {
    if (!p || !s) return 0;
    if (s->load_gen != p->load_gen) {
        s2a_coop_pvp_reset(p, s->load_gen);   // 跨场景 / 读档：清掉旧刀轨与实例
        return 0;
    }
    if (!s->pose_ok || !s2a_coop_pvp_attack_anim(s->anim) || !s->weapon_name || !s->weapon_name[0] ||
        (s->weapon_bone != 1 && s->weapon_bone != 7) || (g_wpolicy.skip_melee && g_wpolicy.skip_melee(s->weapon_name)) ||
        !finite12(s->actor_mtx) || !finite12(s->weapon_bone_mtx) || !finite12(s->gear_rel) ||
        !finite3(s->attacker_pos) || !finite3(s->victim_pos)) {
        p->have_prev = 0;
        return 0;
    }
    if (strcmp(p->last_weapon, s->weapon_name) != 0 || p->last_bone != s->weapon_bone) {   // 换武器 / 换挂点：旧刀轨作废
        snprintf(p->last_weapon, sizeof p->last_weapon, "%s", s->weapon_name);
        p->last_bone = (uint8_t)s->weapon_bone;
        p->have_prev = 0;
        p->seq_cur = 0;
        p->seq_done = 0xff;
    }
    if (s->anim_seq == p->seq_done) return 0;   // 这一刀已经结算过（命中或格挡）
    if (s->anim_seq != p->seq_cur || !p->have_prev) {
        if (s->anim_seq != p->seq_cur) {
            p->seq_cur = s->anim_seq;
            p->start_ns = s->now_ns;
        }
        p->have_prev = 0;
    }
    float dx = s->attacker_pos[0] - s->victim_pos[0], dy = s->attacker_pos[1] - s->victim_pos[1],
          dz = s->attacker_pos[2] - s->victim_pos[2];
    if (dx * dx + dy * dy + dz * dz > S2A_COOP_PVP_RANGE * S2A_COOP_PVP_RANGE) {
        p->have_prev = 0;
        return 0;
    }
    float b[12];
    memcpy(b, s->weapon_bone_mtx, sizeof b);
    if (s->have_prev_actor) {
        float inv[12], delta[12], bn[12];
        if (!mtx_inv(s->prev_actor_mtx, inv)) { p->have_prev = 0; return 0; }
        mtx_mul(s->actor_mtx, inv, delta);
        mtx_mul(delta, b, bn);
        memcpy(b, bn, sizeof b);
    }
    float m[12];
    mtx_mul(b, s->gear_rel, m);
    if (!finite12(m)) { p->have_prev = 0; return 0; }
    float reach = s2a_coop_pvp_weapon_reach(s->weapon_name);
    float base[3] = {m[3], m[7], m[11]};
    float tip[3] = {m[3] + m[1] * reach, m[7] + m[5] * reach, m[11] + m[9] * reach};
    float lo[3] = {s->victim_pos[0], s->victim_pos[1] + S2A_COOP_PVP_BODY_LO, s->victim_pos[2]};
    float hi[3] = {s->victim_pos[0], s->victim_pos[1] + S2A_COOP_PVP_BODY_HI, s->victim_pos[2]};
    float best = 1e9f;
    for (int i = 1; i <= 4; i++) {
        float t = p->have_prev ? (float)i / 4.0f : 1.0f, bb[3], tt[3];
        for (int k = 0; k < 3; k++) {
            bb[k] = p->have_prev ? p->base_prev[k] + (base[k] - p->base_prev[k]) * t : base[k];
            tt[k] = p->have_prev ? p->tip_prev[k] + (tip[k] - p->tip_prev[k]) * t : tip[k];
        }
        float d = s2a_coop_pvp_seg_seg(bb, tt, lo, hi);
        if (d < best) best = d;
    }
    memcpy(p->base_prev, base, sizeof base);
    memcpy(p->tip_prev, tip, sizeof tip);
    p->have_prev = 1;
    p->last_best = best;
    memcpy(p->last_base, base, sizeof base);
    memcpy(p->last_tip, tip, sizeof tip);
    if (!(best <= S2A_COOP_PVP_BODY_R)) return 0;
    if (!s->victim_ok) return 0;   // 接触但当前不可受击：保留未结算
    p->seq_done = s->anim_seq;
    if (s2a_coop_pvp_guard_blocks(s->victim_guarding, s->victim_mtx, s->attacker_pos, s->victim_pos)) return 2;
    p->hits++;
    return 1;
}

uint8_t s2a_coop_pvp_host_opts(int pvp, int story, int liveworld, int lwhits) {
    unsigned hi = S2A_COOP_HOST_OPT2_KNOWN;
    if (!story) hi |= S2A_COOP_HOST_OPT2_STORY_OFF;
    if (!pvp) hi |= S2A_COOP_HOST_OPT2_PVP_OFF;
    if (liveworld) hi |= S2A_COOP_HOST_OPT2_LIVEWORLD;
    if (!lwhits) hi |= S2A_COOP_HOST_OPT2_LWHITS_OFF;
    return (uint8_t)hi;
}

uint8_t s2a_coop_pvp_host_share_opts(int prog, int inv, int rupees, int hostsave) {
    unsigned o = S2A_COOP_SHARE_OPT_KNOWN;
    if (prog) o |= S2A_COOP_SHARE_OPT_PROG;
    if (inv) o |= S2A_COOP_SHARE_OPT_INV;
    if (rupees) o |= S2A_COOP_SHARE_OPT_RUPEES;
    if (hostsave) o |= S2A_COOP_SHARE_OPT_HOSTSAVE;
    return (uint8_t)o;
}

s2a_coop_host_rules s2a_coop_pvp_host_rules(uint8_t revive_hi) {    s2a_coop_host_rules r;
    memset(&r, 0, sizeof r);
    if (revive_hi & S2A_COOP_HOST_OPT2_KNOWN) {
        r.known = 1;
        r.damage_on = (revive_hi & S2A_COOP_HOST_OPT2_PVP_OFF) ? 0 : 1;
        r.story_off = (revive_hi & S2A_COOP_HOST_OPT2_STORY_OFF) ? 1 : 0;
        r.liveworld = (revive_hi & S2A_COOP_HOST_OPT2_LIVEWORLD) ? 1 : 0;
        r.lwhits_on = (revive_hi & S2A_COOP_HOST_OPT2_LWHITS_OFF) ? 0 : 1;
    } else {
        r.damage_on = 1;   // 还没收到房主选项：参考 pvp_on 在未知时按需要开处理
        r.lwhits_on = 1;
    }
    return r;
}

int s2a_coop_pvp_friendly_damage(int power, int life) {
    int d = power;
    if (d > S2A_COOP_PVP_DMG_MAX) d = S2A_COOP_PVP_DMG_MAX;
    if (d > life - 1) d = life - 1;
    if (d < 0) d = 0;
    return d;
}

static struct { char name[32]; int power; } g_power[400];
static int g_power_n = -1;

int s2a_coop_pvp_load_power_table(const char *path) {
    g_power_n = 0;
    if (!path || !*path) return 0;
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[128];
    while (g_power_n < (int)(sizeof g_power / sizeof g_power[0]) && fgets(line, sizeof line, f)) {
        char n[64];
        int p;
        if (sscanf(line, "%63s %d", n, &p) == 2 && strlen(n) < sizeof g_power[0].name && p >= 0 && p < 10000 && g_power_n < 400) {
            snprintf(g_power[g_power_n].name, sizeof g_power[g_power_n].name, "%s", n);
            g_power[g_power_n].power = p;
            g_power_n++;
        }
    }
    fclose(f);
    return g_power_n;
}

int s2a_coop_pvp_weapon_power(const char *weapon_name) {
    if (!weapon_name) return 5;
    if (g_power_n < 0) g_power_n = 0;
    for (int i = 0; i < g_power_n; i++)
        if (!strcmp(g_power[i].name, weapon_name)) return g_power[i].power;
    if (g_wpolicy.power) {
        int pw = g_wpolicy.power(weapon_name);
        if (pw > 0) return pw;
    }
    return 5;
}

int s2a_coop_pvp_big_hit(int anim, const char *weapon_name) {
    return anim == COOP_ANIM_CUT_SPIN || anim == COOP_ANIM_CUT_FINISH || anim == COOP_ANIM_CUT_JUMP_LAND ||
           anim == COOP_ANIM_CUT_FALL_LAND || (weapon_name && g_wpolicy.big && g_wpolicy.big(weapon_name));
}

s2a_coop_pvp_hit s2a_coop_pvp_hit_fields(int power, int life, int big, int have_dir) {
    s2a_coop_pvp_hit h;
    memset(&h, 0, sizeof h);
    h.damage = s2a_coop_pvp_friendly_damage(power, life);
    h.level = big ? 2 : 1;
    h.power_field = h.damage > 0 ? h.damage : 1;
    h.kind = big ? 0x15 : 0x11;
    h.flags = big ? 0x10 : 0x14;
    h.aimed = have_dir ? 7 : 2;
    return h;
}

int s2a_coop_areafx_ok(const s2a_coop_area_fx *e) {
    if (!e) return 0;
    if (e->kind != S2A_COOP_AREAFX_ARROW && e->kind != S2A_COOP_AREAFX_BOMB && e->kind != S2A_COOP_AREAFX_THROW &&
        e->kind != S2A_COOP_AREAFX_FOE_ARROW && e->kind != S2A_COOP_AREAFX_FOE_SHOT) return 0;
    int arrow = e->kind == S2A_COOP_AREAFX_ARROW || e->kind == S2A_COOP_AREAFX_FOE_ARROW;
    int shot_bad = (e->flags & 0x0f) >= 5 || (e->flags & ~0x1fu);
    if ((arrow ? e->flags >= S2A_COOP_ARROW_TYPES : e->kind == S2A_COOP_AREAFX_FOE_SHOT ? shot_bad : e->flags != 0) ||
        e->damage < 0 || e->damage > 400) return 0;
    for (int i = 0; i < 3; i++)
        if (!isfinite(e->pos[i]) || fabsf(e->pos[i]) > 100000 || !isfinite(e->dir[i]) || fabsf(e->dir[i]) > 1.5f) return 0;
    return isfinite(e->radius) && e->radius >= 0 && e->radius <= 20.0f;
}

int s2a_coop_pvp_arrow_hit(const s2a_coop_area_fx *e, int same_area, int victim_ok, int guarded,
                           const float victim_mtx[12], const float me[3]) {
    if (!e || !s2a_coop_areafx_ok(e) || !same_area || !victim_ok) return 0;
    if (e->kind != S2A_COOP_AREAFX_ARROW && e->kind != S2A_COOP_AREAFX_FOE_ARROW) return 0;
    float body[3] = {me[0], me[1] + 0.9f, me[2]};
    float dx = body[0] - e->pos[0], dy = body[1] - e->pos[1], dz = body[2] - e->pos[2];
    if (dx * dx + dy * dy + dz * dz >= 3.0f * 3.0f) return 0;
    float from[3] = {e->pos[0] - e->dir[0] * 2.0f, e->pos[1], e->pos[2] - e->dir[2] * 2.0f};
    if (s2a_coop_pvp_guard_blocks(guarded, victim_mtx, from, me)) return 2;
    return 1;
}

s2a_coop_pvp_arrow_dmg s2a_coop_pvp_arrow_damage(const s2a_coop_area_fx *e) {
    s2a_coop_pvp_arrow_dmg r;
    memset(&r, 0, sizeof r);
    if (!e) return r;
    int foe = e->kind == S2A_COOP_AREAFX_FOE_ARROW || e->kind == S2A_COOP_AREAFX_FOE_SHOT;
    int dmg = (int)e->damage;
    if (!foe && dmg > S2A_COOP_PVP_DMG_MAX) dmg = S2A_COOP_PVP_DMG_MAX;
    int level = 1;
    if (e->kind == S2A_COOP_AREAFX_ARROW && e->flags == S2A_COOP_ARROW_BOMB) {
        if (dmg < 4) dmg = 4;
        level = 2;
    }
    r.damage = dmg < 0 ? 0 : dmg;
    r.level = level;
    r.kind = level == 2 ? 0x15 : 0x11;
    r.flags = level == 2 ? 0x10 : 0x14;
    return r;
}

int s2a_coop_pvp_throw_hit(const s2a_coop_area_fx *e, int same_area, int victim_ok, int guarded,
                           const float victim_mtx[12], const float me[3]) {
    if (!e || !s2a_coop_areafx_ok(e) || !same_area || !victim_ok) return 0;
    if (e->kind != S2A_COOP_AREAFX_THROW) return 0;
    float body[3] = {me[0], me[1] + 0.9f, me[2]};
    float dx = body[0] - e->pos[0], dy = body[1] - e->pos[1], dz = body[2] - e->pos[2];
    if (dx * dx + dy * dy + dz * dz >= 3.0f * 3.0f) return 0;
    float from[3] = {e->pos[0] - e->dir[0] * 2.0f, e->pos[1], e->pos[2] - e->dir[2] * 2.0f};
    if (s2a_coop_pvp_guard_blocks(guarded, victim_mtx, from, me)) return 2;
    return 1;
}

int s2a_coop_pvp_bomb_damage(const s2a_coop_area_fx *e, int same_area, int victim_ok, const float me[3]) {
    if (!e || !s2a_coop_areafx_ok(e) || !same_area || !victim_ok) return -1;
    if (e->kind != S2A_COOP_AREAFX_BOMB || !(e->radius > 0.0f)) return -1;
    float body[3] = {me[0], me[1] + 0.9f, me[2]};
    float dx = body[0] - e->pos[0], dy = body[1] - e->pos[1], dz = body[2] - e->pos[2];
    float d = sqrtf(dx * dx + dy * dy + dz * dz);
    if (!(d < e->radius)) return -1;
    float v = (float)e->damage * (1.0f - 0.5f * d / e->radius) + 0.5f;
    int dmg = (int)v;
    if (dmg < 0) dmg = 0;
    if (dmg > 400) dmg = 400;
    return dmg;
}

int s2a_coop_pvp_wind_reach(const float attacker_pos[3], float attacker_yaw_deg, const float me[3],
                            float *along, float *side) {
    float a = attacker_yaw_deg * 3.14159265358979f / 180.0f;
    float fx = sinf(a), fz = cosf(a);
    float dx = me[0] - attacker_pos[0], dz = me[2] - attacker_pos[2], dy = me[1] - attacker_pos[1];
    float al = dx * fx + dz * fz, sd = fabsf(-dx * fz + dz * fx);
    if (along) *along = al;
    if (side) *side = sd;
    return al > -0.3f && al < 8.0f && sd < 2.0f + al * 0.15f && fabsf(dy) < 3.0f;
}

float s2a_coop_pvp_throw_dist(const float prev[3], const float cur[3], const float avatar_pos[3]) {
    float lo[3] = {avatar_pos[0], avatar_pos[1] + S2A_COOP_PVP_BODY_LO, avatar_pos[2]};
    float hi[3] = {avatar_pos[0], avatar_pos[1] + S2A_COOP_PVP_BODY_HI, avatar_pos[2]};
    return s2a_coop_pvp_seg_seg(prev, cur, lo, hi);
}

int s2a_coop_arrow_fly_ok(const s2a_coop_arrow_fly *e) {
    if (!e || !e->id || !e->area || e->kind >= S2A_COOP_ARROW_TYPES || e->pad[0] || e->pad[1]) return 0;
    if (e->flags != S2A_COOP_ARROW_FLY_SHOT && e->flags != S2A_COOP_ARROW_FLY_STOP) return 0;
    for (int k = 0; k < 3; k++)
        if (!isfinite(e->pos[k]) || fabsf(e->pos[k]) > 100000.0f) return 0;
    if (e->flags == S2A_COOP_ARROW_FLY_STOP) {
        for (int k = 0; k < 3; k++)
            if (e->vel[k] != 0.0f) return 0;
        return e->gravity == 0.0f;
    }
    float v2 = 0;
    for (int k = 0; k < 3; k++) {
        if (!isfinite(e->vel[k]) || fabsf(e->vel[k]) > 300.0f) return 0;
        v2 += e->vel[k] * e->vel[k];
    }
    return v2 > 1.0f && isfinite(e->gravity) && e->gravity >= -50.0f && e->gravity <= 0.0f;
}

void s2a_coop_arrow_fly_step(float pos[3], float vel[3], float gravity, float dt) {
    if (!(dt > 0.0f)) return;
    pos[0] += vel[0] * dt;
    pos[1] += vel[1] * dt + 0.5f * gravity * dt * dt;
    pos[2] += vel[2] * dt;
    vel[1] += gravity * dt;
}

void s2a_coop_arrow_fly_mtx(float m[12], const float pos[3], const float vel[3]) {
    float vl = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
    float f[3] = {0, 0, 1};
    if (vl > 1e-4f) f[0] = vel[0] / vl, f[1] = vel[1] / vl, f[2] = vel[2] / vl;
    float u[3] = {0, 1, 0};
    if (fabsf(f[1]) > 0.98f) u[0] = 1, u[1] = 0, u[2] = 0;
    float r[3] = {u[1] * f[2] - u[2] * f[1], u[2] * f[0] - u[0] * f[2], u[0] * f[1] - u[1] * f[0]};
    float rl = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    if (rl > 1e-5f) r[0] /= rl, r[1] /= rl, r[2] /= rl;
    float up[3] = {f[1] * r[2] - f[2] * r[1], f[2] * r[0] - f[0] * r[2], f[0] * r[1] - f[1] * r[0]};
    m[0] = r[0];  m[1] = up[0];  m[2]  = f[0];  m[3]  = pos[0];
    m[4] = r[1];  m[5] = up[1];  m[6]  = f[1];  m[7]  = pos[1];
    m[8] = r[2];  m[9] = up[2];  m[10] = f[2];  m[11] = pos[2];
}

void s2a_coop_pvp_elem_init(s2a_coop_pvp_elem *e) {
    if (!e) return;
    memset(e, 0, sizeof *e);
}

int s2a_coop_pvp_elem_of_arrow(int arrow_kind) {
    switch (arrow_kind) {
    case S2A_COOP_ARROW_FIRE: return S2A_COOP_PVP_ELEM_BURN;
    case S2A_COOP_ARROW_ICE: return S2A_COOP_PVP_ELEM_FREEZE;
    case S2A_COOP_ARROW_SHOCK: return S2A_COOP_PVP_ELEM_SHOCK;
    default: return -1;
    }
}

int s2a_coop_pvp_elem_start(s2a_coop_pvp_elem *e, int arrow_kind, int foe) {
    int i = s2a_coop_pvp_elem_of_arrow(arrow_kind);
    if (!e || i < 0 || (e->active & (1u << i))) return 0;
    e->active |= (uint8_t)(1u << i);
    if (foe) e->foe |= (uint8_t)(1u << i);
    else e->foe &= (uint8_t)~(1u << i);
    e->remaining[i] = S2A_COOP_PVP_DMG_MAX;
    return 1;
}

int s2a_coop_pvp_elem_tick(s2a_coop_pvp_elem *e, int element, int requested, int life) {
    if (!e || element < 0 || element >= S2A_COOP_PVP_ELEM_COUNT || !(e->active & (1u << element)) || requested <= 0)
        return 0;
    if (e->foe & (1u << element)) return requested;   // 敌人来源：原生伤害不套友伤预算
    int room = life > 1 ? life - 1 : 0;
    int allowed = requested;
    if (allowed > e->remaining[element]) allowed = e->remaining[element];
    if (allowed > room) allowed = room;
    if (allowed < 0) allowed = 0;
    e->remaining[element] -= allowed;
    return allowed;
}

void s2a_coop_pvp_elem_end(s2a_coop_pvp_elem *e, int element) {
    if (!e || element < 0 || element >= S2A_COOP_PVP_ELEM_COUNT) return;
    e->active &= (uint8_t)~(1u << element);
    e->foe &= (uint8_t)~(1u << element);
    e->remaining[element] = 0;
}

uint32_t s2a_coop_pvp_elem_wire_flags(const s2a_coop_pvp_elem *e) {
    uint8_t f = s2a_coop_pvp_elem_flags(e);
    uint32_t w = 0;
    if (f & S2A_COOP_PVP_ELEM_FIRE_FLAG) w |= S2A_COOP_FLAG_LINK_FIRE;
    if (f & S2A_COOP_PVP_ELEM_ICE_FLAG) w |= S2A_COOP_FLAG_LINK_ICE;
    if (f & S2A_COOP_PVP_ELEM_SHOCK_FLAG) w |= S2A_COOP_FLAG_LINK_SHOCK;
    return w;
}

uint8_t s2a_coop_pvp_elem_flags(const s2a_coop_pvp_elem *e) {
    if (!e) return 0;
    uint8_t f = 0;
    if (e->active & (1u << S2A_COOP_PVP_ELEM_BURN)) f |= S2A_COOP_PVP_ELEM_FIRE_FLAG;
    if (e->active & (1u << S2A_COOP_PVP_ELEM_FREEZE)) f |= S2A_COOP_PVP_ELEM_ICE_FLAG;
    if (e->active & (1u << S2A_COOP_PVP_ELEM_SHOCK)) f |= S2A_COOP_PVP_ELEM_SHOCK_FLAG;
    return f;
}
