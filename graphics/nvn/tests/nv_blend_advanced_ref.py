#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
"""NVN 高级混合（NV_blend_equation_advanced，Revision 10）的参照实现：逐行照规范原文转写，只依赖规范、不依赖 Raynex 的任何实现。

用途：给 t_nvn_pblend 的高级混合逐模式像素单测出期望值（期望值不能由被测的 S2AAdvancedBlend.cs / 生成的 MSL 算出来）。
  python3 graphics/nvn/tests/nv_blend_advanced_ref.py            # 打印各模式在固定输入下的结果（C 数组，贴进单测）
  python3 graphics/nvn/tests/nv_blend_advanced_ref.py --selftest # 自检：几处按规范手算的值

约定同规范：src 按 premultiplied_src 决定是否预乘，dst 恒为预乘；结果是预乘的 RGBA。
"""
import sys

# NVNblendAdvancedMode（nvn.h）
MODES = {
    "ZERO": 0x05, "SRC": 0x06, "DST": 0x07, "SRC_OVER": 0x08, "DST_OVER": 0x09, "SRC_IN": 0x0A, "DST_IN": 0x0B,
    "SRC_OUT": 0x0C, "DST_OUT": 0x0D, "SRC_ATOP": 0x0E, "DST_ATOP": 0x0F, "XOR": 0x10, "PLUS": 0x11, "PLUS_CLAMPED": 0x12,
    "PLUS_CLAMPED_ALPHA": 0x13, "PLUS_DARKER": 0x14, "MULTIPLY": 0x15, "SCREEN": 0x16, "OVERLAY": 0x17, "DARKEN": 0x18,
    "LIGHTEN": 0x19, "COLORDODGE": 0x1A, "COLORBURN": 0x1B, "HARDLIGHT": 0x1C, "SOFTLIGHT": 0x1D, "DIFFERENCE": 0x1E,
    "MINUS": 0x1F, "MINUS_CLAMPED": 0x20, "EXCLUSION": 0x21, "CONTRAST": 0x22, "INVERT": 0x23, "INVERT_RGB": 0x24,
    "INVERT_OVG": 0x25, "LINEARDODGE": 0x26, "LINEARBURN": 0x27, "VIVIDLIGHT": 0x28, "LINEARLIGHT": 0x29, "PINLIGHT": 0x2A,
    "HARDMIX": 0x2B, "RED": 0x2C, "GREEN": 0x2D, "BLUE": 0x2E, "HSL_HUE": 0x2F, "HSL_SATURATION": 0x30, "HSL_COLOR": 0x31,
    "HSL_LUMINOSITY": 0x32,
}
UNCORRELATED, DISJOINT, CONJOINT = 0, 1, 2

# Table X.2：(f, X, Y, Z)。f 按规范逐行写成分支
def f_sep(name, cs, cd):
    if name in ("ZERO", "SRC_OUT", "DST_OUT", "XOR"): return 0.0
    if name in ("SRC", "SRC_OVER", "SRC_IN", "SRC_ATOP"): return cs
    if name in ("DST", "DST_OVER", "DST_IN", "DST_ATOP"): return cd
    if name == "MULTIPLY": return cs * cd
    if name == "SCREEN": return cs + cd - cs * cd
    if name == "OVERLAY": return 2 * cs * cd if cd <= 0.5 else 1 - 2 * (1 - cs) * (1 - cd)
    if name == "DARKEN": return min(cs, cd)
    if name == "LIGHTEN": return max(cs, cd)
    if name == "COLORDODGE":
        if cd <= 0: return 0.0
        if cs < 1: return min(1.0, cd / (1 - cs))
        return 1.0
    if name == "COLORBURN":
        if cd >= 1: return 1.0
        if cs > 0: return 1 - min(1.0, (1 - cd) / cs)
        return 0.0
    if name == "HARDLIGHT": return 2 * cs * cd if cs <= 0.5 else 1 - 2 * (1 - cs) * (1 - cd)
    if name == "SOFTLIGHT":
        if cs <= 0.5: return cd - (1 - 2 * cs) * cd * (1 - cd)
        if cd <= 0.25: return cd + (2 * cs - 1) * cd * ((16 * cd - 12) * cd + 3)
        return cd + (2 * cs - 1) * (cd ** 0.5 - cd)
    if name == "DIFFERENCE": return abs(cd - cs)
    if name == "EXCLUSION": return cs + cd - 2 * cs * cd
    if name == "INVERT": return 1 - cd
    if name == "INVERT_RGB": return cs * (1 - cd)
    if name == "LINEARDODGE": return cs + cd if cs + cd <= 1 else 1.0
    if name == "LINEARBURN": return cs + cd - 1 if cs + cd > 1 else 0.0
    if name == "VIVIDLIGHT":
        if cs <= 0: return 0.0
        if cs < 0.5: return 1 - min(1.0, (1 - cd) / (2 * cs))
        if cs < 1: return min(1.0, cd / (2 * (1 - cs)))
        return 1.0
    if name == "LINEARLIGHT":
        if 2 * cs + cd > 2: return 1.0
        if 2 * cs + cd > 1: return 2 * cs + cd - 1
        return 0.0
    if name == "PINLIGHT":   # 原文四个分支（表里该行之后的「???」是占位，不是分支）
        if 2 * cs - 1 > cd: return 0.0 if cs < 0.5 else 2 * cs - 1
        return 2 * cs if cs < 0.5 * cd else cd
    if name == "HARDMIX": return 0.0 if cs + cd < 1 else 1.0
    raise KeyError(name)

