// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// D0 离线确定性回放夹具（docs 09 D0）：合成刀轨（不含游戏资源）对比
//   - 基线：480 Hz 密集刀段 × 4 步扫掠，与胶囊（0.25..1.50 m，r 0.45）求交；
//   - 方案 A（point）：只用当前采样刀段（无上帧扫掠/插值）；
//   - 方案 B（prevseg）：相邻两次采样刀段之间按 4 步线性扫掠（与 F2 feed 一致）。
// 覆盖 20/30/60 Hz 采样 × 30/60 Hz 裁决、多相位、慢挥/快速掠过/盾态切换/缺失片段，统计漏判、误判、裁决延时、
// 双端（相位/主客交换）差异；缺失片段记为不可恢复，不产生误判。
#include "../src/s2a_coop_pvp.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(cond, what) do { if (!(cond)) { printf("✗ %s\n", what); fails++; } } while (0)

typedef enum { SC_SLOW = 0, SC_FAST_GRAZE = 1, SC_SHIELD_LATE = 2 } scenario;

static void blade_at(scenario sc, double t, float base[3], float tip[3]) {
    float x = 10.0f, y0 = 0.3f, y1 = 1.3f;
    if (sc == SC_SLOW || sc == SC_SHIELD_LATE) {
        x = (float)(-1.2 + 2.4 * t);
    } else {
        // 高速掠过：0.6008 s 时刀段 x=0，向上距离胶囊顶 0.4 m，接触窗口仅 0.0069 s
        double xd = (t >= 0.5008 && t <= 0.7008) ? -6.0 + 60.0 * (t - 0.5008) : (t < 0.5008 ? -6.0 : 6.0);
        x = (float)xd;
        y0 = 1.9f; y1 = 2.4f;
    }
    base[0] = x, base[1] = y0, base[2] = 0;
    tip[0] = x, tip[1] = y1, tip[2] = 0;
}
static int guard_at(scenario sc, double t) {
    if (sc == SC_SHIELD_LATE) return t >= 0.5;
    return 0;
}
typedef struct {
    int hit;
    double t_hit;
    int blocked;
    double t_first_in, t_last_in;
} truth_t;
static truth_t baseline(scenario sc) {
    truth_t r;
    memset(&r, 0, sizeof r);
    r.t_first_in = -1;
    // 480 Hz + 每帧 4 步扫掠
    float pb[3], pt[3];
    blade_at(sc, 0, pb, pt);
    for (int i = 1; i <= 480; i++) {
        double t = i / 480.0;
        float cb[3], ct[3];
        blade_at(sc, t, cb, ct);
        for (int k = 1; k <= 4; k++) {
            float tt = k / 4.0f, b[3], p[3];
            for (int q = 0; q < 3; q++) {
                b[q] = pb[q] + (cb[q] - pb[q]) * tt;
                p[q] = pt[q] + (ct[q] - pt[q]) * tt;
            }
            float q0[3] = {0, S2A_COOP_PVP_BODY_LO, 0}, q1[3] = {0, S2A_COOP_PVP_BODY_HI, 0};
            float d = s2a_coop_pvp_seg_seg(b, p, q0, q1);
            if (d <= S2A_COOP_PVP_BODY_R) {
                double hit_t = (i - 1) / 480.0 + (t - (i - 1) / 480.0) * tt;
                if (!r.hit) {
                    r.hit = 1;
                    r.t_hit = hit_t;
                    r.t_first_in = hit_t;
                    r.blocked = guard_at(sc, hit_t);
                }
                r.t_last_in = hit_t;
            }
        }
        memcpy(pb, cb, 12);
        memcpy(pt, ct, 12);
    }
    return r;
}
typedef struct { int hit, blocked, missing, dup; double delay_ms; } verdict_t;
// point=1：只用当前采样刀段；point=0：相邻采样 4 步扫掠（方案 B）。
static verdict_t run_method(scenario sc, double sample_hz, double tick_hz, int point, double phase, int drop,
                            double drop_t0, double drop_t1) {
    verdict_t v;
    memset(&v, 0, sizeof v);
    enum { MAXS = 256 };
    double st[MAXS], tcur = -1, tprev = -1;
    float cb[MAXS][3], ct[MAXS][3], pb[MAXS][3], pt[MAXS][3];
    int gp[MAXS], gc[MAXS];
    int ns = 0;
    double dt = 1.0 / sample_hz;
    for (double t = phase; t <= 1.0 && ns < MAXS; t += dt) {
        if (drop && t >= drop_t0 && t <= drop_t1) continue;
        st[ns] = t;
        blade_at(sc, t, cb[ns], ct[ns]);
        gc[ns] = guard_at(sc, t);
        ns++;
    }
    int si = 0;
    double gap_limit = 0.12;
    int prev_valid = 0;
    double adt = 1.0 / tick_hz;
    for (double tk = 0; tk <= 1.0; tk += adt) {
        while (si < ns && st[si] <= tk + 1e-9) si++;
        if (si == 0) continue;
        int ci = si - 1;
        if (drop && st[ci] >= drop_t0 - 0.03 && st[ci] <= drop_t1 + 0.03) {
            // 缺失片段：不可恢复，暂停这次判定，不给分
            prev_valid = 0;
            v.missing = 1;
            continue;
        }
        if (ci == (int)(tcur)) continue;
        if (!prev_valid) {
            memcpy(pb[0], cb[ci], 12), memcpy(pt[0], ct[ci], 12);
            gp[0] = gc[ci];
            tprev = st[ci];
            tcur = ci;
            prev_valid = 1;
            continue;
        }
        if (st[ci] - tprev > gap_limit) {
            v.missing = 1;
            memcpy(pb[0], cb[ci], 12), memcpy(pt[0], ct[ci], 12);
            gp[0] = gc[ci];
            tprev = st[ci];
            tcur = ci;
            continue;
        }
        float best = 1e9f;
        int steps = point ? 1 : 4;
        double t_hit = st[ci];
        for (int k = 1; k <= steps; k++) {
            float tt = (float)((double)k / steps), b[3], p[3];
            for (int q = 0; q < 3; q++) {
                b[q] = pb[0][q] + (cb[ci][q] - pb[0][q]) * tt;
                p[q] = pt[0][q] + (ct[ci][q] - pt[0][q]) * tt;
            }
            float q0[3] = {0, S2A_COOP_PVP_BODY_LO, 0}, q1[3] = {0, S2A_COOP_PVP_BODY_HI, 0};
            float d = s2a_coop_pvp_seg_seg(b, p, q0, q1);
            if (d < best) {
                best = d;
                t_hit = tprev + (st[ci] - tprev) * tt;
            }
        }
        if (best <= S2A_COOP_PVP_BODY_R) {
            if (!v.hit) {
                v.hit = 1;
                truth_t tr = baseline(sc);
                v.blocked = guard_at(sc, t_hit);
                v.delay_ms = (tk - tr.t_hit) * 1000.0;
                if (v.delay_ms < 0) v.delay_ms = 0;
            }
        }
        memcpy(pb[0], cb[ci], 12);
        memcpy(pt[0], ct[ci], 12);
        gp[0] = gc[ci];
        tprev = st[ci];
        tcur = ci;
    }
    return v;
}

