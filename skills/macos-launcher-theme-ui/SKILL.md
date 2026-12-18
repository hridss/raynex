---
name: macos-launcher-theme-ui
description: >-
  Guide for building and updating macOS Launcher SwiftUI interfaces (NXLauncher / NX2AppleUI)
  using the centralized Theme Style System (LauncherTheme.ButtonShape, ButtonSize, buttonSpec,
  LauncherFlowRow, LauncherBadge) and Gamepad Focus Ring / B-key rules.
  Use whenever adding, modifying, or reviewing macOS launcher views, buttons, sheets, toolbars,
  badges, toggles, checkboxes, radios, or gamepad navigation in launchers/macos/frontend.
---

# macOS Launcher Theme UI & Gamepad Focus Skill

Use this skill whenever editing SwiftUI views in `launchers/macos/frontend/Sources/NXLauncher` or `launchers/macos/frontend/Sources/NX2Apple`. All button geometry, icon spacing, typography, badges, and gamepad focus ring parameters are centralized in `LauncherTheme` (`LauncherTheme.swift` / `LauncherStyles.swift`) — never hardcode ad-hoc button frames or shapes inside feature views.

## 1. Pick the Right Theme Component & Token

| UI Surface | Shape (`ButtonShape`) | Size (`ButtonSize`) | Style / Component |
| --- | --- | --- | --- |
| Main window toolbar status / task pills | `.capsule` | `.compact` (`30 pt`) | `LauncherSecondaryButtonStyle(size: .compact, shape: .capsule)` |
| Home Hero primary / secondary actions | `.capsule` | `.hero` (`54 pt` primary / `42 pt` secondary) | `ConsolePlayButtonStyle(fill: true)` / 42×42 `ConsoleIconButtonStyle(size: 42)` (legacy text pills: `ConsolePillButtonStyle`) |
| Sheets, settings, forms, cards, console panels | `.rounded` (`r = 10`) | `.regular` (`36 pt`) | `LauncherPrimaryButtonStyle()` / `LauncherSecondaryButtonStyle()` |
| Job / failure / risk-confirmation pages | `.rounded` (`r = 10`) | `.prominent` (`48 pt`) | `LauncherPrimaryButtonStyle(size: .prominent)` / `LauncherSecondaryButtonStyle(size: .prominent)` |
| Update popup (`UpdatePopupView`) | `.capsule` | `.regular` (`36 pt`) | `LauncherPrimaryButtonStyle(shape: .capsule)` / `LauncherSecondaryButtonStyle(shape: .capsule)` |
| Square icon button (forms / popovers / list rows) | `.rounded` | `36×36, r=10` or `28×28, r=8` | `LauncherIconButtonStyle(size:cornerRadius:)` |
| Circular icon button (top bar / Hero / sheet `×`) | Circle | `38` (Home top bar) / `42` (Hero secondary) / `32` / `40` / `52` | `ConsoleIconButtonStyle(size:backgroundless:accent:)` |
| Status / version / `BETA` pill tags | `.circular` capsule | `18–24 pt` | `LauncherBadge(_:...)` |
| Switch / Checkbox / Standalone Radio | — | — | `LauncherSwitchStyle()` / `PadToggleStyle(.checkbox)` / `LauncherRadioRow` |

> All button heights, horizontal paddings, fonts, icon sizes, icon spacings, and min widths come from `LauncherTheme.buttonSpec(_:primary:)`. To restyle the entire app, edit `LauncherTheme.swift` instead of individual views.

