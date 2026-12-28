import XCTest
@testable import NXCore

/// 面键定位（v3）：按玩家自己按出来的四侧记下系统键名，排出任天堂位序 A / B / X / Y 各读哪颗系统键。
/// 期望按任天堂位序（A 东 / B 南 / X 北 / Y 西）手写，逐种排法各算一遍。
final class PadProbeTests: XCTestCase {
    func testXboxArrangement() {
        // Xbox 手柄：A 在下、B 在右、X 在左、Y 在上
        var p = PadProbe()                                        // 按定位页的提示顺序：上 / 右 / 下 / 左
        XCTAssertTrue(p.record("Button Y", at: .top))
        XCTAssertTrue(p.record("Button B", at: .right))
        XCTAssertTrue(p.record("Button A", at: .bottom))
        XCTAssertFalse(p.record("Button B", at: .left))           // B 已经记在右：同一颗键不能占两格
        XCTAssertTrue(p.record("Button X", at: .left))
        XCTAssertEqual(p.order(), [1, 0, 3, 2])                    // 任天堂 A 读右 = B、B 读下 = A、X 读上 = Y、Y 读左 = X
        XCTAssertEqual(p.summary, "B A Y X")
        XCTAssertEqual(PadProbeFile.document(for: p, active: true),
                       PadProbeFile.Document(on: true, step: 4, edges: [3, 1, 0, 2]))   // 上 / 右 / 下 / 左 = Y / B / A / X
    }

    func testSwitchArrangement() {
        // Switch Pro：A 在右、B 在下、X 在上、Y 在左
        var p = PadProbe()
        _ = p.record("Button A", at: .right)
        _ = p.record("Button X", at: .top)
        _ = p.record("Button B", at: .bottom)
        _ = p.record("Button Y", at: .left)
        XCTAssertEqual(p.order(), [0, 1, 2, 3])
        XCTAssertEqual(PadProbeFile.document(for: p, active: true),
                       PadProbeFile.Document(on: true, step: 4, edges: [2, 0, 1, 3]))
    }

    func testWiredBackwardsArrangement() {
        // 第三方壳 / Boot Camp 中间层把名字接反：系统 A 在左、B 在上、X 在下、Y 在右 —— 照样按实际方位算，不按型号猜
        var p = PadProbe()
        _ = p.record("Button Y", at: .right)
        _ = p.record("Button B", at: .top)
        _ = p.record("Button X", at: .bottom)
        _ = p.record("Button A", at: .left)
        XCTAssertEqual(p.order(), [3, 2, 1, 0])
    }

    func testIncompleteAndDuplicateReadingsGiveNoOrder() {
        var p = PadProbe()
        _ = p.record("Button Y", at: .top)
        _ = p.record("Button B", at: .right)
        _ = p.record("Button X", at: .bottom)
        XCTAssertNil(p.order())                                  // 只记了三侧
        XCTAssertEqual(PadProbeFile.document(for: p, active: true).on, false)   // 没量全：宿主不采信
        XCTAssertTrue(p.record("Button A", at: .left))
        XCTAssertEqual(p.order(), [1, 2, 3, 0])                  // 任天堂 A 读右 = B(1)、B 读下 = X(2)、X 读上 = Y(3)、Y 读左 = A(0)
        var q = PadProbe()
        _ = q.record("Button A", at: .top)
        _ = q.record("Button B", at: .right)
        _ = q.record("Button B", at: .bottom)                     // 重复读数
        _ = q.record("Button X", at: .left)
        XCTAssertNil(q.order())
    }

    func testRejectsUnknownButtonNames() {
        var p = PadProbe()
        XCTAssertFalse(p.record("Button Home", at: .top))
        XCTAssertTrue(p.edgeKeys.isEmpty)
    }

    func testFileRoundTrip() {
        // 写到一半的定位记录读回来接着用：上 / 右 已读，下 / 左 还没
        let doc = PadProbeFile.Document(on: false, step: 2, edges: [-1, 1, 3, -1])   // 上 / 右 / 下 / 左
        let p = PadProbeFile.probe(from: doc)
        XCTAssertEqual(p.edgeKeys[.right], "Button B")
        XCTAssertEqual(p.edgeKeys[.bottom], "Button Y")
        XCTAssertNil(p.edgeKeys[.left])
        XCTAssertFalse(p.isComplete)
    }
}
