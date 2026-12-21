// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
import Foundation
import XCTest
@testable import NX2AppleUI
import RaynexAppleAdapter

/// 启动设置页的金手指（11-12，作业层 pack/jobs/cheats.py）：假作业执行器回 community 结果，模型读出列表（来源 / 作者 / 版本不对的原因），
/// 开关与导入走 communitySave、请求带 cheats / cheatsImport 键。期望值手写
@MainActor final class LaunchCheatsTests: XCTestCase {
    private var root: URL!
    private var runner: CheatsRunner!
    private var model: RaynexLauncherModel!
    private let gid = "01001B300B9BE000"

    override func setUp() async throws {
        root = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        let jobs = root.appendingPathComponent("Engine/pack/jobs")
        try FileManager.default.createDirectory(at: jobs, withIntermediateDirectories: true)
        try Data().write(to: jobs.appendingPathComponent("main.py"))
        runner = CheatsRunner()
        model = RaynexLauncherModel(client: JobClient(environment: JobEnvironment(
            privateRoot: root, resources: root, library: root.appendingPathComponent("lib").path, libraryId: "fixture"), runner: runner))
    }

    /// 拆夹具前先收住本用例发起的作业（11-28 门禁偶发红：testCrashNoticeDoesNotBlockPlay 开局后模型还会接着起刷新类作业，
    ///   高负载下排到删根之后，读不到请求文件，XCTUnwrap 把失败记到下一个用例头上）：先关替身执行器（之后再起的作业不读请求、直接按取消抛），
    ///   按条件等在途作业收尾（30 秒兜底），断言没有在途作业，最后才删临时根——作业不跨用例
    override func tearDown() async throws {
        runner.close()
        for _ in 0..<1500 where runner.inflight > 0 { try await Task.sleep(for: .milliseconds(20)) }
        XCTAssertEqual(runner.inflight, 0, "tearDown 结束时本用例不该还有在途作业")
        try? FileManager.default.removeItem(at: root)
    }

    func testListToggleAndImport() async throws {
        let (_, _, list, reason) = try await model.launchSettingsAll(gid)
        XCTAssertEqual(runner.requests.last?["operation"] as? String, "community")
        XCTAssertEqual(reason, "")
        XCTAssertEqual(list.map(\.id), ["2607A74F5DF7754C.nxcheats.txt/Infinite Health", "old.txt/A"])
        XCTAssertEqual(list.map(\.fromLibrary), [true, false])
        XCTAssertEqual([list[0].repo, list[0].author, list[0].license, "\(list[0].ok)"], ["bad1dea/NXCheats", "bad1dea", "MIT", "true"])
        XCTAssertEqual(["\(list[1].ok)", list[1].reason], ["false", "版本不对：金手指是 1111111111111111，这份游戏是 2607A74F5DF7754C。"])

        _ = try await model.launchSettingsAll(gid, cheats: ["2607A74F5DF7754C.nxcheats.txt/Infinite Health": true])
        let save = try XCTUnwrap(runner.requests.last)
        XCTAssertEqual(save["operation"] as? String, "communitySave")
        XCTAssertEqual(save["cheats"] as? [String: Bool], ["2607A74F5DF7754C.nxcheats.txt/Infinite Health": true])

        _ = try await model.launchSettingsAll(gid, cheatsImport: ["/tmp/a.txt"])
        XCTAssertEqual(runner.requests.last?["cheatsImport"] as? [String], ["/tmp/a.txt"])
    }

    func testCheatTogglesRemainAvailableDuringPlay() {
        model.playSession = JobSession(kind: .play, gameID: gid, name: "Fixture")
        XCTAssertTrue(model.gameFilesHeld(gid), "other game settings stay locked during play")
        XCTAssertFalse(model.gameFilesHeld(gid, includingPlay: false), "the shared cheat switch remains available")
        model.session = JobSession(kind: .setupLibrary, gameID: nil, name: "Fixture")
        XCTAssertTrue(model.gameFilesHeld(gid, includingPlay: false), "whole-library jobs still lock the cheat switch")
    }

