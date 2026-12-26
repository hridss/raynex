// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
import AppKit
import XCTest
@testable import RaynexApple

/// 主窗口 16:9 锁定的目标窗口尺寸（App.swift WindowAspectMath）。数字手算：内容高 = 内容宽 × 9 ÷ 16，窗口高 = 内容高 + 标题栏 32。
final class LauncherWindowAspectTests: XCTestCase {
    private let ratio = NSSize(width: 16, height: 9)
    private let chrome = NSSize(width: 0, height: 32)          // 标题栏
    private let minimum = NSSize(width: 800, height: 450)      // 界面自己的最小内容尺寸

    /// 12-26 崩溃现场：1280×800 屏默认窗口 854 宽，可见内容 854×450。目标是内容 480 高（854×9÷16=480.375）→ 宽 480×16÷9=853，
    /// 窗口 853×512。按整窗定高只有 480，比最小窗口 482 还矮，AppKit 会弹回来、clamp 再压回去，互推直到 abort。
    func testTargetHeightComesFromVisibleContent() {
        let target = WindowAspectMath.frameSize(content: NSSize(width: 854, height: 450), chrome: chrome, minimumContent: minimum, ratio: ratio)
        XCTAssertEqual(target.width, 853)
        XCTAssertEqual(target.height, 512)
    }

    /// 拖高后回到比例：内容 1200×900 → 高 1200×9÷16 = 675，窗口 1200×707。
    func testTallerContentShrinksBackToRatio() {
        let target = WindowAspectMath.frameSize(content: NSSize(width: 1200, height: 900), chrome: chrome, minimumContent: minimum, ratio: ratio)
        XCTAssertEqual(target.width, 1200)
        XCTAssertEqual(target.height, 707)
    }

    /// 正好是比例尺寸（内容 800×450）：不动，clamp 不能每帧都 setFrame。
    func testMinimumSizeNeedsNoChange() {
        let target = WindowAspectMath.frameSize(content: NSSize(width: 800, height: 450), chrome: chrome, minimumContent: minimum, ratio: ratio)
        XCTAssertEqual(target.width, 800)
        XCTAssertEqual(target.height, 482)
    }

    /// 比例算出的窗口比最小内容尺寸还矮（内容 780 宽 → 439 < 450）：按最小高度定宽，不往最小尺寸里压。
    func testTargetNeverGoesBelowMinimumContent() {
        let target = WindowAspectMath.frameSize(content: NSSize(width: 780, height: 450), chrome: chrome, minimumContent: minimum, ratio: ratio)
        XCTAssertEqual(target.width, 800)
        XCTAssertEqual(target.height, 482)
    }

    /// 首页画得下的最小内容尺寸 1120×630 是下限：854 宽的内容 480 高不够，直接补到 1120×630（窗口 1120×662）。
    func testTargetNeverGoesBelowHomeMinimum() {
        let target = WindowAspectMath.frameSize(content: NSSize(width: 854, height: 450), chrome: chrome,
                                                minimumContent: NSSize(width: 1120, height: 630), ratio: ratio)
        XCTAssertEqual(target.width, 1120)
        XCTAssertEqual(target.height, 662)
    }
}
