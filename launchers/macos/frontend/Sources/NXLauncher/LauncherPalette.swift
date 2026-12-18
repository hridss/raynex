import SwiftUI

package enum LauncherPalette {
    /// Switch 中性深灰画布（#2d2d2f）
    package static let background = Color(red: 0.176, green: 0.176, blue: 0.184)
    /// 面板与浮层底色（#3a3a3d）
    package static let surface = Color(red: 0.227, green: 0.227, blue: 0.239)
    /// 悬停 / 选中面板底色（#454549）
    package static let surfaceRaised = Color(red: 0.271, green: 0.271, blue: 0.286)
    /// 次一级文字（#a7a7b0）
    package static let muted = Color(red: 0.655, green: 0.655, blue: 0.69)
    /// 弱化文字（#7a7a83）
    package static let faint = Color(red: 0.478, green: 0.478, blue: 0.514)
    /// 主操作填充与焦点环（#f5f5f7）
    package static let cream = Color(red: 0.96, green: 0.96, blue: 0.969)
    /// Switch 青蓝强调色（#00c3e3）：焦点外光、选中态与开关
    package static let accent = Color(red: 0, green: 0.765, blue: 0.89)
    package static let ready = Color(red: 0.35, green: 0.82, blue: 0.55)
    package static let building = Color(red: 1, green: 0.69, blue: 0.23)
    package static let unbuilt = Color(red: 0.57, green: 0.58, blue: 0.61)
    package static let danger = Color(red: 1, green: 0.42, blue: 0.42)
    package static let favorite = Color(red: 1, green: 0.42, blue: 0.486)
}

/// 卡片行打头的图标（出包页「存放位置」、设备行、安装方式、证书……）：固定宽度的一列，图标在列里居中。
/// SF Symbols 各图标的固有宽度不同（externaldrive / iphone / signature），原先各行手写 HStack，同样的间距下文字起点各差几个点（v0.3.0 出包页维护者指出）
package struct LauncherRowIcon: View {
    package static let width: CGFloat = 22
    let symbol: String
    let color: Color
    package init(_ symbol: String, color: Color = LauncherPalette.cream) { self.symbol = symbol; self.color = color }
    package var body: some View {
        Image(systemName: symbol).font(.system(size: 16, weight: .light)).foregroundStyle(color)
            .frame(width: Self.width, alignment: .center)
    }
}
