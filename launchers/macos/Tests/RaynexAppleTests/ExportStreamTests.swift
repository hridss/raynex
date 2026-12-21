// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
import Foundation
import AppKit
import XCTest
@testable import NX2AppleUI
import RaynexAppleAdapter

// 出包编排作业（export，剃刀 H13）的事件 → 出包页每个平台的结局。事件按 pack/jobs/export_plan.py 打出的形状手写，期望值手写：
//   Mac 那步成功（产物路径）、iPhone 那步磁盘满（码、建议取自子作业终态的诊断），整次出包「没全成」；只起一个 export 作业。
@MainActor final class ExportStreamTests: XCTestCase {
    func testExportEventsBecomePerPlatformOutcomes() async throws {
        _ = NSApplication.shared
        let root = FileManager.default.temporaryDirectory.appendingPathComponent("s2arm-export-" + UUID().uuidString)
        try FileManager.default.createDirectory(at: root.appendingPathComponent("Engine/pack/jobs"), withIntermediateDirectories: true)
        try Data().write(to: root.appendingPathComponent("Engine/pack/jobs/main.py"))
        defer { try? FileManager.default.removeItem(at: root) }
        let runner = ExportRunner()
        let model = RaynexLauncherModel(client: JobClient(environment: JobEnvironment(
            privateRoot: root, resources: root, library: root.appendingPathComponent("lib").path, libraryId: "fixture"), runner: runner))
        model.adbPresent = { false }   // 本机没有 adb：启动不问安卓手机（作业层会去下载 adb）
        model.refresh()
        for _ in 0..<300 where model.games.isEmpty { try? await Task.sleep(for: .milliseconds(10)) }
        let game = try XCTUnwrap(model.games.first)
        model.runExport(QueuedExport(game: game, platforms: [.ios, .mac], target: nil, spaceOverride: false))
        for _ in 0..<300 where !(model.session.map { if case .finished = $0.phase { return true }; return false } ?? false) { try? await Task.sleep(for: .milliseconds(10)) }
        let session = try XCTUnwrap(model.session)
        XCTAssertEqual(session.phase, .finished(.failed), "有平台没成：整次算没全成")
        let mac = try XCTUnwrap(session.export?.outcomes[.mac]), iphone = try XCTUnwrap(session.export?.outcomes[.ios])
        XCTAssertEqual(mac.state, .completed); XCTAssertEqual(mac.output, "/out/mac")
        XCTAssertEqual(iphone.state, .failed); XCTAssertEqual(iphone.code, "disk_full")
        XCTAssertEqual(iphone.message, "磁盘空间不足"); XCTAssertEqual(iphone.suggestion, "释放空间后重试")
        let startupReads: Set<String> = ["catalog", "storeMeta", "updateHints", "phoneOverview", "androidDevices"]
        XCTAssertEqual(runner.operations.filter { !startupReads.contains($0) }, ["export"], "只起一个出包编排作业")
        // 0.6.0 建议更新 / 总控台（开关后面）：只在启动器打开时读一次，出包中途重读游戏库不跟着起（原先每次重读都起，main 红在这里）
        XCTAssertEqual(runner.operations.filter { $0 == "updateHints" }.count, 1, "建议更新只在打开时比对一次")
        XCTAssertEqual(runner.operations.filter { $0 == "phoneOverview" }.count, 1, "总控台只在打开时读一次")
        XCTAssertEqual(runner.operations.filter { $0 == "androidDevices" }.count, 0, "本机没有 adb：启动不问安卓手机（不触发下载）")
        XCTAssertEqual(runner.operations.filter { $0 == "sgradeMac" }.count, 0, "S 级优化不再自动运行（11-18 维护者）：启动器打开不起 sgradeMac，玩家点了才升")
        let plan = try XCTUnwrap(runner.exportPlan)
        XCTAssertEqual(plan["source"] as? String, "inline")
        XCTAssertEqual(((plan["items"] as? [[String: Any]])?.first?["platforms"] as? [String]), ["iphone", "mac"])
    }

