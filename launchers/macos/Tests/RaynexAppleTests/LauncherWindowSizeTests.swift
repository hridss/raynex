// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
import AppKit
import XCTest
@testable import RaynexApple

final class LauncherWindowSizeTests: XCTestCase {
    private let titlebar: CGFloat = 32

    /// 1440×900 笔记本：可见高 838，六成是 502.8，低于首页画得下的 630 → 取 630，宽 630×16÷9 = 1120，窗口高 630+32 = 662。
    func testLaptopFallsBackToHomeMinimum() {
        let size = AppSetup.defaultWindowSize(visibleSize: CGSize(width: 1440, height: 838), titlebar: titlebar)
        XCTAssertEqual(size.width, 1120, accuracy: 0.001)
        XCTAssertEqual(size.height, 662, accuracy: 0.001)
    }

    /// 2560×1440 外接屏：可见高 1380，六成 828，高于 630 → 内容 828 高、1472 宽，窗口高 860。
    func testExternalDisplayUsesSixtyPercentOfVisibleHeight() {
        let size = AppSetup.defaultWindowSize(visibleSize: CGSize(width: 2560, height: 1380), titlebar: titlebar)
        XCTAssertEqual(size.width, 1472, accuracy: 0.001)
        XCTAssertEqual(size.height, 860, accuracy: 0.001)
    }

    /// 竖屏 1080 宽：宽放不下 16:9，按宽度收（内容 607.5 高、1080 宽），窗口高 639.5。
    func testPortraitDisplayFitsWidthWithoutDistortingAspectRatio() {
        let size = AppSetup.defaultWindowSize(visibleSize: CGSize(width: 1080, height: 1840), titlebar: titlebar)
        XCTAssertEqual(size.width, 1080, accuracy: 0.001)
        XCTAssertEqual(size.height, 639.5, accuracy: 0.001)
    }
}