### Switch-style Palette & Focus Ring
- `LauncherPalette.background` = `#2d2d2f` (canvas), `surface` = `#3a3a3d` (panels / circular icon buttons), `surfaceRaised` = `#454549` (hover / active group pill), `cream` = `#f5f5f7` (primary white fill / focus ring), `accent` = `#00c3e3` (focus glow, active selection), `muted` = `#a7a7b0`, `faint` = `#7a7a83`, `ready` = `#59d18c`, `warn` = `#ffb03a`, `gold` = `#ffc73d`, `danger` = `#ff6b6b`, `favorite` = `#ff6b7c`. `line` is white 9%.
- Primary hero buttons use the cream fill with `LauncherPalette.background` content (a dark 24×24 circular `A` key badge plus the `home.launch` title), 54 pt high, 26 pt horizontal padding, 16 pt heavy, full panel width, and an `accent` 3 pt outer ring / glow. Secondary hero actions are all 42×42 circular icon-only buttons on `LauncherPalette.surface` (hover `surfaceRaised`), tooltip above the button: update (only update state, progress bar overlaid at the bottom), export, Android (custom `AndroidRobotIcon`), details, favorite (red heart when favorited).
- Gamepad focus: white 2 pt ring (`#f5f5f7`) wrapped by a soft `accent` glow. Cover tiles are 128×128 (selected 180×180 raised 4 pt), radius 14; selected gets a 4 pt white ring plus a 5 pt `accent` outer ring (4→9), unselected are dimmed (`saturation(0.86)` / `brightness(-0.05)` / `opacity(0.9)`). All tiles show a 9 pt (selected 10 pt) green status dot at the bottom-left with a 1.5 pt dark edge, and `contextMenu` stays on the iPhone card (Connect / Export).
- Home window is 16:9, default size one step down, title `raynex - 游戏库`. Top bar is 64 pt with a bottom chrome gradient (`#242426` 92% → clear), 30 pt side padding: raynex brand logo 26 pt high (`101×26`) + `MACOS LAUNCHER` 10 pt semibold tracked 1.2 above the group pills (padding 7×14, 13 pt semibold, active `surfaceRaised` + 2 pt accent 55% ring, inactive `muted`, 14 pt icon); divider + 4 × 38 pt round buttons (search, add game, refresh, S grade) — search expands over the tool group from its 38 pt slot; spacer; right side 38 pt round buttons (players, controller, messages with 7 pt red dot, settings), Wi-Fi + battery glyphs, and the clock (22:31 14 bold over date 10.5 muted). No export or `…` button in the top bar.
- Bottom bar is 54 pt: version number on the left (10.5 pt semibold `faint`, tracked 0.3) and key hints on the right (`A` launch / `X` all games / `Y` favorites / `+` options; cream 22 pt keycaps). The old `← → switch game` hint is gone.
- Hero (padding 6 / 48 / 10, two columns bottom-aligned with 36 pt gap): game title 36 pt heavy tracked -0.72 with a soft dark shadow; game ID above the title (12 pt medium monospaced, tracked 0.72, `faint`, 4 pt gap); badge row 12 pt below, min height 24, 8 pt gap, order status → S grade → new version → size, 11.5 pt bold pills with 10 pt padding; playtime line 12 pt below: `已游玩` 12.5 `muted`, duration 18 pt heavy, `·` + last played 12 pt `faint`. Right panel min 196 / max 360 pt, `max(196, iconCount*42 + (iconCount-1)*8)` wide, 10 pt gap; update reasons and Android reasons render below the info column.

## 2. Standard Layout Patterns

### Side-by-Side Buttons (Footers & Confirm Pairs)
Place side-by-side actions in a standard `HStack` using uniform horizontal padding (`LauncherTheme.buttonSpec`) and natural label width — do not force equal widths, so long localized labels (French / Spanish / Japanese) never overflow or clip:

```swift
HStack(spacing: LauncherTheme.Space.medium) {
    Button(loc.t("s2arm.env.recheck")) { model.checkEnvironment() }
        .controllerButtonStyle(LauncherSecondaryButtonStyle())
    Button(loc.t("launch.done")) { dismiss() }
        .controllerButtonStyle(LauncherPrimaryButtonStyle())
}
```

### Wrapping Multi-Button Action Rows (Long Labels)
When a row can contain 2–4 buttons with long localized text (e.g. failure recovery actions), use `LauncherFlowRow` instead of `HStack` so buttons wrap cleanly instead of clipping icons or truncating text:

```swift
LauncherFlowRow(spacing: 12, rowSpacing: 10) {
    Button { retry() } label: { Label(t("phone.retry"), systemImage: "arrow.clockwise") }
        .controllerButtonStyle(LauncherPrimaryButtonStyle(size: .prominent))
    CopyReportButton(model: model, gameID: id, operations: ops, fallback: msg, size: .prominent)
}
```

### Capsule Badges (`有新版`, `BETA`)
Always use `LauncherBadge` (which uses `Capsule(style: .circular)` and integer height) rather than `Text(...).overlay(Capsule().strokeBorder(...))`:

```swift
LauncherBadge("BETA", foreground: Self.gold, background: .clear,
              border: Self.gold.opacity(0.55), font: .manrope(9.5, .bold),
              tracking: 1.4, horizontalPadding: 8, height: 20)
```

## 3. Hard Rules (Never Violate)

