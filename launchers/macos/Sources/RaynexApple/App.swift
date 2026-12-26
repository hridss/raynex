// Raynex × NX2Apple 的 Mac 入口：只做装配——定数据目录 / 资源 / 引擎位置，建 Raynex 作业客户端，交给 NX2Apple 派生界面。
// 界面在 launchers/macos/frontend（NX2Apple 快照，见其 UPSTREAM.md），与作业层的接缝在 launchers/macos/adapter。
// 11-07 起是发版缺省（build_app.py）；旧 RaynexLauncher 留作回退（S2A_APP_FRONTEND=launcher）。
import AppKit
import SwiftUI
import NX2AppleUI
import RaynexAppleAdapter

enum Brand {
    static let name = "Raynex"   // 界面上的产品名（窗口、菜单、关于面板）；NX2Apple 的署名留在 credits 与顶栏「UI by」
    static let credits = """
    Raynex — Switch 2 games on Apple silicon.
    Interface derived from NX2Apple (MIT, LNPANDY and NX2Apple contributors; the reference port, seedds; d2r-mobile, jhaizhou).
    Manrope typeface: SIL Open Font License 1.1.
    """
}

enum AppSetup {
    static let windowTitle = "raynex - 游戏库"

    /// 内容区（标题栏下方）画得下的最小 16:9 尺寸：首页两栏布局 + 底栏按键提示都在里面。窄于这个宽度会转成上下排布、
    /// 反而更高，16:9 的窗口塞不下——12-26 实测 1080（内容 607 高）底栏被裁掉，1100（618）刚好，1120（630）留有余量。
    static let minimumContentSize = CGSize(width: 1120, height: 630)

    /// 标准带标题栏窗口的标题栏高度（本机 32）：本进程没有窗口时也算得出来，给缺省尺寸用。
    static var titlebarHeight: CGFloat {
        NSWindow.frameRect(forContentRect: NSRect(x: 0, y: 0, width: 100, height: 100),
                           styleMask: [.titled, .closable, .miniaturizable, .resizable]).height - 100
    }

    /// 缺省窗口尺寸（窗口 frame，含标题栏）：内容区 16:9，高度取可见高度六成，但不低于首页画得下的最小高度、不超过屏幕。
    static func defaultWindowSize(visibleSize: CGSize, titlebar: CGFloat) -> CGSize {
        let fits = min(visibleSize.height - titlebar, visibleSize.width * 9 / 16)
        let height = min(max(visibleSize.height * 0.6, minimumContentSize.height), fits)
        let width = (height * 16 / 9).rounded()
        return CGSize(width: width, height: height + titlebar)
    }

    /// 源码树根（由本文件位置推出）只编进调试版：发布版不带出包机的源码绝对路径（同旧启动器 Store.sourceTree）。
    static var sourceTree: URL? {
        #if DEBUG
        var u = URL(fileURLWithPath: #filePath); for _ in 0..<5 { u.deleteLastPathComponent() }; return u
        #else
        return nil
        #endif
    }

    /// `--data-root=<目录>` / `--data-root <目录>`：同旧启动器（Store.dataRoot），缺省 ~/Library/Application Support/Raynex，两个前端读同一套库。
    static func dataRoot(_ args: [String]) -> URL {
        if let a = args.first(where: { $0.hasPrefix("--data-root=") }) { return URL(fileURLWithPath: String(a.dropFirst("--data-root=".count))) }
        if let i = args.firstIndex(of: "--data-root"), args.count > i + 1 { return URL(fileURLWithPath: args[i + 1]) }
        return S2ArmPaths.migrateStandardPrivateRoot()
    }

    static func environment() -> JobEnvironment {
        let privateRoot = dataRoot(CommandLine.arguments)
        try? FileManager.default.createDirectory(at: privateRoot, withIntermediateDirectories: true)
        let resources: URL
        if let r = Bundle.main.resourceURL, Bundle.main.bundleURL.pathExtension == "app" || FileManager.default.fileExists(atPath: r.appendingPathComponent("Engine/pack/jobs/main.py").path) {
            resources = r
        } else {
            resources = sourceTree?.appendingPathComponent("launchers/macos") ?? Bundle.main.bundleURL
        }
        var env = JobEnvironment.load(privateRoot: privateRoot, resources: resources,
                                      buildId: Bundle.main.object(forInfoDictionaryKey: "S2ABuildID") as? String ?? "")
        // 只在源码树里直接跑（swift run）时按源码位置找引擎；.app 里用自带 Engine
        if env.engineDir == nil, Bundle.main.bundleURL.pathExtension != "app", let tree = sourceTree,
           FileManager.default.fileExists(atPath: tree.appendingPathComponent("runtime/include/s2a_native.h").path) {
            env.engineDir = tree.path
        }
        return env
    }
}

/// 主窗口锁定内容区宽高比（16:9）：拖动缩放、双击标题栏缩放、恢复旧窗口尺寸都回到这个比例。
private struct WindowAspectLock: NSViewRepresentable {
    let ratio: NSSize
    func makeNSView(context: Context) -> AspectWindowView { AspectWindowView(ratio: ratio) }
    func updateNSView(_ nsView: AspectWindowView, context: Context) {}
}

private final class AspectWindowView: NSView {
    let ratio: NSSize
    private var observer: NSObjectProtocol?
    private weak var lockedWindow: NSWindow?

