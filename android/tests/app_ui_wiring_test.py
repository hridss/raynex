#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
"""安卓 App 界面按 iOS 的样子收口（读源码与资源核，不跑真机、不渲染布局）：
- 游戏库右上三个圆钮各开各的（同 iOS CoverFlowView）：调节图标开「游戏设置」一节、齿轮开「App 设置」一节、手柄钮列出已连接手柄；
  手柄数跟系统输入设备表走（挂上窗口时数、听接入 / 拔出），不写死 0。
- 设置面板分两节：全局项（导入说明、帧率显示、画质、联机、诊断）在 App 设置，本款项（存档、补丁、语言、mod、帧率补丁救场）在游戏设置。
- 空库给「刷新」和「怎么拷进来」（两件套放进「放这里导入」；导入说明与设置里「导入游戏…」同一页，细项见 import_ui_test.py）。
- 游戏局：调试面板只给诊断应用和调试构建，玩家包起局看加载页（游戏名 + 正在启动），失败在加载页上说玩家句，起局受理后收起。
- 玩家句：PlayerError 不再附原始异常串；导入成功不把技术行（哈希、MiB）给界面；写死的中英文收进资源。
- 每个 R.string 引用在 values 与 values-zh 都有（本机编不了 APK 时先拦住漏写的资源）。
负对照：每条各改坏一次，必须红在对应那一条。
"""
from pathlib import Path
import re
import unittest
import xml.etree.ElementTree as ET

ANDROID = Path(__file__).resolve().parents[1]
JAVA = ANDROID / 'app/src/main/java/org/s2arm/android'
RES = ANDROID / 'app/src/main/res'
FILES = {
    'library': JAVA / 'LibraryActivity.java',
    'shelf': JAVA / 'LibraryShelf.java',
    'controllers': JAVA / 'ControllerList.java',
    'main': JAVA / 'MainActivity.java',
    'game': JAVA / 'GameActivity.java',
    'gamelib': JAVA / 'GameLibrary.java',
    'error': JAVA / 'PlayerError.java',
    'dguard': JAVA / 'DguardNotice.java',
    'keyboard': JAVA / 'HostKeyboard.java',
    'legacy': JAVA / 'LegacyTextInput.java',
    'en': RES / 'values/strings.xml',
    'zh': RES / 'values-zh/strings.xml',
}
APP_ITEMS = ['importButton', 'fpsOverlay', 'quality', 'qualityNote', 'ldnButton', 'exportButton']   # exportButton = 故障报修（保存到文件在报修页里）
GAME_ITEMS = ['modsGame', 'stallRow', 'importSaveButton', 'exportSaveButton', 'exportBackupButton', 'patchesButton', 'languageButton',
              'languageNote', 'modsHeader', 'modsZip', 'modsFolder', 'modsList', 'modsNote']


def body(text, start):
    """start 起到花括号配平为止（字符串、字符、行注释里的括号不算）。"""
    i = text.index(start)
    k = text.index('{', i)
    depth = 0
    while k < len(text):
        c = text[k]
        if text.startswith('//', k):
            k = text.index('\n', k)
            continue
        if c in '"\'':
            k += 1
            while text[k] != c:
                k += 2 if text[k] == '\\' else 1
        elif c == '{':
            depth += 1
        elif c == '}':
            depth -= 1
            if depth == 0:
                return text[i:k + 1]
        k += 1
    raise AssertionError('unbalanced ' + start)


def strings(xml):
    return {n.attrib['name']: n.text or '' for n in ET.fromstring(xml).findall('string')}


def code(text):
    """去掉行注释与块注释（只看代码里的字面量）。"""
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    return re.sub(r'(?m)//.*$', '', text)