1. **Never mix shapes or heights in the same row**: Every button in one `HStack` / `LauncherFlowRow` must use the same `ButtonShape` (all `.rounded` or all `.capsule`) and the same `ButtonSize`.
2. **Never use default `Capsule()` (`.continuous`) with `.strokeBorder(...)`**: On macOS SwiftUI, continuous capsules at small heights (18–36 pt) render vertical straight-line artifacts at left/right ends. Always use `Capsule(style: .circular)`, `LauncherControlShape`, or `LauncherBadge`.
3. **Never force `.fixedSize()` on buttons and never truncate button text**: Every square or capsule button uses its natural content width plus uniform horizontal padding from `LauncherTheme.buttonSpec(_:primary:)` (no `.fixedSize()`). Wrap multi-button long-label rows with `LauncherFlowRow`. Verify all 6 UI languages (`zh`, `zh-Hant`, `en`, `ja`, `es`, `fr`) at minimum window width.
4. **Never hand-roll button chrome or `LauncherHeroActionLabel`**: Always pass `Label(title, systemImage:)` into `LauncherPrimaryButtonStyle` / `LauncherSecondaryButtonStyle` so `LauncherLabelStyle` governs icon slot and spacing uniformly.
5. **Never apply `.clipShape(Capsule())` outside a button style**: Pass `shape: .capsule` so `PadRingShaped` reports `.infinity` to the gamepad focus ring.
6. **Always register interactive controls for gamepad navigation**:
   - Use `.controllerButtonStyle(...)`, `PadToggleStyle(.checkbox)`, `LauncherRadioRow`, or `LauncherSwitchStyle()` — never raw `.buttonStyle(...)` (mouse-only exceptions must use `.controllerExcluded(...)`). Note: checkboxes where left/right D-pad must stay reserved for navigation (such as `SGradeCard` `export.sgrade.toggle`) keep `.toggleStyle(.checkbox)` + `.controllerControl(id:activate:)` instead of `PadToggleStyle(.checkbox)`.
   - Custom `.plain` cards/rows/chips must declare `.controllerRingRadius(r)` matching their container corner radius.
   - Never produce double focus borders (solid cream controls use `outset: LauncherTheme.Focus.creamOutset`; dark/bordered controls use `outset: 0`; `LauncherRadioRow` uses `outset: 0`).
   - Every sheet / popover / inner sub-layer must handle `B` via `.controllerShortcut(.back)` or `.controllerBackAction(...)` without falling through to `Esc` beep.

## 4. Visual Verification Workflow

When changing UI styles, spacing, or button layouts:
1. Render the affected SwiftUI view(s) across all 6 languages (`zh`, `zh-Hant`, `en`, `ja`, `es`, `fr`) at minimum window width via `NSHostingView` + `NSWindow` + `bitmapImageRepForCachingDisplay` (same pattern as `SettingsLayoutTests.swift`) and inspect **BEFORE vs AFTER** side-by-side comparison images.
2. Verify visually:
   - No square + capsule or height mismatch in any row
   - No vertical straight-line artifacts on capsules/badges
   - No icon overflow, clipping, or truncated button text in any language

## 5. Keeping This Skill Synchronized (Mandatory)

Whenever you add, change, or deprecate any Theme Style token, reusable UI component, button/badge rule, or gamepad focus convention:
- **Update `skills/macos-launcher-theme-ui/SKILL.md` in the same PR** so every AI agent and contributor follows the exact same specification without drift.
- Keep Traditional Chinese (`zh-Hant`) UI strings aligned with Simplified Chinese (`zh`) and verify all 6 languages (`zh`, `zh-Hant`, `en`, `ja`, `es`, `fr`) have no truncated button text or hardcoded single-language labels.

## 6. Key Source Files

- [LauncherTheme.swift](../../launchers/macos/frontend/Sources/NXLauncher/LauncherTheme.swift): `ButtonShape`, `ButtonSize`, `buttonSpec`, `Focus`, `LauncherPrimaryButtonStyle`, `LauncherIconButtonStyle`, `LauncherLabelStyle`, `LauncherFlowRow`, `LauncherBadge`
- [LauncherStyles.swift](../../launchers/macos/frontend/Sources/NXLauncher/LauncherStyles.swift): `LauncherSecondaryButtonStyle`, `LauncherSwitchStyle`, `LauncherRadioRow`, `LauncherSegmented`, `LauncherSlider`
- [ConsoleButtonStyles.swift](../../launchers/macos/frontend/Sources/NX2Apple/ConsoleButtonStyles.swift): `ConsolePlayButtonStyle`, `ConsolePillButtonStyle`, `ConsoleIconButtonStyle`
- [AndroidRobotIcon.swift](../../launchers/macos/frontend/Sources/NX2Apple/AndroidRobotIcon.swift): custom Android robot glyph for the Hero Android action
- [LauncherPadNavigation.swift](../../launchers/macos/frontend/Sources/NX2Apple/LauncherPadNavigation.swift): `LauncherPadRing`, `PadRingShaped`, `B`-key layering