    init(ratio: NSSize) { self.ratio = ratio; super.init(frame: .zero) }
    required init?(coder: NSCoder) { nil }

    override func viewDidMoveToWindow() {
        super.viewDidMoveToWindow()
        if let observer { NotificationCenter.default.removeObserver(observer); self.observer = nil }
        lockedWindow = nil
        guard let window else { return }
        lockedWindow = window
        // 按原型显示窗口标题栏：关闭 / 最小化 / 最大化按钮、居中标题「raynex - 游戏库」、下方分隔线；窗口保持普通层级，不置顶。
        window.level = .normal
        window.title = AppSetup.windowTitle
        window.titleVisibility = .visible
        window.titlebarAppearsTransparent = false
        window.titlebarSeparatorStyle = .line
        for kind in [NSWindow.ButtonType.closeButton, .miniaturizeButton, .zoomButton] {
            window.standardWindowButton(kind)?.isHidden = false
            window.standardWindowButton(kind)?.isEnabled = true
        }
        // 锁定的是标题栏下方可见内容区的比例（contentAspectRatio），标题栏不算在 16:9 里。整窗比例（aspectRatio）
        //   会和窗口最小尺寸打架：12-26 1280×800 屏默认窗口 854 宽，整窗 16:9 高只有 480，而最小内容高 450 + 标题栏 32 = 482，
        //   AppKit 每帧把窗口弹回 482、clamp 再压回 480，互推到 NSWindow 抛「more Update Constraints in Window passes…」直接 abort
        window.contentAspectRatio = ratio
        let enforce: () -> Void = { [weak self] in self?.clamp() }
        observer = NotificationCenter.default.addObserver(forName: NSWindow.didResizeNotification, object: window, queue: .main) { _ in enforce() }
        DispatchQueue.main.async(execute: enforce)
    }

    deinit { if let observer { NotificationCenter.default.removeObserver(observer) } }

    private func clamp() {
        guard let window = lockedWindow, window.frame.width > 0 else { return }
        let frame = window.frame
        let content = window.contentLayoutRect   // 标题栏下方的可见内容区
        guard content.width > 0, content.height > 0 else { return }
        let chrome = NSSize(width: frame.width - content.width, height: frame.height - content.height)
        let target = WindowAspectMath.frameSize(content: content.size, chrome: chrome,
                                                minimumContent: minimumContent(chrome: chrome), ratio: ratio)
        guard abs(frame.width - target.width) > 1.5 || abs(frame.height - target.height) > 1.5 else { return }
        var resized = frame
        resized.size = target
        resized.origin.y = frame.maxY - target.height
        window.setFrame(resized, display: true)
    }

