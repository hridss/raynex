// Raynex 应用图标：从原图 AppIcon-source.jpg（黑底上的水晶玻璃 R 与放射光束）出三张。
//   AppIcon-1024.png        整张原图铺满 1024、不透明：应用内品牌图标（按连续圆角裁切）、网站图标。
//   AppIcon-iOS.png         同上，512：iPhone / iPad 图标（系统自动裁圆角，所以不能带透明留边；iOS 只用 120 / 180 两档，pack/app_bundle.py write_icons）。
//   AppIcon-macOS-1024.png  透明底、824 / 1024 圆角主体居中并带投影（macOS 图标网格）：
//                           Mac icns（make_icns.sh）、Windows / Linux 的 Raynex.ico（make_ico.py）、Linux 窗口与桌面图标。
//                           不会给图标套形状的系统（旧版启动台、Windows、Linux）原样显示它。
// 用法：cd launchers/macos/Branding && swift make_app_icons.swift AppIcon-source.jpg .
import AppKit
let a = CommandLine.arguments
guard a.count == 3 else { fatalError("用法：swift make_app_icons.swift <原图> <输出目录>") }
let img = NSImage(contentsOfFile: a[1])!.cgImage(forProposedRect: nil, context: nil, hints: nil)!
let dir = URL(fileURLWithPath: a[2])
let cs = CGColorSpace(name: CGColorSpace.sRGB)!

func save(_ ctx: CGContext, _ name: String) {
  try! NSBitmapImageRep(cgImage: ctx.makeImage()!).representation(using: .png, properties: [:])!.write(to: dir.appendingPathComponent(name))
}

// 满版：整张原图铺满正方形（不透明）
for (side, name) in [(1024, "AppIcon-1024.png"), (512, "AppIcon-iOS.png")] {
  let c = CGContext(data: nil, width: side, height: side, bitsPerComponent: 8, bytesPerRow: 0, space: cs,
                    bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!
  c.interpolationQuality = .high
  c.draw(img, in: CGRect(x: 0, y: 0, width: side, height: side))
  save(c, name)
}

// macOS 网格：824 / 1024 圆角主体居中，透明留边，带柔和投影
let W = 1024
let mac = CGContext(data: nil, width: W, height: W, bitsPerComponent: 8, bytesPerRow: 0, space: cs,
                    bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
let body: CGFloat = 824, margin = (CGFloat(W) - body) / 2
let rect = CGRect(x: margin, y: margin, width: body, height: body)
let radius = body * 0.225
let path = CGPath(roundedRect: rect, cornerWidth: radius, cornerHeight: radius, transform: nil)

// 先按圆角矩形画投影（投影色独立于填色），再把原图裁进同一圆角矩形盖住
mac.saveGState()
mac.setShadow(offset: CGSize(width: 0, height: -10), blur: 24,
              color: CGColor(colorSpace: cs, components: [0, 0, 0, 0.42])!)
mac.addPath(path)
mac.setFillColor(CGColor(colorSpace: cs, components: [1, 1, 1, 1])!)
mac.fillPath()
mac.restoreGState()

mac.saveGState()
mac.addPath(path)
mac.clip()
mac.interpolationQuality = .high
mac.draw(img, in: rect)
mac.restoreGState()
save(mac, "AppIcon-macOS-1024.png")
