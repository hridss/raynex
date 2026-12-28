// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
import Foundation

/// 四颗面键的物理方位（俯视手柄正面：上 / 右 / 下 / 左）。
public enum PadEdge: Int, CaseIterable, Sendable {
    case top, right, bottom, left
}

/// 玩家按键量到的四颗面键方位：每个系统键名（Button A / B / X / Y）落在圆盘的哪一侧。
///
/// 苹果只是把四颗键接到固定的系统键名上，排法随手柄而变（Xbox 的 A 在下、Switch 的 A 在右、第三方壳和 Boot Camp 中间层还可能接反），
/// 按型号猜一次就错一次。这里只认玩家自己按出来的位置：按提示依次按正上、正右、正下、正左四颗键，记下每侧是哪个系统键名。
public struct PadProbe: Equatable, Sendable {
    /// 方位 → 读到的系统键名（Button A / B / X / Y）
    public var edgeKeys: [PadEdge: String]

    public init(edgeKeys: [PadEdge: String] = [:]) {
        self.edgeKeys = edgeKeys
    }

    static let names = ["Button A", "Button B", "Button X", "Button Y"]

    public var isComplete: Bool { edgeKeys.count == 4 }

    /// 四颗键的排列 → 任天堂位序 A / B / X / Y 各该读系统的哪个键（index 0…3 = Button A / B / X / Y）。
    /// 量不出唯一排列（同一只键占了两个方位、四颗不齐）返回 nil，调用方回退到按型号的老规则。
    public func order() -> [Int]? {
        guard isComplete, edgeKeys.values.allSatisfy({ Self.names.contains($0) }) else { return nil }
        var seen = Set<String>()
        for edge in PadEdge.allCases {
            guard let key = edgeKeys[edge], seen.insert(key).inserted else { return nil }
        }
        // 任天堂位序 A 在东侧（右）、B 在南、X 在北、Y 在西
        return [PadEdge.right, .bottom, .top, .left].map { Self.names.firstIndex(of: edgeKeys[$0]!)! }
    }

    /// 记一次读数：玩家在 expect 这一侧按下的是 pressed 这颗键。
    public mutating func record(_ pressed: String, at expect: PadEdge) -> Bool {
        guard Self.names.contains(pressed) else { return false }
        if edgeKeys.values.contains(pressed) { return false }
        edgeKeys[expect] = pressed
        return true
    }

    /// 规模化的文本：四侧各一颗键，写成 "A B X Y" 那种显示顺序（按方位右 / 下 / 上 / 左 = 任天堂 A B X Y 排）。
    public var summary: String {
        [PadEdge.right, .bottom, .top, .left].compactMap { edgeKeys[$0] }.map { $0.replacingOccurrences(of: "Button ", with: "") }.joined(separator: " ")
    }
}

/// 启动器 ↔ 宿主的面键定位存档（face-probe.json）。格式与 runtime/include/s2a_pad_probe.h 的 s2a_face_probe_load 同一份：
///   只有 on 为真、且量全四颗时才让宿主采信 —— 写到一半的定位记录只给宿主继续按，不参与排列。
public struct PadProbeFile: Equatable, Codable, Sendable {
    public struct Document: Codable, Equatable, Sendable {
        public var schema: Int
        public var on: Bool
        /// 已经读到第几步（0…4，4 = 四颗都读到）
        public var step: Int
        /// 上 / 右 / 下 / 左各读到系统键名（Button A …），没读到为 -1
        public var edges: [Int]

        public init(schema: Int = 1, on: Bool, step: Int, edges: [Int]) {
            self.schema = schema; self.on = on; self.step = step; self.edges = edges
        }
    }

    /// 量到的方位 → 存档。没量全时 on = false，宿主退回按型号的规则。
    public static func document(for probe: PadProbe, active: Bool) -> Document {
        let edges = PadEdge.allCases.map { edge -> Int in
            guard let key = probe.edgeKeys[edge], let i = PadProbe.names.firstIndex(of: key) else { return -1 }
            return i
        }
        let step = edges.filter { $0 >= 0 }.count
        return Document(on: active && probe.isComplete, step: step, edges: edges)
    }

    public static func probe(from document: Document) -> PadProbe {
        var probe = PadProbe()
        for (i, edge) in PadEdge.allCases.enumerated() where document.edges.indices.contains(i) {
            let v = document.edges[i]
            if v >= 0 && v < PadProbe.names.count { probe.edgeKeys[edge] = PadProbe.names[v] }
        }
        return probe
    }
}
