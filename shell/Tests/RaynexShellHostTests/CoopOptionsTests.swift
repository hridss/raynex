import Foundation
import Testing
@testable import RaynexShellHost

@MainActor @Test func coopOptionsParseAndBecomeRows() throws {
    let json = #"{"fps":{"on":false,"enabled":true},"fullscreen":{"on":false,"enabled":true},"coop":{"on":true,"peer":"192.0.2.1:47000","code":"secret","name":"N"}}"#
    let o = try #require(RaynexGameSettings.Options.parse(json))
    #expect(o.coop?.on == true && o.coop?.peer == "192.0.2.1:47000" && o.coop?.code == "secret" && o.coop?.name == "N")
    let stores = RaynexGameSettings.Stores(game: { _ in nil }, app: try #require(UserDefaults(suiteName: "s2a.test.coop." + UUID().uuidString)), options: { _ in o })
    let sections = RaynexGameSettings.sections(for: "0100000000000000", stores: stores,
                                               state: RaynexGameSettings.LayoutState(selected: "default", hasMine: false))
    let coop = try #require(sections.first { $0.id == "s2a.coop" })
    #expect(coop.rows.map(\.id) == [RaynexGameSettings.coopEnabled, RaynexGameSettings.coopPeer, RaynexGameSettings.coopCode, RaynexGameSettings.coopName])
    #expect(coop.rows[0].value == "on")
    #expect(coop.rows[1].value == "192.0.2.1:47000")
    #expect(coop.rows[2].kind == .text(placeholder: "Room code", secure: true))
}

@MainActor @Test func coopTextSetReachesStores() throws {
    let suite = try #require(UserDefaults(suiteName: "s2a.test.coopset." + UUID().uuidString))
    var calls: [(String, String, String)] = []
    let stores = RaynexGameSettings.Stores(game: { _ in nil }, app: suite,
                                           setOption: { _, _, _, _ in true },
                                           textSet: { id, kind, value in calls.append((id, kind, value)); return true })
    RaynexGameSettings.apply(id: "g", setting: RaynexGameSettings.coopPeer, value: "192.0.2.2:47000", stores: stores)
    #expect(calls.count == 1 && calls[0].1 == RaynexGameSettings.coopPeer && calls[0].2 == "192.0.2.2:47000")
}
