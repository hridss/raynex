// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

/**
 * 手柄四键布局（#528 第 10 项「按键自定义配置」打底）。排列字节照抄共用头 runtime/include/s2a_pad_face.h（Mac「自定义布局」用的同一个字节），
 * 预设与改键口径同 Mac launchers/macos/frontend/Sources/NX2Apple/ControllerFaceMapping.swift。
 * <ul>
 * <li>排列字节：按 Switch 的 A / B / X / Y 顺序各 2 位，写的是「由哪个实体键按出」（源编号）。</li>
 * <li>源编号：任天堂手柄按键帽字母 A / B / X / Y（右 / 下 / 上 / 左）；其余手柄按系统的 A / B / X / Y（下 / 右 / 左 / 上；PS 是 ✕ ○ □ △）。</li>
 * <li>一种排列让四个实体键都还能用；改一个键 = 和原来按出那个 Switch 键的实体键对调（{@link #assigning}）。</li>
 * <li>分两组各存一份（同 Mac schema 2）：Switch Pro / Joy-Con 一份、其余一份；缺省都是 0xe4（照键帽字母，即「自动」）。</li>
 * </ul>
 * 不依赖 Android；宿主单测 PadFaceTest 与 pad_face_reference_test（拿共用头编的 C 程序当参照）直接测。
 */
final class PadFace {
    static final int IDENTITY = 0xe4, SWITCH_POSITION = 0xb1;
    /** 布局名，值同 GamepadState.FACE_*：自动（照键帽字母）/ Switch 布局 / Xbox 布局 / 自定义。 */
    static final int AUTO = 0, SWITCH = 1, XBOX = 2, CUSTOM = 3;
    /** 实体键在手柄上的位置（界面写「A（下）」用）。 */
    static final int TOP = 0, BOTTOM = 1, LEFT = 2, RIGHT = 3;

    private PadFace() {}

    static int source(int map, int target) { return (map >> (target * 2)) & 3; }

    static boolean valid(int map) {
        if (map < 0 || map > 255) return false;
        int seen = 0;
        for (int i = 0; i < 4; i++) seen |= 1 << source(map, i);
        return seen == 15;
    }

    /** 低 4 位（按源编号）换成按 Switch A / B / X / Y 的位，其余位不动；排列不合法时按 0xe4（同 s2a_face_apply）。 */
    static int apply(int buttons, int map) {
        int result = buttons & ~15;
        if (!valid(map)) map = IDENTITY;
        for (int i = 0; i < 4; i++) result |= ((buttons >> source(map, i)) & 1) << i;
        return result;
    }

    /** 这个实体键现在按出哪个 Switch 键。 */
    static int target(int map, int source) {
        for (int t = 0; t < 4; t++) if (source(map, t) == source) return t;
        throw new IllegalArgumentException("not a permutation: " + map);
    }

    /** 让这个实体键按出 target：和原来按出 target 的那个实体键对调（同 Mac assigning(source:to:)）。 */
    static int assigning(int map, int source, int target) {
        int[] order = new int[4];
        for (int t = 0; t < 4; t++) order[t] = source(map, t);
        int from = target(map, source);
        int swap = order[from]; order[from] = order[target]; order[target] = swap;
        int out = 0;
        for (int t = 0; t < 4; t++) out |= order[t] << (t * 2);
        return out;
    }

    /** 布局名 → 这一组的排列（同 Mac switchPosition / xboxPosition；自动 = 照键帽字母 = 0xe4）。 */
    static int preset(int layout, boolean nintendo) {
        if (layout == SWITCH) return nintendo ? IDENTITY : SWITCH_POSITION;
        if (layout == XBOX) return nintendo ? SWITCH_POSITION : IDENTITY;
        return IDENTITY;
    }

    /** 排列 → 布局名（这一组）：0xe4 先认作自动，其次两种固定布局，都不是就是自定义。 */
    static int layoutOf(int map, boolean nintendo) {
        if (map == IDENTITY) return AUTO;
        if (map == preset(SWITCH, nintendo)) return SWITCH;
        if (map == preset(XBOX, nintendo)) return XBOX;
        return CUSTOM;
    }

    /**
     * 存的两组排列（没存过 / 不合法记 -1）→ 实际用的：合法就用存的，否则按老的 padFace 预设（两组同一个预设）换算。
     * 回 {其余手柄, 任天堂手柄}。
     */
    static int[] stored(int other, int nintendo, int layout) {
        return new int[]{valid(other) ? other : preset(layout, false), valid(nintendo) ? nintendo : preset(layout, true)};
    }

    /** 给这一组列的两个固定布局（同 Mac：默认 + 另一种常见布局）：其余手柄 Switch 布局，任天堂手柄 Xbox 布局。 */
    static int[] presets(boolean nintendo) { return new int[]{AUTO, nintendo ? XBOX : SWITCH}; }

    /**
     * GamepadState 记的四个面键（MainActivity 按位置记：右 / 下 / 上 / 左 = 位 0 / 1 / 2 / 3）→ 这一组的源编号序。
     * 任天堂手柄的键帽字母就在这些位置上（A 右、B 下、X 上、Y 左），原样；其余手柄系统的 A / B / X / Y 在下 / 右 / 左 / 上，两两对调。
     */
    static int sources(int positional, boolean nintendo) {
        int face = positional & 15;
        return nintendo ? face : ((face & 5) << 1) | ((face & 10) >> 1);
    }

    /** 源编号 → 位置。 */
    static int position(int source, boolean nintendo) {
        return nintendo ? new int[]{RIGHT, BOTTOM, TOP, LEFT}[source] : new int[]{BOTTOM, RIGHT, LEFT, TOP}[source];
    }
}