    // 重开启动器后「上次停在第几款」：被打断的那款优先，其次第一款还有排队的；都没有是 0（同 Windows BatchState.StoppedAt）
    func testBatchStoppedAt() {
        _ = NSApplication.shared
        let root = FileManager.default.temporaryDirectory.appendingPathComponent("s2arm-stopped-" + UUID().uuidString)
        let model = RaynexLauncherModel(client: JobClient(environment: JobEnvironment(privateRoot: root, resources: root, library: root.path, libraryId: "x")))
        func item(_ gid: String, _ r: [String: Any]) -> [String: Any] { ["gameId": gid, "platforms": ["iphone"], "results": ["iphone": r]] }
        let done = ["state": "completed"], pending = ["state": "pending"], interrupted: [String: Any] = ["state": "pending", "interrupted": true]
        model.batchState = ["batch": ["items": [item("A", done), item("B", ["state": "failed"]), item("C", pending), item("D", interrupted)]]]
        XCTAssertEqual(model.batchStoppedAt, 4, "被打断的那款（启动器退出时正在出）")
        model.batchState = ["batch": ["items": [item("A", done), item("B", pending), item("C", pending)]]]
        XCTAssertEqual(model.batchStoppedAt, 2, "没有被打断的：第一款排着队的")
        model.batchState = ["batch": ["items": [item("A", ["state": "cancelled"])]]]
        XCTAssertEqual(model.batchStoppedAt, 0)
    }
}

private final class ExportRunner: JobProcessRunner {
    final class Handle: JobProcessHandle { func terminate() {} }
    private(set) var operations: [String] = []
    private(set) var exportPlan: [String: Any]?

    func start(executable: URL, arguments: [String], environment: [String: String],
               onLine: @escaping (Data) -> Void, onStderr: @escaping (Data) -> Void,
               onExit: @escaping (Int32) -> Void) throws -> JobProcessHandle {
        objc_sync_enter(self); defer { objc_sync_exit(self) }   // 作业客户端在并发线程池里同时调 start：替身状态串行改（无锁并发追加数组会 SIGSEGV 带崩整个测试进程）
        guard let last = arguments.last, last.hasSuffix(".json"), let data = try? Data(contentsOf: URL(fileURLWithPath: last)),
              let request = (try? JSONSerialization.jsonObject(with: data)) as? [String: Any] else {
            DispatchQueue.main.async { onLine(Data("{}".utf8)); onExit(0) }
            return Handle()
        }
        let operation = request["operation"] as? String ?? "", task = request["taskId"] as? String ?? ""
        operations.append(operation)
        var lines: [[String: Any]] = []
        func event(_ type: String, _ extra: [String: Any]) { lines.append(["schema": 1, "taskId": task, "operation": operation, "type": type, "state": "running"].merging(extra) { $1 }) }
        if operation == "catalog" {
            lines.append(["schema": 1, "taskId": task, "type": "result", "state": "succeeded",
                          "result": ["games": [["id": "0100A", "name": "Alpha", "ready": true, "missing": []]], "keys": [:]]])
        } else if operation == "export" {
            exportPlan = request["plan"] as? [String: Any]
            let mac: [String: Any] = ["gameId": "0100A", "platform": "mac", "task": "\(task)-1", "index": 1, "count": 2]
            let iphone: [String: Any] = ["gameId": "0100A", "platform": "iphone", "task": "\(task)-2", "index": 2, "count": 2]
            event("step", ["step": mac])
            event("child", ["step": mac, "event": ["schema": 1, "taskId": "\(task)-1", "type": "progress", "state": "running", "done": 1, "total": 2, "message": "打包"]])
            event("stepEnded", ["step": mac, "outcome": ["state": "completed", "message": "操作完成", "outputPath": "/out/mac", "output": "/out/mac"]])
            event("step", ["step": iphone])
            event("child", ["step": iphone, "event": ["schema": 1, "taskId": "\(task)-2", "type": "result", "state": "failed", "message": "磁盘空间不足", "result": [:],
                                                       "diagnostics": [["severity": "error", "code": "disk_full", "summary": "磁盘空间不足", "suggestion": "释放空间后重试"]]]])
            event("stepEnded", ["step": iphone, "outcome": ["state": "failed", "message": "磁盘空间不足", "code": "disk_full"]])
            lines.append(["schema": 1, "taskId": task, "type": "result", "state": "succeeded", "message": "操作完成", "result": ["summary": ["total": 1]]])
        } else {
            lines.append(["schema": 1, "taskId": task, "type": "result", "state": "failed", "message": "Fixture failure", "result": [:]])
        }
        let ok = (lines.last?["state"] as? String) == "succeeded"
        DispatchQueue.main.async {
            for (n, l) in lines.enumerated() { var e = l; e["seq"] = n + 1; onLine(try! JSONSerialization.data(withJSONObject: e)) }
            onExit(ok ? 0 : 1)
        }
        return Handle()
    }
}
