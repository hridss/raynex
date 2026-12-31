import SwiftUI

/// 设置页「在线联机（Nextendo）」：状态 / 开关 / 登录 / 退出。
/// 后端在 pack/jobs/nextendo.py（OAuth PKCE + 回环回调，写 privateRoot/nextendo.json），
/// 起局时由 build.runtime_env 注入 NEXTENDO_CONFIG。登录会阻塞到浏览器回调（最长 5 分钟）。
struct NextendoPanel: View {
    @EnvironmentObject var store: Store
    @State private var status: [String: Any] = [:]
    @State private var busy = false

    private var linked: Bool { status["linked"] as? Bool == true }
    private var enabled: Bool { status["enabled"] as? Bool == true }
    private var account: String {
        let name = status["username"] as? String ?? ""
        let code = status["friendCode"] as? String ?? ""
        guard linked else { return L("未登录") }
        return L("已登录：") + (name.isEmpty ? "?" : name) + "（" + (code.isEmpty ? "?" : code) + "）"
    }

    var body: some View {
        GlassPanel(title:"在线联机（Nextendo）",symbol:"wifi") {
            HStack {
                Label(account, systemImage: linked ? "person.crop.circle.badge.checkmark" : "person.crop.circle")
                    .font(.callout)
                Spacer()
                Toggle(L("启用在线联机"), isOn: Binding(get: { enabled }, set: { setEnabled($0) }))
                    .toggleStyle(.switch).controlSize(.small).disabled(busy)
            }
            HStack(spacing: 8) {
                Button(L("登录")) { signIn() }.disabled(busy || linked)
                Button(L("退出登录")) { signOut() }.disabled(busy || !linked)
                if busy { ProgressView().controlSize(.small) }
                Spacer()
            }
            Text(L("登录会打开浏览器，在浏览器里完成登录后回到这里；所有玩家的游戏版本必须与 Nextendo 支持的一致。换账号后完全退出游戏再重开生效。"))
                .font(.caption).foregroundStyle(.secondary)
            Text(L("令牌保存在本机私有目录，游戏启动时由服务层刷新。"))
                .font(.caption2).foregroundStyle(.secondary)
        }
        .onAppear { refresh() }
    }

    private func apply(_ result: [String: Any]) {
        if result["ok"] as? Bool != true {
            store.error = result["error"] as? String ?? L("登录失败，请重试。")
        } else { status = result }
    }

    private func request(_ operation: String, extra: [String: Any] = [:]) {
        guard !busy else { return }
        busy = true
        store.worker(operation, extra: extra, visible: operation == "nextendoSignIn") { result in
            DispatchQueue.main.async {
                busy = false
                apply(result)
                if operation != "nextendoStatus", result["ok"] as? Bool != true { refresh() }
            }
        }
    }

    private func refresh() { request("nextendoStatus") }
    private func setEnabled(_ on: Bool) { request("nextendoSetEnabled", extra: ["enabled": on]) }
    private func signIn() { request("nextendoSignIn") }
    private func signOut() { request("nextendoSignOut", extra: ["generation": status["generation"] ?? 0]) }
}