def xyz(name):
    return {"ZERO": (0, 0, 0), "SRC": (1, 1, 0), "DST": (1, 0, 1), "SRC_IN": (1, 0, 0), "DST_IN": (1, 0, 0), "SRC_OUT": (0, 1, 0),
            "DST_OUT": (0, 0, 1), "SRC_ATOP": (1, 0, 1), "DST_ATOP": (1, 1, 0), "XOR": (0, 1, 1), "INVERT": (1, 0, 1),
            "INVERT_RGB": (1, 0, 1)}.get(name, (1, 1, 1))

# Table X.3 的辅助函数（原文）
def minv3(c): return min(min(c[0], c[1]), c[2])
def maxv3(c): return max(max(c[0], c[1]), c[2])
def lumv3(c): return c[0] * 0.30 + c[1] * 0.59 + c[2] * 0.11
def satv3(c): return maxv3(c) - minv3(c)
def clip_color(color):
    lum, mincol, maxcol = lumv3(color), minv3(color), maxv3(color)
    if mincol < 0.0: color = [lum + ((x - lum) * lum) / (lum - mincol) for x in color]
    if maxcol > 1.0: color = [lum + ((x - lum) * (1 - lum)) / (maxcol - lum) for x in color]
    return color
def set_lum(cbase, clum):
    ldiff = lumv3(clum) - lumv3(cbase)
    return clip_color([x + ldiff for x in cbase])
def set_lum_sat(cbase, csat, clum):
    minbase, sbase, ssat = minv3(cbase), satv3(cbase), satv3(csat)
    color = [(x - minbase) * ssat / sbase for x in cbase] if sbase > 0 else [0.0, 0.0, 0.0]
    return set_lum(color, clum)
def f_hsl(name, cs, cd):
    return {"HSL_HUE": lambda: set_lum_sat(cs, cd, cd), "HSL_SATURATION": lambda: set_lum_sat(cd, cs, cd),
            "HSL_COLOR": lambda: set_lum(cs, cd), "HSL_LUMINOSITY": lambda: set_lum(cd, cs)}[name]()

TABLE_X4 = ("PLUS", "PLUS_CLAMPED", "PLUS_CLAMPED_ALPHA", "PLUS_DARKER", "MINUS", "MINUS_CLAMPED", "CONTRAST", "INVERT_OVG", "RED", "GREEN", "BLUE")