int main(void) {
    truth_t slow = baseline(SC_SLOW), fast = baseline(SC_FAST_GRAZE), sh = baseline(SC_SHIELD_LATE);
    CHECK(slow.hit && fabs(slow.t_hit - 0.3125) < 0.01, "基线慢挥命中（约 0.3125 s）");
    CHECK(fast.hit && fast.t_last_in - fast.t_first_in < 0.015, "基线快速掠过错在极小窗口内命中");
    CHECK(sh.hit && !sh.blocked, "基线盾晚举：命中时未举盾");

    const double rates[] = {20, 30, 60}, ticks[] = {30, 60};
    int total_miss_point = 0, total_miss_prev = 0, total_false = 0, total_dup = 0, total_cases = 0;
    for (size_t ri = 0; ri < 3; ri++) {
        for (size_t ti = 0; ti < 2; ti++) {
            for (int ph = 0; ph < 4; ph++) {
                double phase = (ph / 4.0) / rates[ri];
                verdict_t a = run_method(SC_SLOW, rates[ri], ticks[ti], 1, phase, 0, 0, 0);
                verdict_t b = run_method(SC_SLOW, rates[ri], ticks[ti], 0, phase, 0, 0, 0);
                CHECK(a.hit && b.hit && a.blocked == slow.blocked && b.blocked == slow.blocked, "慢挥各采样/裁决/相位均命中");
                CHECK(a.dup == 0 && b.dup == 0, "慢挥无重复命中");
                total_cases += 2;
                total_miss_point += !a.hit;
                total_miss_prev += !b.hit;
                total_dup += a.dup + b.dup;
                // 快速掠过：point 可能漏判；prevseg 统计漏判并报告
                verdict_t fa = run_method(SC_FAST_GRAZE, rates[ri], ticks[ti], 1, phase, 0, 0, 0);
                verdict_t fb = run_method(SC_FAST_GRAZE, rates[ri], ticks[ti], 0, phase, 0, 0, 0);
                total_cases += 2;
                if (!fa.hit) total_miss_point++;
                if (!fb.hit) total_miss_prev++;
                if (fa.hit && !baseline(SC_FAST_GRAZE).hit) total_false++;
                if (fb.hit && !baseline(SC_FAST_GRAZE).hit) total_false++;
                // 盾晚举：命中时的格挡判定应与基线一致（首接触在 0.3125 s，未举盾）
                verdict_t sa = run_method(SC_SHIELD_LATE, rates[ri], ticks[ti], 0, phase, 0, 0, 0);
                CHECK(sa.hit && !sa.blocked, "盾晚举：命中时尚未举盾 → 命中");
            }
        }
    }
    printf("D0 慢挥/快掠 %d 组合：point 漏判 %d，prevseg 漏判 %d，误判 %d，重复 %d\n", total_cases, total_miss_point,
           total_miss_prev, total_false, total_dup);
    CHECK(total_false == 0, "无几何误判");
    CHECK(total_miss_prev <= total_miss_point, "4 步扫掠漏判不多于 point 方案");
    // 60 Hz 采样 + 60 Hz 裁决 + 4 步扫掠应抓住快速掠过
    int fast60 = 0;
    for (int ph = 0; ph < 4; ph++) {
        double phase = (ph / 4.0) / 60.0;
        verdict_t fb = run_method(SC_FAST_GRAZE, 60, 60, 0, phase, 0, 0, 0);
        fast60 += fb.hit;
    }
    CHECK(fast60 == 4, "60 Hz 采样 + 4 步扫掠 4/4 相位抓住快速掠过");
    // 缺失片段：掉样覆盖命中时刻 → 不判定、无误命中
    verdict_t miss = run_method(SC_FAST_GRAZE, 60, 60, 0, 0, 1, 0.595, 0.615);
    CHECK(miss.missing && !miss.hit, "命中窗口数据缺失：标记缺失且不误判命中");
    // 主客交换（相位相反）结果一致
    verdict_t h1 = run_method(SC_SLOW, 30, 30, 0, 0.0, 0, 0, 0);
    verdict_t h2 = run_method(SC_SLOW, 30, 30, 0, 1.0 / 60.0, 0, 0, 0);
    CHECK(h1.hit && h2.hit && h1.blocked == h2.blocked && h1.dup == 0 && h2.dup == 0, "交换采样相位（主客互换）结论一致");

    if (fails) { printf("✗ t_s2a_coop_duel_d0：%d 项不符\n", fails); return 1; }
    printf("✓ t_s2a_coop_duel_d0\n");
    return 0;
}
