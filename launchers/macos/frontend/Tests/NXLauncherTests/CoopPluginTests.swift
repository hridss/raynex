// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
import XCTest
@testable import NX2AppleUI

/// 按款联机插件描述符（pack/jobs/coop_plugin.py）在 Mac 启动设置里的解析：只认列出字段，房间码不随描述符进入界面。
final class CoopPluginTests: XCTestCase {
    func testParsesDescriptorAndConfig() throws {
        let raw: [String: Any] = [
            "pluginID": "s2a.coop.botw",
            "nameKey": "settings.coop",
            "available": true,
            "reason": "",
            "actions": ["join", "host"],
            "configVersion": 1,
            "apply": "restart",
            "build": ["required": "1.9.0", "actual": "1.9.0", "match": true],
            "config": ["remembered": true, "peer": "192.168.1.20:47000", "name": "N",
                       "armed": true, "armedMode": "guest", "hasCode": true,
                       "legacy": ["available": true, "peerMasked": "192.168.1.*:47000", "nameMasked": "N***"]],
        ]
        let p = try XCTUnwrap(LaunchPlugin(raw))
        XCTAssertEqual(p.id, "s2a.coop.botw")
        XCTAssertTrue(p.available)
        XCTAssertEqual(p.actions, ["join", "host"])
        XCTAssertEqual(p.buildRequired, "1.9.0")
        XCTAssertTrue(p.buildMatch)
        XCTAssertTrue(p.remembered)
        XCTAssertEqual(p.peer, "192.168.1.20:47000")
        XCTAssertTrue(p.armed)
        XCTAssertEqual(p.armedMode, "guest")
        XCTAssertTrue(p.hasCode)
        XCTAssertTrue(p.legacyAvailable)
        XCTAssertEqual(p.legacyPeerMasked, "192.168.1.*:47000")
        XCTAssertEqual(p.legacyNameMasked, "N***")
        XCTAssertFalse(p.duel, "没给决斗开关时按关渲染")
        XCTAssertTrue(p.rules.isEmpty, "没给房规时界面用本地缺省")
    }

    /// 房规与决斗开关随描述符进入设置页：作业层返回的键原样读到，不做猜测。
    func testParsesRulesAndDuel() throws {
        let raw: [String: Any] = [
            "pluginID": "s2a.coop.botw", "available": true, "actions": ["join", "host"],
            "config": ["configured": true, "enabled": false, "hasCode": true, "duel": true,
                       "rules": ["pvp": 0, "world": 1, "revive": 2, "enemy_hp": 150]],
        ]
        let p = try XCTUnwrap(LaunchPlugin(raw))
        XCTAssertTrue(p.configured)
        XCTAssertFalse(p.enabled, "关掉的配置：界面开关不显示为启用")
        XCTAssertTrue(p.hasCode)
        XCTAssertTrue(p.duel)
        XCTAssertEqual(p.rules["pvp"], 0)
        XCTAssertEqual(p.rules["revive"], 2)
        XCTAssertEqual(p.rules["enemy_hp"], 150)
    }

    func testBuildMismatchAndInvalidDescriptor() {
        let old: [String: Any] = [
            "pluginID": "s2a.coop.botw", "available": false, "reason": "build_mismatch", "actions": [],
            "build": ["required": "1.9.0", "actual": "1.8.0", "match": false],
        ]
        let p = LaunchPlugin(old)
        XCTAssertNotNil(p)
        XCTAssertFalse(p?.available ?? true)
        XCTAssertFalse(p?.buildMatch ?? true)
        XCTAssertEqual(p?.buildActual, "1.8.0")
        XCTAssertNil(LaunchPlugin(["nameKey": "settings.coop"]))
        XCTAssertEqual(LaunchPlugin.list(nil), [])
        XCTAssertEqual(LaunchPlugin.list([["pluginID": ""]]), [])
    }

    func testZeroOneAndTwoPlugins() {
        let a: [String: Any] = ["pluginID": "s2a.coop.botw", "available": true, "actions": ["join", "host"]]
        let b: [String: Any] = ["pluginID": "s2a.coop.other", "available": false, "actions": []]
        XCTAssertEqual(LaunchPlugin.list(nil).count, 0)
        XCTAssertEqual(LaunchPlugin.list([]).count, 0)
        XCTAssertEqual(LaunchPlugin.list([a]).count, 1)
        XCTAssertEqual(LaunchPlugin.list([a, b]).map(\.id), ["s2a.coop.botw", "s2a.coop.other"])
    }
}
