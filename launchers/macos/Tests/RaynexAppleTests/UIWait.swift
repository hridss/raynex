// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
import AppKit
import XCTest
@testable import NX2AppleUI

/// 界面单测的等待：只按状态等，不按固定毫秒等（11-28：固定 80–350 ms 的 sleep 在门禁机高负载下会量到还没到位的界面，平时又白等）。
/// 按条件等：满足立刻返回，30 秒兜底，超时记一条失败、交给后面的断言报真实状态
@MainActor func waitForUI(_ ready: () -> Bool, file: StaticString = #filePath, line: UInt = #line) async throws {
    for _ in 0..<1500 {
        if ready() { return }
        try await Task.sleep(for: .milliseconds(20))
    }
    XCTAssertTrue(ready(), "界面未在 30 秒内完成状态切换", file: file, line: line)
}

/// 等界面落定：手柄控件登记与位置连续两次采样（间隔 10 ms）一样，最多 5 秒。只给「之后断言的是布局 / 截图 / 某件事没发生」的地方用；
/// 能写成具体条件的地方用 waitForUI
@MainActor func settledUI(_ window: NSWindow, _ registries: LauncherPadNavigation...) async throws {
    var last: String?
    let deadline = Date().addingTimeInterval(5)
    while Date() < deadline {
        await Task.yield()
        window.contentView?.layoutSubtreeIfNeeded()
        let now = registries.flatMap { $0.controlTargets(in: window) }.map { "\($0.id)@\($0.frame)" }.joined(separator: ";")
        if now == last { return }
        last = now
        try await Task.sleep(for: .milliseconds(10))
    }
}

/// 等「本该发生的都处理完了」，给断言「某件事没发生」用（11-28：原先固定 sleep 100–200 ms 再看）：
///   把此刻排在主线程队列里的回调（作业结局、排队作业的接起、状态变化后的下一步，都在主线程上 FIFO 跑）连跑三轮排空，
///   再给执行器一个在途数（替身有就传，没有传 0）要是 0。模型起作业是同步建会话的，排空之后模型和执行器都还没有这单，才是真没发生
@MainActor func drainMainQueue(inflight: () -> Int = { 0 }) async throws {
    var quiet = 0
    for _ in 0..<1500 {
        await withCheckedContinuation { (c: CheckedContinuation<Void, Never>) in DispatchQueue.main.async { c.resume() } }
        await Task.yield()
        if inflight() == 0 { quiet += 1; if quiet >= 3 { return } } else { quiet = 0; try await Task.sleep(for: .milliseconds(10)) }
    }
    XCTFail("30 秒内主线程队列 / 执行器没排空")
}
