// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
import SwiftUI

/// 安卓机器人图标（原型 i-android，viewBox 24×24）：头 + 两根天线 + 两只眼，描边 1.8 圆头。
///   颜色跟环境的 foregroundStyle 走，圆形图标按钮禁用时自动变淡。
struct AndroidRobotIcon: View {
    var body: some View {
        Canvas { context, size in
            let scale = min(size.width, size.height) / 24
            context.translateBy(x: (size.width - 24 * scale) / 2, y: (size.height - 24 * scale) / 2)
            context.scaleBy(x: scale, y: scale)
            var head = Path()
            head.move(to: CGPoint(x: 7, y: 11))
            head.addCurve(to: CGPoint(x: 12, y: 6), control1: CGPoint(x: 7, y: 7.76), control2: CGPoint(x: 9.24, y: 6))
            head.addCurve(to: CGPoint(x: 17, y: 11), control1: CGPoint(x: 14.76, y: 6), control2: CGPoint(x: 17, y: 7.76))
            head.addLine(to: CGPoint(x: 17, y: 17.2))
            head.addQuadCurve(to: CGPoint(x: 15.5, y: 18.7), control: CGPoint(x: 17, y: 18.7))
            head.addLine(to: CGPoint(x: 8.5, y: 18.7))
            head.addQuadCurve(to: CGPoint(x: 7, y: 17.2), control: CGPoint(x: 7, y: 18.7))
            head.closeSubpath()
            context.stroke(head, with: .foreground, style: StrokeStyle(lineWidth: 1.8, lineCap: .round, lineJoin: .round))
            var antennae = Path()
            antennae.move(to: CGPoint(x: 8.6, y: 7.1)); antennae.addLine(to: CGPoint(x: 7.3, y: 5.3))
            antennae.move(to: CGPoint(x: 15.4, y: 7.1)); antennae.addLine(to: CGPoint(x: 16.7, y: 5.3))
            context.stroke(antennae, with: .foreground, style: StrokeStyle(lineWidth: 1.8, lineCap: .round))
            for x in [10.0, 14.0] {
                context.fill(Path(ellipseIn: CGRect(x: x - 0.85, y: 12 - 0.85, width: 1.7, height: 1.7)), with: .foreground)
            }
        }
        .frame(width: 18, height: 18)
    }
}
