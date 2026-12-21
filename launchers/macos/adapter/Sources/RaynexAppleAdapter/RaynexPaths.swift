import Foundation

/// 游戏库结构 P3：玩家指定的库是入口，私有目录（~/Library/Application Support/Raynex）只留设置、密钥和控制口文件。
/// 新旧前端算「日志 / 任务记录在哪」「缺省库放哪」都只调这里（后端同一规则在 pack/jobs/core.py logs_root、layout.py relocate_default）。
public enum S2ArmPaths {
    /// 前端缺省的私有目录；用 --data-root 指定了别的数据目录（测试、多开）时缺省库仍放在数据目录里，不写到玩家主目录。
    public static var standardPrivateRoot: URL {
        FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("Raynex")
    }

    /// 改名前的私有目录（S2Arm）：启动时 migrateStandardPrivateRoot 把旧目录改名到 Raynex；改名没成（有文件占着）就继续用旧的。
    public static var legacyStandardPrivateRoot: URL {
        FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("S2Arm")
    }

    /// 启动时把旧私有目录 S2Arm 改名到 Raynex（同卷一条改名，设置 / 密钥不用重设）；新目录已在 / 改名失败就返回旧的，数据不动。
    @discardableResult
    public static func migrateStandardPrivateRoot() -> URL {
        let fm = FileManager.default
        let old = legacyStandardPrivateRoot, new = standardPrivateRoot
        if !fm.fileExists(atPath: new.path) && fm.fileExists(atPath: old.path) {
            do { try fm.moveItem(at: old, to: new) } catch { return old }
        }
        return !fm.fileExists(atPath: new.path) && fm.fileExists(atPath: old.path) ? old : new
    }

    /// 这个路径是不是标准私有目录（新旧名字都算）。
    static func isStandardPrivateRoot(_ url: URL) -> Bool {
        let p = url.standardizedFileURL.path
        return p == standardPrivateRoot.standardizedFileURL.path || p == legacyStandardPrivateRoot.standardizedFileURL.path
    }

    /// 新装的缺省游戏库：~/Raynex（访达里看得见）；自定义数据目录时是数据目录下的「游戏库」。
    public static func defaultLibrary(privateRoot: URL) -> URL {
        isStandardPrivateRoot(privateRoot)
            ? FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Raynex", isDirectory: true)
            : privateRoot.appendingPathComponent("游戏库", isDirectory: true)
    }

    /// 该用的缺省游戏库：改名前的 ~/S2Arm 还有库、~/Raynex 还没有时先用旧的（作业层 layout.relocate_default 会把它改名到 ~/Raynex）。
    public static func resolvedDefaultLibrary(privateRoot: URL) -> URL {
        let def = defaultLibrary(privateRoot: privateRoot)
        guard isStandardPrivateRoot(privateRoot) else { return def }
        let fm = FileManager.default
        let legacy = FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("S2Arm", isDirectory: true)
        return !fm.fileExists(atPath: def.path) && fm.fileExists(atPath: legacy.path) ? legacy : def
    }

    /// 设置里记的库路径，按后端搬库标记（<私有目录>/library-relocate.json，旧默认库同盘改名到 ~/Raynex 时写）换成现在的位置：
    /// 记的是搬走前的旧路径、新位置有库标识、旧位置没有，就用新位置；其余原样。
    public static func library(privateRoot: URL, saved: String) -> String {
        guard !saved.isEmpty,
              let data = try? Data(contentsOf: privateRoot.appendingPathComponent("library-relocate.json")),
              let note = (try? JSONSerialization.jsonObject(with: data)) as? [String: Any],
              let from = note["from"] as? String, let to = note["to"] as? String,
              URL(fileURLWithPath: from).standardizedFileURL.path == URL(fileURLWithPath: saved).standardizedFileURL.path else { return saved }
        let fm = FileManager.default
        guard fm.fileExists(atPath: URL(fileURLWithPath: to).appendingPathComponent(".s2arm-library.json").path),
              !fm.fileExists(atPath: URL(fileURLWithPath: saved).appendingPathComponent(".s2arm-library.json").path) else { return saved }
        return to
    }

    /// 设置文件 preferences.json 里的库路径（已按搬库标记换过）；没有就空串。
    public static func savedLibrary(privateRoot: URL) -> String {
        guard let data = try? Data(contentsOf: privateRoot.appendingPathComponent("preferences.json")),
              let p = (try? JSONSerialization.jsonObject(with: data)) as? [String: Any] else { return "" }
        return library(privateRoot: privateRoot, saved: p["library"] as? String ?? "")
    }

    /// 任务日志 + 任务记录（logs/jobs/）的目录：固定 <私有目录>/logs，同作业层 core.logs_root（剃刀 H6 / W18：原先「库建好放库里、否则私有目录」，
    /// 后端和三个前端各算一遍）。旧位置 <库>/logs 里的由作业层建任务时迁回。
    public static func logsRoot(privateRoot: URL) -> URL {
        privateRoot.appendingPathComponent("logs")
    }

    /// 任务记录目录 logs/jobs/。
    public static func jobsDir(privateRoot: URL) -> URL {
        logsRoot(privateRoot: privateRoot).appendingPathComponent("jobs")
    }
}
