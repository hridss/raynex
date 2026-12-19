# S2Arm 品牌图标（Raynex）

定稿图 `AppIcon-source.jpg`（黑底上的水晶玻璃 R 与青蓝放射光束），下面三张都由 `make_app_icons.swift` 从它生成，重跑逐字节相同：

- `AppIcon-1024.png`：1024 满版不透明方图：应用内 `BrandMark` 按连续圆角裁切、网站图标、安卓自适应图标前景源图。
- `AppIcon-iOS.png`：同上，512：iPhone / iPad 上 S2Arm 的图标（系统自动裁圆角；iOS 只用 120 / 180 两档，`pack/app_bundle.py write_icons`）。
- `AppIcon-macOS-1024.png`：透明底、824 / 1024 圆角主体居中、带柔和投影（macOS 图标网格）：Mac 的 `Raynex.icns`、Windows / Linux 启动器的 `Raynex.ico`（`make_ico.py`，16–256 七档）、Linux 窗口与桌面图标。不给图标套形状的系统（旧版启动台、Windows、Linux）原样显示它。
- `wordmark-transparent.png`：957×247 透明底 Raynex 字标（深色底上的青白发光 `raynex` 去黑底），启动器 / 网站使用。

```sh
cd launchers/macos/Branding
swift make_app_icons.swift AppIcon-source.jpg .
python3 make_ico.py AppIcon-macOS-1024.png ../../windows/launcher/App/Assets/Raynex.ico ../../linux/launcher/App/Assets/Raynex.ico
```

生成各尺寸系统图标：

```sh
bash launchers/macos/make_icns.sh build/Raynex.icns
```

安卓图标用 `android/tools/branding/make_android_icon.py`，鸿蒙图标为 `AppIcon-1024.png` 缩到 512 加圆角。`launchers/macos/build_app.py` 将生成的 `Raynex.icns` 放入应用资源，`CFBundleIconFile` 与应用内 `BrandMark` 均读取它。游戏出包的图标入口 `pack/app_icon.sh` 独立使用每款游戏自己的图标。
