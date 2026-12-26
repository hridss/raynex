// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "RaynexLauncher",
    defaultLocalization: "en",
    platforms: [.macOS("15.0")],
    products: [.executable(name: "RaynexLauncher", targets: ["RaynexLauncher"]),
               // Raynex × NX2Apple：NX2Apple 派生前端（launchers/macos/frontend）+ Raynex 适配层（launchers/macos/adapter）。
               // 11-07 起是发版缺省（build_app.py / frontend_layout.py）；旧 RaynexLauncher 留作回退（S2A_APP_FRONTEND=launcher）。
               .executable(name: "RaynexApple", targets: ["RaynexApple"])],
    dependencies: [.package(path: "frontend"), .package(path: "adapter")],
    targets: [
        // 作业层文字的翻译（BackendText：Localizable.json + 共享体验规格）在适配层，新旧前端共用一份
        .executableTarget(name: "RaynexLauncher",
                          dependencies: [.product(name: "RaynexAppleAdapter", package: "adapter")],
                          swiftSettings: [.swiftLanguageMode(.v5)]),
        .testTarget(name: "RaynexLauncherTests", dependencies: ["RaynexLauncher", .product(name: "TestLanguage", package: "frontend"), .product(name: "TestPixels", package: "frontend")],
                    swiftSettings: [.swiftLanguageMode(.v5)]),
        .executableTarget(name: "RaynexApple",
                          dependencies: [.product(name: "NX2AppleUI", package: "frontend"),
                                         .product(name: "RaynexAppleAdapter", package: "adapter")],
                          swiftSettings: [.swiftLanguageMode(.v5)],
                          // Sparkle.framework 在 App 的 Contents/Frameworks（build_app.py 放进去）
                          linkerSettings: [.unsafeFlags(["-Xlinker", "-rpath", "-Xlinker", "@executable_path/../Frameworks"])]),
        .testTarget(name: "RaynexAppleAdapterTests", dependencies: [.product(name: "RaynexAppleAdapter", package: "adapter"), .product(name: "TestLanguage", package: "frontend")],
                    swiftSettings: [.swiftLanguageMode(.v5)]),
        // 退出探针（Tests/XCTestExitProbe/xctest_exit_probe.m）：测试进程中途自己退出时把用例名和调用栈写进日志
        .target(name: "XCTestExitProbe", path: "Tests/XCTestExitProbe", linkerSettings: [.linkedFramework("XCTest")]),
        // 新前端的本机控制口命令表（NX2Apple/S2ArmControl.swift，11-07）
        .testTarget(name: "RaynexAppleTests", dependencies: ["RaynexApple", "XCTestExitProbe", .product(name: "TestLanguage", package: "frontend"), .product(name: "TestPixels", package: "frontend"), .product(name: "NX2AppleUI", package: "frontend"),
                                                            .product(name: "RaynexAppleAdapter", package: "adapter")],
                    swiftSettings: [.swiftLanguageMode(.v5)])
    ]
)
