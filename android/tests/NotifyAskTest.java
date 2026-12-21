// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package com.hrids.android;

import java.util.ArrayList;
import java.util.List;

/**
 * NotifyAsk（出包前问一次通知权限）宿主单测。假页面记账：发了几次请求、开始了几次出包；「重建」= 新建 NotifyAsk + 恢复实例状态，
 * 偏好（问过）与系统授权状态跨实例保留。期望值按规则手写：已授权直接开始；只问一次；等回答才开始；答什么都开始；重建不重复请求。
 * 每个用例出一行「✓ / ✗ 用例名」，有 ✗ 退 1（android/tests/notify_ask_test.py 的负对照按用例名核红在哪）。
 */
public final class NotifyAskTest {
    static final class Page implements NotifyAsk.Host {
        boolean granted, deniedBefore, asked;
        int requests, starts;
        public boolean granted() { return granted; }
        public boolean deniedBefore() { return deniedBefore; }
        public boolean asked() { return asked; }
        public void markAsked() { asked = true; }
        public void request() { requests++; }
        public void startPack() { starts++; }
    }

    static final List<String> failed = new ArrayList<>();
    static int checks;

    static void check(String name, boolean ok) {
        checks++;
        System.out.println((ok ? "✓ " : "✗ ") + name);
        if (!ok) failed.add(name);
    }

    public static void main(String[] args) {
        // ① 已授权：直接开始，不发请求
        Page p = new Page(); p.granted = true;
        new NotifyAsk(p).startClicked();
        check("已授权直接开始", p.requests == 0 && p.starts == 1);

        // ② 第一次没授权：请求一次、记下问过，回答前不开始
        p = new Page();
        NotifyAsk a = new NotifyAsk(p);
        a.startClicked();
        check("请求后等回答、回答前不开始", p.requests == 1 && p.starts == 0 && p.asked && a.waiting());

        // ③ 允许 / 禁止 / 被取消 都开始（answered 不看结果）
        a.answered();
        check("回答后开始出包", p.starts == 1 && !a.waiting());
        a.answered();
        check("重复投递的回答不再开始一次", p.starts == 1);

        // ④ 拒绝后再点开始出包：不再弹，直接开始（偏好记着问过）
        p.granted = false;
        new NotifyAsk(p).startClicked();
        check("拒绝后再点不再请求", p.requests == 1 && p.starts == 2);

        // ⑤ 偏好丢了但系统记得拒绝过（rationale）：也不再问
        Page q = new Page(); q.deniedBefore = true;
        new NotifyAsk(q).startClicked();
        check("系统记得拒绝过就不再请求", q.requests == 0 && q.starts == 1);

        // ⑥ 允许后：之后每次直接开始
        Page g = new Page();
        NotifyAsk ga = new NotifyAsk(g);
        ga.startClicked(); g.granted = true; ga.answered();
        new NotifyAsk(g).startClicked();
        check("允许后开始、之后直接开始", g.requests == 1 && g.starts == 2);

        // ⑦ 回答前页面被重建（旋转 / 回收）：新实例恢复「在等」，回答投给新实例 → 开始一次，不重复请求
        Page r = new Page();
        NotifyAsk before = new NotifyAsk(r);
        before.startClicked();
        boolean saved = before.waiting();
        NotifyAsk after = new NotifyAsk(r); after.restore(saved);
        after.answered();
        check("回答前重建：回答到新实例后开始、不重复请求", r.requests == 1 && r.starts == 1);

        // ⑧ 回答前重建且回答始终没到（授权页没了）：再点开始出包 → 直接开始，不再请求
        Page s = new Page();
        NotifyAsk s1 = new NotifyAsk(s);
        s1.startClicked();
        NotifyAsk s2 = new NotifyAsk(s); s2.restore(s1.waiting());
        s2.startClicked();
        check("回答前销毁、回答没到：重开后点开始不重复请求、出包能开始", s.requests == 1 && s.starts == 1 && !s2.waiting());

        // ⑨ 进程被杀（实例状态没了、偏好还在）：重开后点开始 → 不再请求，直接开始
        NotifyAsk s3 = new NotifyAsk(s);
        s3.startClicked();
        check("进程被杀后重开：不重复请求、出包能开始", s.requests == 1 && s.starts == 2);

        System.out.println((failed.isEmpty() ? "PASS" : "FAIL") + " NotifyAskTest: " + checks + " checks, " + failed.size() + " failed");
        if (!failed.isEmpty()) System.exit(1);
    }
}