def problems(src):
    bad = []

    def need(ok, what):
        if not ok:
            bad.append(what)

    lib, shelf, main = src['library'], src['shelf'], src['main']
    # 三钮各开各的
    for method, call in [('openGameSettings', 'togglePanel(PANEL_GAME);'), ('openSettings', 'togglePanel(PANEL_APP);'),
                         ('openControllers', 'ControllerList.show(LibraryActivity.this);'), ('importHelp', 'showImportHelp();'),
                         ('refreshImports', 'LibraryActivity.this.refreshImports();')]:
        need(re.search(r'@Override public void %s\(\) \{ %s \}' % (method, re.escape(call)), lib) is not None,
             'chips: %s opens its own thing (%s)' % (method, call))
    need('gameSettingsChip = chip(context, Chip.SLIDERS, null, v -> { if (!games.isEmpty()) listener.openGameSettings(); });' in shelf
         and 'bar.addView(gameSettingsChip);' in shelf
         and 'bar.addView(chip(context, Chip.PAD, controllerCount, v -> listener.openControllers()));' in shelf
         and 'bar.addView(chip(context, Chip.GEAR, null, v -> listener.openSettings()));' in shelf,
         'chips: sliders / pad / gear call three different listener methods')
    # 手柄数
    attached, detached = body(shelf, 'protected void onAttachedToWindow()'), body(shelf, 'protected void onDetachedFromWindow()')
    need('setControllers(0)' not in shelf and 'controllerCount.setText(String.valueOf(ControllerList.names().size()));' in shelf,
         'controller count: real connected controllers, not a fixed 0')
    need('registerInputDeviceListener(padWatch, null)' in attached and 'countControllers();' in attached
         and 'unregisterInputDeviceListener(padWatch)' in detached, 'controller count: follows plug / unplug while the library is shown')
    need('PadFeedback.isGamepad(device)' in src['controllers'], 'controller count: same test as the in-game pad (PadFeedback.isGamepad)')
    # 面板两节：分组卡片（SettingsCards）。App 项只出现在 buildAppCards，本款项只出现在 buildGameCards
    app_cards = body(lib, 'private android.view.View buildAppCards()')
    game_cards = body(lib, 'private android.view.View buildGameCards()')
    for call in ('this::showImportHelp', 'this::openPack', 'this::showReport',
                 'AndroidLdnSettings.show(this)', 'AndroidNextendoSettings.show(this)'):
        need(call in app_cards and call not in game_cards, 'sections: %s is an App setting' % call)
    for call in ('this::showSaveManage', 'showModsDialog()',
                 'GameLanguageSettings.show(this', 'GameVolumeSettings.showLibrary(this', 'CommunityPatchSettings.show(this'):
        need(call in game_cards and call not in app_cards, 'sections: %s is a Game setting' % call)
    need('this::pickModZip' in lib and 'this::pickModFolder' in lib, 'sections: mods import rows exist')
    need('appCardsView = buildAppCards();' in lib and 'appSection.addView(appCardsView);' in lib
         and 'gameSection.addView(gameCards);' in lib,
         'sections: both sections fill from card builders')
    need(re.findall(r'more\.addView\((\w+)\)', lib) == ['appSection', 'gameSection'], 'sections: the panel holds only the two sections')
    need('sectionHeader(R.string.settings_app_section)' in lib and 'sectionHeader(R.string.settings_game_section)' in lib,
         'sections: both have a heading')
    need('close.setOnClickListener(v -> closePanel());' in lib, 'sections: the close button uses closePanel')
    toggle = body(lib, 'private void togglePanel(int section)')
    need('appSection.setVisibility(section == PANEL_APP ?' in toggle and 'gameSection.setVisibility(section == PANEL_GAME ?' in toggle,
         'sections: opening one hides the other')
    need('if (open && section == PANEL_GAME) openMods(shelf.selectedId());' in toggle, 'sections: Game settings re-read the centred game on open')
    # 空库给导入入口
    need('refreshImports.setOnClickListener(v -> listener.refreshImports());' in shelf and 'importHelp.setOnClickListener(v -> listener.importHelp());' in shelf
         and 'actions.addView(refreshImports);' in shelf and 'actions.addView(importHelp);' in shelf and 'emptyBox.addView(actions, under);' in shelf,
         'empty library: Refresh and How to copy them in buttons')
    need('emptyBox.setVisibility(games.isEmpty() ? VISIBLE : GONE);' in body(shelf, 'private void refresh()'), 'empty library: shown only with no games')
    need('SettingsCards.Row.action(getString(R.string.appsettings_import), getString(R.string.appsettings_import_note), this::showImportHelp)' in app_cards,
         'empty library: same import help as the settings button')
    # 加载页
    create = body(main, 'public void onCreate(Bundle state)')
    need('debugPanel = !gameMode || BuildConfig.DEBUG;' in create and 'if (!debugPanel) panel.setVisibility(android.view.View.GONE);' in create,
         'load page: the debug panel is for the diagnostic app and debug builds only')
    need(re.search(r'if \(gameMode\) \{[^}]*loadPage = buildLoadPage\(getIntent\(\)\.getStringExtra\(GameActivity\.NAME_EXTRA\)\);'
                   r'[^}]*root\.addView\(loadPage,[^}]*panel\.bringToFront\(\);', create) is not None,
         'load page: game sessions get it on top, the debug panel above it')
    start = body(main, 'private void tryStartGame()')
    accepted = start.index('panel.setVisibility(android.view.View.GONE);')
    need('if (loadPage != null) loadPage.setVisibility(android.view.View.GONE);' in start[accepted:start.index('} catch')],
         'load page: hidden once the start is accepted')
    for where, text in [('onCreate', create), ('tryStartGame', start), ('onSessionStop', body(main, 'public void onSessionStop('))]:
        need('panel.setVisibility(android.view.View.VISIBLE)' not in text, 'load page: %s shows failures with showFailure, not the debug panel' % where)
    fail = body(main, 'private void showFailure(String player, String debug)')
    need('if (debugPanel) panel.setVisibility(android.view.View.VISIBLE);' in fail and 'loadText.setText(player);' in fail,
         'load page: failures show the player sentence on the load page')
    need('options.putExtra(GameActivity.NAME_EXTRA, names.get(titleId));' in body(lib, 'private void launch(String titleId, int waited)')
         and 'static final String NAME_EXTRA = "s2arm.game_name";' in src['game'], 'load page: the library sends the game name')
    # 玩家句
    en, zh = strings(src['en']), strings(src['zh'])
    for lang, table in (('en', en), ('zh', zh)):
        need(sorted(re.findall(r'%\d\$s', table.get('player_err_fmt', ''))) == ['%1$s', '%2$s', '%3$s'],
             'player sentences: player_err_fmt (%s) has no raw details line' % lang)
    need('getMessage' not in body(src['error'], 'static String text(Context context, int what, Throwable error)'),
         'player sentences: PlayerError.text does not show the raw error')
    installed = body(src['gamelib'], 'private void reportInstalled(String logText, GameInstall.Result r)')
    need('tell(logText);' in installed and 'listener.onStatus(context.getString(' in installed and 'outcome(' not in installed,
         'player sentences: an install tells the log the technical line and the screen a player sentence')
    need(not re.search(r'listener\.onStatus\([^;]*(MiB|outcome\()', src['gamelib']), 'player sentences: no MiB / technical outcome on screen')
    need(not re.search(r'getString\(R\.string\.\w+, [^;]*getMessage\(\)', code(lib)), 'player sentences: library status lines carry no raw exception text')
    for key in ('dguard', 'keyboard', 'legacy'):
        literals = re.findall(r'"((?:[^"\\]|\\.)*)"', code(src[key]))
        need(not any(re.search(r'[一-鿿]', s) or s in ('Enter text', 'OK', 'Cancel') for s in literals),
             'strings: %s has no hard-coded dialog text' % key)
    need('SAVE_ATOMIC_NOTICE' not in main and 'R.string.save_atomic_notice' in main, 'strings: the save warning follows the app language')
    # 每个 R.string 引用都有中英两份
    used = set()
    for path in JAVA.glob('*.java'):
        text = src['main'] if path.name == 'MainActivity.java' else src['library'] if path.name == 'LibraryActivity.java' else path.read_text(encoding='utf-8')
        used |= set(re.findall(r'(?<![\w.])R\.string\.(\w+)', code(text)))   # android.R.string.* 是系统的，不算
    fixed = {n.attrib['name'] for n in ET.fromstring(src['en']).findall('string') if n.attrib.get('translatable') == 'false'}
    need(not (used - set(en)) and not (used - set(zh) - fixed),
         'resources: every R.string used exists in values and values-zh: missing en %s zh %s' % (sorted(used - set(en)), sorted(used - set(zh) - fixed)))
    return bad