    func testGamePanelFileChangesAreVisibleWhileSettingsIsOpen() throws {
        let directory = root.appendingPathComponent("cheats")
        try FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true)
        let initial = LaunchCheatFiles(in: directory)
        let key = "fixture.txt/Register check"
        let enabled = directory.appendingPathComponent("enabled.txt")
        let status = directory.appendingPathComponent("status.txt")
        try Data("\(key)\n".utf8).write(to: enabled, options: .atomic)
        let checked = LaunchCheatFiles(in: directory)
        XCTAssertNotEqual(initial, checked)
        XCTAssertEqual(checked.enabled, Data("\(key)\n".utf8))
        try Data("\(key)\t生效中\n".utf8).write(to: status, options: .atomic)
        let active = LaunchCheatFiles(in: directory)
        XCTAssertNotEqual(checked, active)
        XCTAssertEqual(active.status, Data("\(key)\t生效中\n".utf8))
        XCTAssertEqual(active, LaunchCheatFiles(in: directory))
        try Data().write(to: enabled, options: .atomic)
        XCTAssertNotEqual(active, LaunchCheatFiles(in: directory))
    }

    /// S 级每类状态（作业层 sgradeState，定稿表）：模型按类读出状态 / 自动关原因与时间 / 版本；「重新打开」走 sgradeReenable、带 key
    func testSgradeStateAndReenable() async throws {
        runner.sgrade = ["widescreen": ["state": "off_auto", "autoOff": ["cause": "crash", "at": 1794740000]],
                         "fps": ["state": "version", "versions": ["mine": "1.0.2", "available": ["1.0.4"]]]]
        let full = try await model.launchSettingsFull(gid)
        XCTAssertEqual(full.4["widescreen"]?.state, "off_auto")
        XCTAssertEqual(full.4["widescreen"]?.autoOffCause, "crash")
        XCTAssertEqual(full.4["widescreen"]?.autoOffAt, Date(timeIntervalSince1970: 1794740000))
        XCTAssertEqual([full.4["fps"]?.mine, full.4["fps"]?.available.first], ["1.0.2", "1.0.4"])
        runner.sgrade = [:]
        let empty = try await model.launchSettingsFull(gid).4
        XCTAssertTrue(empty.isEmpty, "作业层没出 sgradeState：空，界面不画状态句")

        try await model.sgradeReenable(gid, key: "fullscreen")
        XCTAssertEqual(runner.requests.last?["operation"] as? String, "sgradeReenable")
        XCTAssertEqual(runner.requests.last?["key"] as? String, "fullscreen")
    }

    /// 资源替换类 mod（11-15，作业层 pack/jobs/mods.py）：导入 / 删除走 communitySave、请求带 modsImport / modsRemove；模型读出列表与导入说明
    func testModsImportRemoveAndList() async throws {
        runner.mods = [["name": "HD Textures", "files": 2, "bytes": 3]]
        runner.modsImported = ["imported": ["HD Textures"], "notes": ["「HD Textures」带 1 份代码补丁：重新打包这款（或 S 级优化升级）后生效"]]
        let full = try await model.launchSettingsFull(gid, modsImport: ["/tmp/pack.zip"])
        XCTAssertEqual(runner.requests.last?["operation"] as? String, "communitySave")
        XCTAssertEqual(runner.requests.last?["modsImport"] as? [String], ["/tmp/pack.zip"])
        XCTAssertEqual(full.5.items.map(\.id), ["HD Textures"])
        XCTAssertEqual([full.5.items[0].files, Int(full.5.items[0].bytes)], [2, 3])
        XCTAssertEqual(full.5.imported, ["HD Textures"])
        XCTAssertEqual(full.5.notes.count, 1)
        _ = try await model.launchSettingsFull(gid, modsRemove: ["HD Textures"])
        XCTAssertEqual(runner.requests.last?["modsRemove"] as? [String], ["HD Textures"])
        XCTAssertEqual(full.5.items.map(\.enabled), [true], "作业层没给 enabled = 开着（旧作业层）")
        runner.mods = [["name": "HD Textures", "enabled": false, "files": 2, "bytes": 3]]
        let off = try await model.launchSettingsFull(gid, modsEnable: ["HD Textures": false])
        XCTAssertEqual(runner.requests.last?["modsEnable"] as? [String: Bool], ["HD Textures": false])
        XCTAssertEqual(off.5.items.map(\.enabled), [false])
    }

    /// 上次开着某几条时异常退出（11-13 维护者改定：不问）：作业层已关掉；开始游戏照常开局，同时通知关了什么、回 crashAnswer=ack 清记录
    func testCrashNoticeDoesNotBlockPlay() async throws {
        runner.crashed = ["Infinite Health", "One Hit Kill"]
        let game = GameSummary(id: gid, name: "D3")
        model.play(game, uiLanguage: nil)
        // 按条件等开局请求到位，30 秒兜底（原先 200×10 ms = 2 秒，门禁机负载 30–50 时作业链来不及走完会假红）
        for _ in 0..<1500 where !runner.requests.contains(where: { $0["operation"] as? String == "launch" }) { try await Task.sleep(for: .milliseconds(20)) }
        XCTAssertEqual(model.crashPrompt?.names, ["Infinite Health", "One Hit Kill"])                       // 通知内容
        XCTAssertEqual(runner.requests.first { $0["crashAnswer"] != nil }?["crashAnswer"] as? String, "ack")
        XCTAssertTrue(runner.requests.contains { $0["operation"] as? String == "launch" })               // 照常开局
    }
}