def blend(name, overlap, premultiplied_src, src, dst):
    Rs, Gs, Bs, As = src
    Rd, Gd, Bd, Ad = dst
    if name in TABLE_X4:   # Table X.4：源按预乘形式（非预乘乘 As），目标原样
        s = [Rs, Gs, Bs] if premultiplied_src else [Rs * As, Gs * As, Bs * As]
        d = [Rd, Gd, Bd]
        out = []
        for i in range(3):
            out.append({
                "PLUS": lambda: s[i] + d[i], "PLUS_CLAMPED": lambda: min(1, s[i] + d[i]), "PLUS_CLAMPED_ALPHA": lambda: min(min(1, As + Ad), s[i] + d[i]),
                "PLUS_DARKER": lambda: max(0, min(1, As + Ad) - ((As - s[i]) + (Ad - d[i]))), "MINUS": lambda: d[i] - s[i],
                "MINUS_CLAMPED": lambda: max(0, d[i] - s[i]), "CONTRAST": lambda: Ad / 2 + 2 * (d[i] - Ad / 2) * (s[i] - As / 2),
                "INVERT_OVG": lambda: As * (1 - d[i]) + (1 - As) * d[i], "RED": lambda: s[i] if i == 0 else d[i],
                "GREEN": lambda: s[i] if i == 1 else d[i], "BLUE": lambda: s[i] if i == 2 else d[i]}[name]())
        a = {"PLUS": As + Ad, "PLUS_CLAMPED": min(1, As + Ad), "PLUS_CLAMPED_ALPHA": min(1, As + Ad), "PLUS_DARKER": min(1, As + Ad),
             "MINUS": Ad - As, "MINUS_CLAMPED": max(0, Ad - As), "CONTRAST": Ad, "INVERT_OVG": As + Ad - As * Ad,
             "RED": Ad, "GREEN": Ad, "BLUE": Ad}[name]
        return out + [a]
    # Table X.1
    if overlap == UNCORRELATED: p0, p1, p2 = As * Ad, As * (1 - Ad), Ad * (1 - As)
    elif overlap == CONJOINT: p0, p1, p2 = min(As, Ad), max(As - Ad, 0), max(Ad - As, 0)
    else: p0, p1, p2 = max(As + Ad - 1, 0), min(As, 1 - Ad), min(Ad, 1 - As)
    # 去预乘：源按 premultiplied_src；目标恒预乘。alpha 为 0 取 (0,0,0)
    cs = ([0.0] * 3 if As == 0 else [Rs / As, Gs / As, Bs / As]) if premultiplied_src else [Rs, Gs, Bs]
    cd = [0.0] * 3 if Ad == 0 else [Rd / Ad, Gd / Ad, Bd / Ad]
    X, Y, Z = xyz(name)
    f = f_hsl(name, cs, cd) if name.startswith("HSL_") else [f_sep(name, cs[i], cd[i]) for i in range(3)]
    return [f[i] * p0 + Y * cs[i] * p1 + Z * cd[i] * p2 for i in range(3)] + [X * p0 + Y * p1 + Z * p2]

def selftest():
    # 与 S2Harmony #65 单测同一组输入：src (0.8,0.2,0.6,0.5) 非预乘，dst (0.3,0.6,0.15,0.75) 预乘
    src, dst = (0.8, 0.2, 0.6, 0.5), (0.3, 0.6, 0.15, 0.75)
    cases = [("OVERLAY", 0, (0.49, 0.58, 0.24, 0.875)), ("SCREEN", 0, (0.58, 0.64, 0.405, 0.875)),
             ("MULTIPLY", DISJOINT, (0.48, 0.49, 0.28, 1.0)), ("MULTIPLY", CONJOINT, (0.26, 0.28, 0.11, 0.75)),
             ("SRC_IN", 0, (0.3, 0.075, 0.225, 0.375)), ("XOR", 0, (0.25, 0.325, 0.15, 0.5))]
    bad = 0
    for name, ov, want in cases:
        got = blend(name, ov, False, src, dst)
        ok = all(abs(g - w) < 1e-9 for g, w in zip(got, want)); bad += not ok
        print(("PASS" if ok else "FAIL"), name, ov, [round(x, 6) for x in got])
    # PINLIGHT 在 Cd ∈ [0,1] 上等于 Cs < 0.5 ? min(Cd, 2Cs) : max(Cd, 2Cs − 1)（逐格扫）
    for i in range(101):
        for j in range(101):
            cs, cd = i / 100, j / 100
            alt = min(cd, 2 * cs) if cs < 0.5 else max(cd, 2 * cs - 1)
            if abs(f_sep("PINLIGHT", cs, cd) - alt) > 1e-12: bad += 1; print("FAIL PINLIGHT", cs, cd); break
    print("PINLIGHT 四分支与 min/max 写法在 101×101 格上一致" if not bad else "")
    print(("✗ nv_blend_advanced_ref：%d 处不符" % bad) if bad else "✓ nv_blend_advanced_ref：自检全过（手算 %d 个 + PINLIGHT 101×101 格）" % len(cases))
    return bad

if __name__ == "__main__":
    if "--selftest" in sys.argv: sys.exit(1 if selftest() else 0)
    src, dst = (0.8, 0.2, 0.6, 0.5), (0.3, 0.6, 0.15, 0.75)
    for name, m in MODES.items():
        r = blend(name, UNCORRELATED, False, src, dst)
        print("    {0x%02x, {%s}},   // %s" % (m, ", ".join("%.9gf" % x for x in r), name))
