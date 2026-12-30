// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import java.util.ArrayList;
import java.util.List;

public final class CoopHudTest {
    private static int checks;

    private static void check(boolean condition, String message) {
        checks++;
        if (!condition) throw new AssertionError(message);
    }

    private static void near(float expected, float actual, String message) {
        check(Math.abs(expected - actual) < .001f, message + " expected=" + expected + " actual=" + actual);
    }

    private static final CoopHud.Arrow RIM = new CoopHud.Arrow(0, true, false, 0, 76, 0);
    private static final CoopHud.Arrow CLOSE = new CoopHud.Arrow(7, false, true, -3, 2, 1);
    private static final CoopHud.Frame MINI = new CoopHud.Frame(510, -240, 1, false, List.of(RIM, CLOSE));
    private static final CoopHud.Frame MAP = new CoopHud.Frame(0, 0, 1, true,
        List.of(new CoopHud.Arrow(3, false, false, 320, -180, (float) Math.PI / 2)));

    private static void projection() {
        // 1600×720 的小地图保持等比。宿主已把远处的箭头放在半径 76 上。
        CoopHud.Layout mini = MINI.layout(1600, 720);
        near(1310, mini.x(RIM), "center plus cx");
        near(524, mini.y(RIM), "rim north, Y up");
        near(.60f, MINI.size(RIM), "normal minimap size");
        near(.432f, MINI.size(CLOSE), "nearby shrinks");
        CoopHud.Layout scaled = new CoopHud.Frame(510, -240, .5f, false, List.of(CLOSE)).layout(1280, 720);
        near(1148.5f, scaled.x(CLOSE), "scale offsets only");
        near(599, scaled.y(CLOSE), "scale does not move center");

        CoopHud.Layout full = MAP.layout(1600, 720);
        CoopHud.Arrow peer = MAP.arrows().get(0);
        near(1200, full.x(peer), "map stretches horizontally");
        near(540, full.y(peer), "map preserves vertical scale");
        near(1, MAP.size(peer), "full map size");
        near(90, peer.degrees(), "radians to degrees before Y flip");
        near(1440, MAP.layout(1920, 1080).x(peer), "recompute for resized window");
    }

    private static void lifecycle() throws InterruptedException {
        int[] draws = {0};
        CoopHud hud = new CoopHud(() -> draws[0]++);
        CoopHud.Room first = hud.openRoom();
        first.publish(MINI);
        check(hud.take() == null && draws[0] == 0, "no surface yet");
        hud.setActive(true);
        ArrayList<CoopHud.Arrow> source = new ArrayList<>(MINI.arrows());
        first.publish(new CoopHud.Frame(510, -240, 1, false, source));
        source.clear();
        check(MINI.equals(hud.take()), "immutable copy with both players including id zero");
        first.publish(MINI);
        check(draws[0] == 1, "equal snapshot does not request another draw");
        first.leave();
        check(hud.take() == null, "leave clears the last frame");
        first.publish(MINI);
        first.leave();
        check(hud.take() == null && draws[0] == 2, "closed room rejects late data");

        CoopHud.Room second = hud.openRoom();
        Thread host = new Thread(() -> {
            second.publish(MINI);
            second.publish(MAP);
            second.publish(new CoopHud.Frame(0, 0, 0, false, List.of()));
        });
        host.start();
        host.join();
        check(draws[0] == 3 && hud.take() == null, "empty frame wins while UI busy");
        second.publish(MAP);
        check(MAP.equals(hud.take()), "open map");
        second.publish(MINI);
        check(MINI.equals(hud.take()), "close map replaces full frame");
        second.publish(null);
        check(hud.take() == null, "hide");
        second.publish(MAP);
        CoopHud.Room next = hud.openRoom();
        check(hud.take() == null, "room replacement clears before first packet");
        next.publish(MINI);
        second.publish(MAP);
        second.leave();
        check(MINI.equals(hud.take()), "old publish and leave cannot affect replacement");
        hud.setActive(false);
        next.publish(MAP);
        hud.setActive(true);
        check(hud.take() == null, "resume needs a fresh frame");
        next.publish(MINI);
        hud.destroy();
        int before = draws[0];
        next.publish(MAP);
        next.leave();
        hud.destroy();
        check(hud.openRoom() == null && hud.take() == null && draws[0] == before, "destroy revokes pending and late draws");

        CoopHud recreated = new CoopHud(() -> draws[0]++);
        recreated.setActive(true);
        CoopHud.Room fresh = recreated.openRoom();
        check(recreated.take() == null, "new Activity has no old arrows");
        fresh.publish(MAP);
        check(MAP.equals(recreated.take()), "new Activity accepts its own frame");
        fresh.publish(new CoopHud.Frame(0, 0, Float.NaN, true, List.of(RIM)));
        check(recreated.take() == null, "invalid transform clears");
        fresh.publish(new CoopHud.Frame(0, 0, 1, false, List.of(
            new CoopHud.Arrow(8, false, false, 0, 0, 0),
            new CoopHud.Arrow(1, false, false, Float.NaN, 0, 0), RIM)));
        check(recreated.take().arrows().equals(List.of(RIM)), "discard invalid slots independently");
        fresh.publish(new CoopHud.Frame(0, 0, 1, true, java.util.Collections.nCopies(9, RIM)));
        check(recreated.take() == null, "count outside coop_hud capacity");
    }

    public static void main(String[] args) throws InterruptedException {
        projection();
        lifecycle();
        System.out.println("CoopHudTest: PASS (" + checks + " checks)");
    }
}
