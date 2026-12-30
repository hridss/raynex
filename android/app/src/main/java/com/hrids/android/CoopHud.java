// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Objects;

/** 一个游戏窗口的队友箭头。宿主每次入房取得新的 Room，游戏线程只发布值快照。 */
public final class CoopHud {
    /** 对应 coop_arrow。rim 的坐标已由宿主投到小地图边缘，angle 是弧度，Y 向上。 */
    public record Arrow(int id, boolean rim, boolean nearby, float x, float y, float angle) {
        boolean valid() {
            return id >= 0 && id < 8 && Float.isFinite(x) && Float.isFinite(y) && Float.isFinite(angle);
        }

        float degrees() { return (float) Math.toDegrees(angle); }
    }

    /** 对应 coop_hud，arrows 只传前 count 项。空帧清除上一次显示的全部箭头。 */
    public record Frame(float cx, float cy, float scale, boolean fullMap, List<Arrow> arrows) {
        public Frame {
            List<Arrow> copy = new ArrayList<>();
            if (Float.isFinite(cx) && Float.isFinite(cy) && Float.isFinite(scale) && scale > 0
                    && arrows != null && arrows.size() <= 8) {
                for (Arrow arrow : arrows) if (arrow != null && arrow.valid()) copy.add(arrow);
            }
            arrows = Collections.unmodifiableList(copy);
        }

        Layout layout(int width, int height) {
            float sx = width / 1280f, sy = height / 720f;
            // 与 hud.m 一致，小地图等比，大地图两个轴分别跟随出图视口。
            if (!fullMap) sx = sy = Math.min(sx, sy);
            return new Layout(width * .5f + cx * sx, height * .5f - cy * sy, scale * sx, scale * sy);
        }

        float size(Arrow arrow) { return fullMap ? 1f : .60f * (arrow.nearby ? .72f : 1f); }
    }

    record Layout(float cx, float cy, float sx, float sy) {
        float x(Arrow arrow) { return cx + sx * arrow.x; }
        float y(Arrow arrow) { return cy - sy * arrow.y; }
    }

    private Runnable redraw;
    private Room room;
    private Frame latest;
    private boolean active, pending;

    CoopHud(Runnable redraw) { this.redraw = redraw; }

    public final class Room {
        private Room() {}

        public void publish(Frame frame) {
            synchronized (CoopHud.this) {
                if (room == this && active) update(frame == null || frame.arrows.isEmpty() ? null : frame);
            }
        }

        public void leave() {
            synchronized (CoopHud.this) {
                if (room != this) return;
                room = null;
                update(null);
            }
        }
    }

    synchronized Room openRoom() {
        if (redraw == null) return null;
        update(null);
        room = new Room();
        return room;
    }

    synchronized void setActive(boolean active) {
        this.active = active;
        if (!active) update(null);
    }

    // 与 take 共用一把锁。即便已有重绘在等，也要覆盖快照，尤其是最后一条空帧。
    private void update(Frame frame) {
        if (Objects.equals(latest, frame)) return;
        latest = frame;
        if (pending) return;
        pending = true;
        redraw.run();
    }

    synchronized Frame take() {
        pending = false;
        return latest;
    }

    synchronized void destroy() {
        room = null;
        latest = null;
        pending = false;
        redraw = null;   // 宿主还拿着旧 Room 时也不保留 View 和 Activity。
    }
}