/// 假作业执行器：community / communitySave 都回同一份带金手指的结果，记下请求
private final class CheatsRunner: JobProcessRunner {
    final class Handle: JobProcessHandle { func terminate() {} }
    var requests: [[String: Any]] = []
    var crashed: [String] = []
    var mods: [[String: Any]] = []
    var modsImported: [String: Any]? = nil
    var sgrade: [String: Any] = [:]
    private var closed = false
    private var running = 0
    /// 已起、还没回结局的作业数（start 里加、回结局时减；都在锁里）
    var inflight: Int { objc_sync_enter(self); defer { objc_sync_exit(self) }; return running }
    /// 用例收尾：之后再起的作业不读请求文件、直接按取消抛（模型 try? 吞掉），不碰马上要删的临时根
    func close() { objc_sync_enter(self); closed = true; objc_sync_exit(self) }

    func start(executable: URL, arguments: [String], environment: [String: String],
               onLine: @escaping (Data) -> Void, onStderr: @escaping (Data) -> Void,
               onExit: @escaping (Int32) -> Void) throws -> JobProcessHandle {
        objc_sync_enter(self); defer { objc_sync_exit(self) }   // 作业客户端在并发线程池里同时调 start：替身状态串行改（无锁并发追加数组会 SIGSEGV 带崩整个测试进程）
        if closed { throw CancellationError() }   // 用例已在收尾：不再读请求、不再回事件
        running += 1
        let url = URL(fileURLWithPath: try XCTUnwrap(arguments.last))
        let request = try XCTUnwrap(JSONSerialization.jsonObject(with: Data(contentsOf: url)) as? [String: Any])
        DispatchQueue.main.async { [self] in
            requests.append(request)
            let cheats: [String: Any] = ["reason": "", "items": [
                ["key": "2607A74F5DF7754C.nxcheats.txt/Infinite Health", "name": "Infinite Health", "enabled": false, "ok": true, "reason": "",
                 "from": "library", "repo": "bad1dea/NXCheats", "author": "bad1dea", "license": "MIT", "status": ""],
                ["key": "old.txt/A", "name": "A", "enabled": false, "ok": false, "reason": "版本不对：金手指是 1111111111111111，这份游戏是 2607A74F5DF7754C。",
                 "from": "player", "repo": "", "author": "", "license": "", "status": ""]]]
            let event: [String: Any] = ["schema": 1, "taskId": request["taskId"]!, "type": "result", "state": "succeeded",
                                        "result": ["mac": [:], "graphics": [], "cheats": cheats,
                                                   "crashed": crashed.map { ["kind": "cheat", "key": "f.txt/" + $0, "name": $0] },
                                                   "sgradeState": sgrade, "mods": mods].merging(modsImported.map { ["modsImported": $0] } ?? [:]) { a, _ in a }, "message": ""]
            onLine(try! JSONSerialization.data(withJSONObject: event))
            onExit(0)
            objc_sync_enter(self); running -= 1; objc_sync_exit(self)
        }
        return Handle()
    }
}