class AppUiWiringTest(unittest.TestCase):
    def sources(self):
        return {k: p.read_text(encoding='utf-8') for k, p in FILES.items()}

    def test_wiring(self):
        self.assertEqual(problems(self.sources()), [])
        print('app ui wiring: three chips → own targets; controller count live; App / Game sections; empty-library import; '
              'load page (debug panel debug-only); player sentences; every R.string in values + values-zh')

    def test_negative_controls(self):
        print('【负对照开始】', flush=True)   # 变异按设计红的输出不进门禁红步摘要（tools/test_wired_lint.py 负对照标记）
        self.addCleanup(lambda: print('【负对照结束】', flush=True))
        for key, old, new, want in [
            ('library', '@Override public void openControllers() { ControllerList.show(LibraryActivity.this); }',
             '@Override public void openControllers() { togglePanel(PANEL_APP); }', 'chips: openControllers opens its own thing'),
            ('library', '@Override public void openSettings() { togglePanel(PANEL_APP); }',
             '@Override public void openSettings() { togglePanel(PANEL_GAME); }', 'chips: openSettings opens its own thing'),
            ('shelf', 'chip(context, Chip.GEAR, null, v -> listener.openSettings())', 'chip(context, Chip.GEAR, null, v -> listener.openGameSettings())',
             'chips: sliders / pad / gear call three different listener methods'),
            ('shelf', 'controllerCount.setText(String.valueOf(ControllerList.names().size()));', 'controllerCount.setText(String.valueOf(0));',
             'controller count: real connected controllers'),
            ('shelf', 'if (inputs != null) inputs.registerInputDeviceListener(padWatch, null);\n', '', 'controller count: follows plug / unplug'),
            ('library', 'this::showImportHelp', 'this::showReport', 'sections: this::showImportHelp is an App setting'),
            ('library', 'this::showSaveManage', 'this::showReport', 'sections: this::showSaveManage is a Game setting'),
            ('library', 'gameSection.setVisibility(section == PANEL_GAME ?', 'gameSection.setVisibility(true ?', 'sections: opening one hides the other'),
            ('library', 'appSection.addView(appCardsView);', 'gameSection.addView(appCardsView);', 'sections: both sections fill from card builders'),
            ('library', 'close.setOnClickListener(v -> closePanel());', 'close.setOnClickListener(v -> { });', 'sections: the close button uses closePanel'),
            ('shelf', 'refreshImports.setOnClickListener(v -> listener.refreshImports());', 'refreshImports.setOnClickListener(v -> { });',
             'empty library: Refresh and How to copy them in buttons'),
            ('library', 'SettingsCards.Row.action(getString(R.string.appsettings_import), getString(R.string.appsettings_import_note), this::showImportHelp)',
             'SettingsCards.Row.action(getString(R.string.appsettings_import), getString(R.string.appsettings_import_note), this::showReport)',
             'empty library: same import help as the settings button'),
            ('main', 'debugPanel = !gameMode || BuildConfig.DEBUG;', 'debugPanel = true;', 'load page: the debug panel is for the diagnostic app'),
            ('main', '            if (loadPage != null) loadPage.setVisibility(android.view.View.GONE);   // 起局已受理', '            // 起局已受理',
             'load page: hidden once the start is accepted'),
            ('main', '        if (readable != null) showFailure(readable, null);', '        if (readable != null) panel.setVisibility(android.view.View.VISIBLE);',
             'load page: onSessionStop shows failures with showFailure'),
            ('library', '        options.putExtra(GameActivity.NAME_EXTRA, names.get(titleId));', '', 'load page: the library sends the game name'),
            ('en', '<string name="player_err_fmt">%1$s: %2$s %3$s</string>', '<string name="player_err_fmt">%1$s: %2$s %3$s\\nDetails: %4$s</string>',
             'player sentences: player_err_fmt (en)'),
            ('gamelib', '        tell(logText);\n        listener.onStatus(context.getString(', '        tell(logText);\n        listener.onStatus(logText + context.getString(',
             'player sentences: an install tells the log'),
            ('library', 'show(PlayerError.text(this, R.string.player_err_start, error));',
             'show(getString(R.string.player_err_start, error.getMessage()));', 'player sentences: library status lines carry no raw exception text'),
            ('legacy', 'activity.getString(R.string.keyboard_cancel)', '"Cancel"', 'strings: legacy has no hard-coded dialog text'),
            ('zh', '    <string name="load_starting">正在启动…</string>\n', '', 'resources: every R.string used exists'),
        ]:
            with self.subTest(mutant=key + ': ' + (new or old).strip()[:60]):
                src = self.sources()
                self.assertGreaterEqual(src[key].count(old), 1, old)
                src[key] = src[key].replace(old, new)
                bad = problems(src)
                hit = [b for b in bad if b.startswith(want)]
                self.assertTrue(hit, '%s: not red at %r; got %s' % ((new or old).strip(), want, bad))
                print('  %s → %s' % ((new or old).strip()[:60], hit[0]), flush=True)


if __name__ == '__main__':
    unittest.main()