    /// 窗口能缩到的最小内容尺寸：首页画得下的 1120×630；屏幕比它还小时按屏幕放得下的最大 16:9 收（宁可小，也不超出屏幕）。
    private func minimumContent(chrome: NSSize) -> NSSize {
        let design = NSSize(width: AppSetup.minimumContentSize.width, height: AppSetup.minimumContentSize.height)
        let screen = lockedWindow?.screen ?? NSScreen.main
        guard let visible = screen?.visibleFrame.size else { return design }
        let fits = min(visible.height - chrome.height, visible.width * ratio.height / ratio.width)
        guard fits > 1, fits < design.height else { return design }   // 屏幕放得下就用首页下限；小到连下限都放不下也照下限，不缩成一条
        let height = max(fits.rounded(.down), 1)
        return NSSize(width: (height * ratio.width / ratio.height).rounded(), height: height)
    }
}

/// clamp() 的目标窗口尺寸：内容尺寸按比例定高，再补上标题栏；不低于最小内容尺寸（内容与窗口都按 16:9 口径）。
enum WindowAspectMath {
    static func frameSize(content: NSSize, chrome: NSSize, minimumContent: NSSize, ratio: NSSize) -> NSSize {
        guard content.width > 0, ratio.width > 0, ratio.height > 0 else { return NSSize(width: content.width + chrome.width, height: content.height + chrome.height) }
        // 最小内容尺寸未必正好在比例上，取它反推出的更高那条（相等时就是它自己）
        let floor = max(minimumContent.height, minimumContent.width * ratio.height / ratio.width)
        let height = max((content.width * ratio.height / ratio.width).rounded(), floor.rounded())
        return NSSize(width: (height * ratio.width / ratio.height).rounded() + chrome.width, height: height + chrome.height)
    }
}

final class AppDelegate: NSObject, NSApplicationDelegate {
    func applicationDidFinishLaunching(_ notification: Notification) {
        BackendText.preload()   // 文案资源启动时一次读完：Sparkle「更新并重启」换盘上 .app 时不再去读（0.5.1 退出崩溃）
        // --control（S2ARM_CONTROL=1）= AI / 测试驱动的实例：照常是普通 App，只是不抢焦点（不调 activate）。
        //   原来按后台辅助应用（.accessory）起：这种 App 永远不算活跃，窗口背景的毛玻璃在屏幕上整片变成浅灰、按钮发暗，
        //   人看着像界面卡了一层蒙层（自签走查 11-19）；AI 起的窗口本来就是给人看的，要和玩家自己打开的一样。
        //   S2ARM_CONTROL=1 写进本进程环境，作业层据此让测试起局的 raynex-host 静默崩溃（pack/jobs/core.py env）
        let args = CommandLine.arguments
        if args.contains("--control") || ProcessInfo.processInfo.environment["S2ARM_CONTROL"] == "1" {
            setenv("S2ARM_CONTROL", "1", 1)
            NSApp.setActivationPolicy(.regular)
            return
        }
        // swift run 起的是裸可执行文件：要成为前台普通 App 才有 Dock 图标和菜单
        NSApp.setActivationPolicy(.regular)
        NSApp.activate(ignoringOtherApps: true)
    }
    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { false }
}

@main
struct RaynexAppleApp: App {
    @Environment(\.openWindow) private var openWindow
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var delegate
    // 用 @State 只保住同一个 model，不订阅它的变更：@StateObject 会让整个 App body（含应用菜单）在每次进度变化时重建，
    //   展开着的子菜单会被关掉；窗口里的视图和更新菜单各自观察自己要的部分
    @State private var model = RaynexLauncherModel(client: JobClient(environment: AppSetup.environment()))

    init() {
        // ApplePersistenceIgnoreState 注册进缺省值域（同命令行参数 -ApplePersistenceIgnoreState YES）：0.6.11 候选验收，open -g 后台起、
        //   --control 不激活时，没有它 WindowGroup 不建主窗口（窗口数 0），控制口挂在窗口出现后的 startup() 上一直不起来；带上就 2 秒出 control.json。
        //   现场没有任何保存过的窗口状态（defaults 与 Saved Application State 都空），为什么这个键能让窗口建出来没查清——只按实测读数用它。
        //   只加 restorationBehavior(.disabled) / defaultLaunchBehavior(.presented) 不顶用。要早于 NSApplication 启动（App.init）；命令行与用户设置仍可盖过
        UserDefaults.standard.register(defaults: ["ApplePersistenceIgnoreState": true])
        BackendText.preload()
    }

    var body: some Scene {
        WindowGroup(Brand.name, id: "launcher") {
            RaynexAppleRootView(model: model, brand: Brand.name)
                .background(WindowAspectLock(ratio: NSSize(width: 16, height: 9)).allowsHitTesting(false))
        }
        .windowResizability(.contentMinSize)
        // 启动时一定开主窗口，不按上次退出时的窗口状态恢复：AppKit 的窗口状态恢复按签名身份记，记着「上次没有窗口」时（这份状态怎么留下的没复现出来），
        //   下次启动 WindowGroup 不建主窗口、激活也不补；控制口挂在窗口出现后的 startup() 上，control.json 就一直不出
        //   （11-28 发版冷跑验收卡住，v0.6.10 同样；只对这个 bundle id 设 ApplePersistenceIgnoreState 后两次都出窗口）。窗口大小位置照旧（NSWindow Frame）
        .restorationBehavior(.disabled)
        .defaultLaunchBehavior(.presented)
        .defaultWindowPlacement { _, context in
            WindowPlacement(size: AppSetup.defaultWindowSize(visibleSize: context.defaultDisplay.visibleRect.size,
                                                             titlebar: AppSetup.titlebarHeight))
        }
        .commands {
            CommandGroup(replacing: .appInfo) {
                Button("About \(Brand.name)") {
                    NSApp.orderFrontStandardAboutPanel(options: [
                        .applicationName: Brand.name,
                        .credits: NSAttributedString(string: Brand.credits),
                    ])
                }
                Divider()
                S2ArmUpdateMenu(model: model, activateWindow: activateLauncherWindow)
            }
        }
    }

    private func activateLauncherWindow() {
        NSApp.activate()
        if let window = NSApp.windows.first(where: { ($0.title == Brand.name || $0.title == AppSetup.windowTitle) && ($0.isVisible || $0.isMiniaturized) }) {
            if window.isMiniaturized { window.deminiaturize(nil) }
            window.makeKeyAndOrderFront(nil)
        } else {
            openWindow(id: "launcher")
        }
    }
}
