#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
"""两件套导入（.s2arm + .img 放进「放这里导入」）的游戏库界面接线（读源码与资源核，不跑真机、不渲染布局）：
- 结果提示：TwoFileImport.Code 的每个码在 ImportNotice 里各映射到一句玩家句（ok 用「已安装完成」），未知码有通用句；
  句子中英两份都在、不含码名、不带原生 detail；界面只把 ImportNotice 的句子放上状态行 / 过场。
- 空库页：说清「两个文件拷进导入文件夹，回来自动导入」（带文件夹位置），给「刷新」与「怎么拷进来」；导入说明带「刷新」，讲清几种拷法。
- 扫描时机：回到前台（onResume）走 GameLibrary.scanImports，扫完旧导入目录后在 finally 里扫「放这里导入」；「刷新」走同一条。
- 用 Raynex 打开：清单在 LibraryActivity 上认 VIEW / SEND .s2arm；onResume 先盖上过场「正在导入 X…」再交 GameLibrary.receiveOpened；
  这个文件的结论到了：成功收起过场并转到这款，缺另一半时就地说并给「怎么拷进来」。
- 导入进行中：原生开始解开这一对（onImportStart）时状态行「正在导入 X（大小，GB / MB）…」，进度行跟在下面，结论到了收掉。
- 设置里原来的「导入游戏包…」（选资源包文件夹）与「原地使用游戏文件夹…」两件套下没有用处，去掉，不留指向它们的入口。
负对照：每条各改坏一次，必须红在对应那一条。
"""
from pathlib import Path
import re
import unittest
import xml.etree.ElementTree as ET

ANDROID = Path(__file__).resolve().parents[1]
JAVA = ANDROID / 'app/src/main/java/com/hrids/android'
RES = ANDROID / 'app/src/main/res'
FILES = {
    'library': JAVA / 'LibraryActivity.java',
    'shelf': JAVA / 'LibraryShelf.java',
    'notice': JAVA / 'ImportNotice.java',
    'folder': JAVA / 'ImportFolder.java',
    'twofile': JAVA / 'TwoFileImport.java',
    'gamelib': JAVA / 'GameLibrary.java',
    'boot': JAVA / 'BootContract.java',
    'manifest': ANDROID / 'app/src/main/AndroidManifest.xml',
    'en': RES / 'values/strings.xml',
    'zh': RES / 'values-zh/strings.xml',
}
# 码 → 玩家句（期望按接口约定第 3 节手写，不从被测代码推）
WANT = {
    'OK': 'library_installed', 'MISSING_IMG': 'import_missing_img', 'MISSING_S2ARM': 'import_missing_s2arm',
    'PAIR_MISMATCH': 'import_pair_mismatch', 'FORMAT_UNSUPPORTED': 'import_format_unsupported', 'ABI_MISMATCH': 'import_abi_mismatch',
    'APP_TOO_OLD': 'import_app_too_old', 'PACK_TOO_OLD': 'import_pack_too_old', 'NO_SPACE': 'import_no_space', 'BAD_FILE': 'import_bad_file',
    'GAME_RUNNING': 'import_game_running',
    'VERSION_MISMATCH': 'import_version_mismatch',   # 12-04 走查 P6：同一款、资源包号不同（版本 / 更新不同）与「不是同一款」分开说   # 12-04 走查 P4：存储锁忙（游戏在跑）单列，退出后自动再导
}
CODES = ['ok', 'missing_img', 'missing_s2arm', 'pair_mismatch', 'format_unsupported', 'abi_mismatch', 'app_too_old', 'pack_too_old', 'no_space', 'bad_file',
         'game_running', 'version_mismatch']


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
    return {n.attrib['name']: ''.join(n.itertext()) for n in ET.fromstring(xml).findall('string')}


def code(text):
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    return re.sub(r'(?m)//.*$', '', text)


def problems(src):
    bad = []

    def need(ok, what):
        if not ok:
            bad.append(what)

    # 只给小文件去注释（大文件里有 "*/*"、"content://" 这样的字面量，按正则去注释会切掉代码）；body() 自己认得注释与字符串
    lib, shelf, gamelib = src['library'], src['shelf'], src['gamelib']
    notice, folder = code(src['notice']), code(src['folder'])
    en, zh = strings(src['en']), strings(src['zh'])
    # —— 结果码 → 玩家句
    codes = dict(re.findall(r'(\w+) = "(\w+)"', body(src['twofile'], 'static final class Code')))
    need(sorted(codes.values()) == sorted(CODES), 'codes: TwoFileImport.Code is the agreed set: %s' % sorted(codes.values()))
    text = body(notice, 'static String text(Context context, TwoFileImport.Result result)')
    mapped = dict(re.findall(r'case TwoFileImport\.Code\.(\w+): return context\.getString\(R\.string\.(\w+)', text))
    # no_space 带还差多少（原生估的，0 = 不知道）：有数说「还差约 X」，没数用原句
    if re.search(r'case TwoFileImport\.Code\.NO_SPACE: return result\.needBytes > 0[^\n]*\n\s*\? context\.getString\(R\.string\.import_no_space_need, name, '
                 r'GameMods\.size\(result\.needBytes\)\)\s*: context\.getString\(R\.string\.import_no_space, name\);', text):
        mapped['NO_SPACE'] = 'import_no_space'
    need('NO_SPACE' in mapped, 'codes: NO_SPACE says how much more is needed when known, else the plain sentence')
    for lang, table in (('en', en), ('zh', zh)):
        need('%1$s' in table.get('import_no_space_need', '') and '%2$s' in table.get('import_no_space_need', ''),
             'sentences: import_no_space_need (%s) has the game and the size' % lang)
    for name in codes:
        need(mapped.get(name) == WANT.get(name), 'codes: %s has its own player sentence (%s): got %s' % (name, WANT.get(name), mapped.get(name)))
    need(len(set(mapped.values())) == len(mapped), 'codes: every code has a different sentence')
    need(re.search(r'default: return context\.getString\(R\.string\.import_failed_other, name\);', text) is not None,
         'codes: an unknown code gets the generic sentence, not the code')
    need('detail' not in text and 'result.code)' not in text.replace('switch (result.code)', ''),
         'codes: the sentence carries neither the native detail nor the code')
    for key in set(WANT.values()) | {'import_failed_other'}:
        for lang, table in (('en', en), ('zh', zh)):
            s = table.get(key)
            need(s is not None and not any(c in s for c in CODES) and 'detail' not in s,
                 'sentences: %s (%s) exists and names no code: %r' % (key, lang, s))
    for key in ('import_missing_img', 'import_missing_s2arm'):
        for lang, table in (('en', en), ('zh', zh)):
            need('%1$s.' + key.rsplit('_', 1)[1] in table.get(key, '') and '%2$s' in table.get(key, ''),
                 'sentences: %s (%s) names the missing file and the import folder' % (key, lang))
        need('context.getString(R.string.%s, name, TwoFileImport.DROP)' % key in text, 'sentences: %s gets the game name and the folder' % key)
    on_result = body(lib, 'public void onImportResult(TwoFileImport.Result result)')
    result = body(lib, 'private void importResult(TwoFileImport.Result result)')
    need('String line = ImportNotice.text(this, result);' in result and 'importLines.put(result.file, line);' in result
         and 'openingText.setText(line);' in result, 'screen: the status line and the opening sheet show the ImportNotice sentence')
    need('detail' not in on_result + result and 'result.code)' not in result.replace('missingHalf(result.code)', '').replace('equals(result.code)', ''),
         'screen: no native detail or code on screen')
    # —— 空库页与导入说明
    for lang, table in (('en', en), ('zh', zh)):
        hint = table.get('library_empty_hint', '')
        need('.s2arm' in hint and '.img' in hint and ('Settings' in hint or '设置' in hint or '設定' in hint) and '%1$s' not in hint,
             'empty library: the hint (%s) says both files go into a game folder' % lang)
        how = table.get('import_how_text', '')
        need(how.count('•') >= 4 and ('Settings' in how or '设置' in how or '設定' in how) and '%1$s' not in how,
             'import help: (%s) names the game folders and the ways in' % lang)
        note = table.get('game_dirs_note', '')
        need(('only' in note.lower() or '只从' in note) and table.get('game_dirs_none'),
             'game folders: (%s) says only configured folders are scanned' % lang)
    need('context.getString(R.string.library_empty_hint)' in shelf and 'ImportFolder.shown(' not in shelf,
         'empty library: the hint no longer points at a default folder')
    need('refreshImports.setOnClickListener(v -> listener.refreshImports());' in shelf and 'importHelp.setOnClickListener(v -> listener.importHelp());' in shelf,
         'empty library: Refresh and How to copy them in')
    helpd = body(lib, 'private void showImportHelp()')
    need('getString(R.string.import_how_text)' in helpd and '.setPositiveButton(R.string.import_refresh, (dialog, which) -> refreshImports())' in helpd,
         'import help: game folders + Refresh')
    need('SettingsCards.Row.action(getString(R.string.appsettings_import), getString(R.string.appsettings_import_note), this::showImportHelp)' in body(lib, 'private android.view.View buildAppCards()'),
         'settings: App settings import opens the import help')
    need(not re.search(r'pickPackage|useInPlace|inPlaceButton|PICK_PACKAGE|PICK_IN_PLACE|library\.importTree|R\.string\.in_place_', lib),
         'settings: no entry left for the folder-package import or in-place use')
    # —— 游戏目录（设置里指定本机存储 / SD 卡上的文件夹；两件套原地导入，.img 不挪、文件不删）
    need('PICK_GAME_DIR' in lib and 'Intent.ACTION_OPEN_DOCUMENT_TREE' in lib and 'this::pickGameDir' in lib,
         'game folders: settings entry opens the system folder picker')
    need('GameDirs.add(this, data.getData())' in lib and 'rebuildAppCards();' in lib and 'refreshImports();' in lib,
         'game folders: a picked folder is stored and scanned')
    need('GameDirs.list(this)' in lib and 'GameDirs.remove(this, dir)' in lib and 'confirmRemoveGameDir(shown)' in lib,
         'game folders: listed with remove')
    need('android.provider.Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION' in lib,
         'game folders: unreadable folder points at All files access')
    need('importGameDirs();' in gamelib and 'TwoFileImport.scanLibrary(dir.path' in gamelib
         and 'GameDirs.isImported(context, pack, img)' in gamelib and 'GameDirs.rememberImported(context, pack, img)' in gamelib,
         'game folders: library scans them in place with a remembered-import stamp')
    need('GameDirs.list(context)' in gamelib and '!dir.readable()' in gamelib,
         'game folders: unreadable folders are skipped in the scan')
    need('importGameDirs();' in gamelib and 'importPushedInbox();' in gamelib and 'TwoFileImport.settled' not in gamelib
         and 'dropScanned' not in gamelib,
         'game folders: the regular scan only walks configured folders')
    need('static final String PUSH_MARKER = ".raynex-push";' in gamelib and 'if (!marker.isFile()) return;' in gamelib,
         'game folders: the default folder is scanned only for a marked computer push')
    need('String now = GameDirs.signature(context);' in gamelib and 'gameDirsScanned' in gamelib,
         'game folders: foreground polling watches configured folders')
    need('importOpenedFolder(media[0]);' in gamelib and 'private void importOpenedFolder(File media0)' in gamelib,
         'game folders: open-with scans the inbox once')
    need('static void scanLibrary(' in src['twofile'] and 'listener.alreadyImported(pack, img)' in src['twofile']
         and 'listener.rememberImported(pack, img)' in src['twofile'],
         'game folders: in-place scan keeps the pair and skips imported pairs')
    # —— 扫描时机
    resume = body(lib, 'protected void onResume()')
    need('if (receive) receiveImport(); else library.scanImports(staging);' in resume, 'scan: onResume scans')
    scan = body(gamelib, 'void scanImports(String stagingName, Report out)')
    tail = scan[scan.index('worker.execute(() -> {\n            report = out;'):]
    need(re.search(r'finally \{\s*try \{ importTwoFiles\(\); \}', tail) is not None, 'scan: GameLibrary.scanImports scans the import folder')
    refresh = body(lib, 'private void refreshImports()')
    need('library.scanImports();' in refresh and 'showImports();' in refresh, 'scan: Refresh scans the same way')
    # 走查 P4：点刷新就是要再试一次——先清失败记录再扫（腾出空间、退出游戏以后照常重导）
    need(re.search(r'TwoFileImport\.clearFailures\(\);[^\n]*\n\s*library\.scanImports\(\);', refresh) is not None,
         'refresh: clears remembered failures before scanning')
    # 走查 P7：game.img 不见了不从库里悄悄消失——BootContract 报 ImageMissing（带内容目录 / control），库页照常列出、黄点、点开说怎么放回
    boot = src['boot']
    need('if (!img.isFile()) throw new ImageMissing(' in body(boot, 'private static void requireImage(File revision, File content, String control)')
         and 'static final class ImageMissing extends BadGame' in boot, 'image missing: BootContract reports ImageMissing')
    a0 = body(gamelib, 'private void describeA0(StringBuilder sb, File g)')
    need('catch (BootContract.ImageMissing missing)' in a0 and 'listener.onGameImageMissing(info.titleId, info.name,' in a0
         and a0.index('catch (BootContract.ImageMissing missing)') < a0.index('catch (BootContract.BadGame'), 'image missing: still listed')
    gone = body(lib, 'public void onGameImageMissing(String titleId, String name, java.io.File art)')
    need('shelf.setReady(titleId, false);' in gone and 'imageMissing.add(titleId);' in gone, 'image missing: marked on the shelf')
    need('if (imageMissing.remove(titleId)) { shelf.addGame(titleId, name, art); shelf.setReady(titleId, true); }' in lib, 'image missing: put back -> ready again')
    go = body(lib, 'private void launch(String titleId, int waited)')
    need(go[go.index('{') + 1:].lstrip().startswith('if (imageMissing.contains(titleId))') and 'R.string.library_image_missing_text' in go,
         'image missing: tapping says how to put it back instead of launching')
    need('round.setColor(ready ? READY : ATTENTION)' in shelf and 'Color.rgb(255, 199, 61)' in shelf, 'image missing: attention dot (iOS ShellPalette.attention)')
    for lang, table in (('en', en), ('zh', zh)):
        t = table.get('library_image_missing_text', '')
        need('%1$s.s2arm' in t and '%1$s.img' in t and '%2$s' not in t and ('游戏目录' in t or 'game folder' in t.lower()) and table.get('library_image_missing_title'),
             'image missing: sentence (%s) names both files and the game folder' % lang)
    # 差异表 #13：包起不来（和 App 版本不配 / 读不了 / 旧格式）也不从库里悄悄消失（同 iOS 坏包留在库里、说怎么修）——
    #   照常列出（读不出就用目录名）、黄点，点开用玩家句说原因和办法、不起局；重新推过来（onGameAvailable）恢复成能玩
    refused = a0[a0.index('if (mismatch != null) {'):a0.index('} else {', a0.index('if (mismatch != null) {'))]
    need('listener.onGameUnusable(boot.titleId, info.name,' in refused and 'R.string.library_unusable_app_text);' in refused,
         'unusable: app mismatch is listed')
    need('listener.onGameUnusable(g.getName(), g.getName(), null, R.string.library_unusable_broken_text);' in a0[a0.index('catch (BootContract.BadGame'):],
         'unusable: unreadable pack is listed under its folder name')
    legacy = body(gamelib, 'private void describeLegacy(StringBuilder sb, File g)')
    need('listener.onGameUnusable(info.titleId, info.name, null, R.string.library_unusable_app_text);' in legacy
         and 'listener.onGameUnusable(g.getName(), g.getName(), null, R.string.library_unusable_broken_text);' in legacy, 'unusable: legacy package is listed')
    shown = body(lib, 'public void onGameUnusable(String titleId, String name, java.io.File art, int reasonRes)')
    need('shelf.setReady(titleId, false);' in shown and 'unusable.put(titleId, reasonRes);' in shown, 'unusable: marked on the shelf')
    need('if (unusable.remove(titleId) != null) { names.put(titleId, name); shelf.addGame(titleId, name, art); shelf.setReady(titleId, true); }' in lib,
         'unusable: sent again -> ready again')
    need('Integer cannot = unusable.get(titleId);' in go and 'if (cannot != null) {' in go and '.setMessage(getString(cannot, names.getOrDefault(titleId, titleId)))' in go
         and go.index('if (cannot != null) {') < go.index('Intent options'), 'unusable: tapping says why and what to do instead of launching')
    for lang, table in (('en', en), ('zh', zh)):
        for key in ('library_unusable_title', 'library_unusable_app_text', 'library_unusable_broken_text'):
            t = table.get(key, '')
            need(t and (key.endswith('_title') or '%1$s' in t)
                 and not re.search(r'apk|sha|MiB|versionCode|titleId|signing|package|exception|签名|哈希|包名|异常', t, re.I),
                 'unusable: sentence (%s) %s is plain' % (lang, key))
    # —— 用 S2Arm 打开
    manifest = src['manifest']
    activity = manifest[manifest.index('android:name=".LibraryActivity"'):manifest.index('</activity>', manifest.index('android:name=".LibraryActivity"'))]
    need('android.intent.action.VIEW' in activity and 'android.intent.action.SEND' in activity and '<data android:pathPattern=".*\\\\.raynex" />' in activity,
         'open with: LibraryActivity takes VIEW / SEND .s2arm')
    need('if (opened != null) { showOpening(openedName(opened)); library.receiveOpened(opened); }' in resume,
         'open with: the opening sheet goes up before the file is handed over')
    opening = body(lib, 'private void showOpening(String displayName)')
    need('openingFile = ImportFolder.openedFile(displayName);' in opening and 'R.string.import_opening' in opening
         and 'opening.setVisibility(android.view.View.VISIBLE);' in opening, 'open with: Importing X… for the received file name')
    need(re.search(r'if \(openingFile == null \|\| !openingFile\.equalsIgnoreCase\(result\.file\)\) return;\s*if \(ok\) \{ hideOpening\(\); return; \}', result)
         is not None, 'open with: success closes the sheet')
    need('openingHelp.setVisibility(ImportNotice.missingHalf(result.code) ?' in result and 'openingHelp.setOnClickListener(v -> showImportHelp());' in lib,
         'open with: a missing half offers the import help')
    need('openingClose.setOnClickListener(v -> hideOpening());' in lib, 'open with: the sheet can always be closed (import goes on)')
    need(re.search(r'if \(listed\.contains\(result\.titleId\)\) shelf\.select\(result\.titleId\);[^\n]*\n\s*else focusTitle = result\.titleId;', result) is not None
         and 'if (titleId.equals(focusTitle)) { focusTitle = null; shelf.select(titleId); }' in lib and 'void select(String titleId)' in shelf,
         'open with: success lands on the game')
    # —— 导入进行中：原生开始解开这一对时（onImportStart）才说，结论到了收掉；不再按文件名猜
    starts = body(lib, 'public void onImportStart(String s2armName, String imgName, long bytes)')
    need('importing = getString(R.string.import_running, ImportFolder.gameName(s2armName), GameMods.size(bytes));' in starts
         and 'showImports();' in starts, 'progress: Importing X (GB / MB)… from the start event')
    need(re.search(r'new TwoFileImport\.Listener\(\) \{.*?public void onImportStart\(String s2armName, String imgName, long bytes\) '
                   r'\{ listener\.onImportStart\(s2armName, imgName, bytes\); \}', gamelib, re.S) is not None,
         'progress: GameLibrary passes the start event on')
    need('importing = null;' in result, 'progress: the result ends Importing X')
    need('status.setText(importing == null ? text : importing + "\\n" + text);' in lib, 'progress: progress lines stay under Importing X')
    need('showImports();' in resume, 'progress: shown when coming back')
    need('ImportFolder.next' not in lib and 'static File[] next(' not in folder, 'progress: no guessing from file names left')
    return bad


class ImportUiTest(unittest.TestCase):
    def sources(self):
        return {k: p.read_text(encoding='utf-8') for k, p in FILES.items()}

    def test_wiring(self):
        self.assertEqual(problems(self.sources()), [])
        print('import ui: %d codes → own player sentences (en + zh, no code / detail); empty library folder hint + Refresh + help; '
              'onResume / Refresh scan; open-with sheet; Importing X (GB / MB)' % len(CODES))

    def test_negative_controls(self):
        print('【负对照开始】', flush=True)   # 变异按设计红的输出不进门禁红步摘要（tools/test_wired_lint.py 负对照标记）
        self.addCleanup(lambda: print('【负对照结束】', flush=True))
        for key, old, new, want in [
            ('notice', 'case TwoFileImport.Code.ABI_MISMATCH: return context.getString(R.string.import_abi_mismatch, name);',
             'case TwoFileImport.Code.ABI_MISMATCH: return context.getString(R.string.import_format_unsupported, name);', 'codes: ABI_MISMATCH has its own'),
            ('notice', 'case TwoFileImport.Code.NO_SPACE: return result.needBytes > 0', 'case "no_space_x": return result.needBytes > 0',
             'codes: NO_SPACE says how much more is needed'),
            ('notice', 'default: return context.getString(R.string.import_failed_other, name);', 'default: return result.code;',
             'codes: an unknown code gets the generic sentence'),
            ('notice', 'return context.getString(R.string.import_bad_file, name);', 'return context.getString(R.string.import_bad_file, result.detail);',
             'codes: the sentence carries neither'),
            ('en', 'Copy it again.</string>', 'Copy it again (bad_file).</string>', 'sentences: import_bad_file (en)'),
            ('zh', '    <string name="import_app_too_old">', '    <string name="import_app_too_old_x">', 'sentences: import_app_too_old (zh)'),
            ('zh', '还差 %1$s.img：把它也放进「%2$s」', '还差 .img：把它也放进导入文件夹', 'sentences: import_missing_img (zh)'),
            ('library', 'String line = ImportNotice.text(this, result);', 'String line = result.code + ": " + result.detail;',
             'screen: the status line and the opening sheet show the ImportNotice sentence'),
            ('en', 'Games import only from these folders.', 'Games import from any folder.', 'game folders: (en) says only configured folders are scanned'),
            ('shelf', 'refreshImports.setOnClickListener(v -> listener.refreshImports());', 'refreshImports.setOnClickListener(v -> { });',
             'empty library: Refresh and How to copy them in'),
            ('library', '.setPositiveButton(R.string.import_refresh, (dialog, which) -> refreshImports())', '.setPositiveButton(R.string.import_refresh, null)',
             'import help: game folders + Refresh'),
            ('library', 'SettingsCards.Row.action(getString(R.string.appsettings_import), getString(R.string.appsettings_import_note), this::showImportHelp)',
             'SettingsCards.Row.action(getString(R.string.appsettings_import), getString(R.string.appsettings_import_note), this::openPack)',
             'settings: App settings import opens the import help'),
            ('library', 'if (receive) receiveImport(); else library.scanImports(staging);', 'if (receive) receiveImport();', 'scan: onResume scans'),
            ('library', 'GameDirs.add(this, data.getData())', 'true', 'game folders: a picked folder is stored and scanned'),
            ('gamelib', 'if (!dir.readable()) continue;', '', 'game folders: unreadable folders are skipped in the scan'),
            ('gamelib', 'if (!marker.isFile()) return;', '', 'game folders: the default folder is scanned only for a marked computer push'),
            ('gamelib', 'String now = GameDirs.signature(context);', 'String now = "";', 'game folders: foreground polling watches configured folders'),
            ('twofile', 'static void scanLibrary(', 'static void scanLibraryRenamed(', 'game folders: in-place scan keeps the pair and skips imported pairs'),
            ('gamelib', '                try { importTwoFiles(); }\n', '                try { }\n', 'scan: GameLibrary.scanImports scans the import folder'),
            ('library', '        library.scanImports();\n        showImports();', '        showImports();', 'scan: Refresh scans the same way'),
            ('manifest', '<data android:pathPattern=".*\\\\.raynex" />', '<data android:pathPattern=".*\\\\.zip" />', 'open with: LibraryActivity takes'),
            ('library', 'if (opened != null) { showOpening(openedName(opened)); library.receiveOpened(opened); }',
             'if (opened != null) library.receiveOpened(opened);', 'open with: the opening sheet goes up'),
            ('library', '        if (ok) { hideOpening(); return; }\n', '', 'open with: success closes the sheet'),
            ('library', 'openingHelp.setVisibility(ImportNotice.missingHalf(result.code) ?', 'openingHelp.setVisibility(false ?',
             'open with: a missing half offers the import help'),
            ('library', 'openingClose.setOnClickListener(v -> hideOpening());', 'openingClose.setOnClickListener(v -> { });',
             'open with: the sheet can always be closed'),
            ('library', 'if (titleId.equals(focusTitle)) { focusTitle = null; shelf.select(titleId); }', 'if (titleId.equals(focusTitle)) { focusTitle = null; }',
             'open with: success lands on the game'),
            ('library', 'GameMods.size(bytes));', 'bytes + " bytes");', 'progress: Importing X (GB / MB)'),
            ('gamelib', '{ listener.onImportStart(s2armName, imgName, bytes); }', '{ }', 'progress: GameLibrary passes the start event on'),
            ('library', '        importing = null;   // 一对一对按顺序导', '        // 一对一对按顺序导', 'progress: the result ends Importing X'),
            ('library', 'status.setText(importing == null ? text : importing + "\\n" + text);', 'status.setText(text);', 'progress: progress lines stay'),
            ('notice', 'case TwoFileImport.Code.PACK_TOO_OLD: return context.getString(R.string.import_pack_too_old, name);',
             'case TwoFileImport.Code.PACK_TOO_OLD: return context.getString(R.string.import_app_too_old, name);', 'codes: PACK_TOO_OLD has its own'),
            ('notice', 'return result.needBytes > 0', 'return false', 'codes: NO_SPACE says how much more'),
            ('zh', '还差约 %2$s，', '', 'sentences: import_no_space_need (zh)'),
            ('library', '        TwoFileImport.clearFailures();', '        // cleared', 'refresh: clears remembered failures'),
            ('boot', '        if (!img.isFile()) throw new ImageMissing(', '        if (false) throw new ImageMissing(', 'image missing: BootContract reports'),
            ('gamelib', 'listener.onGameImageMissing(info.titleId, info.name,', 'listener.onGameAvailable(info.titleId, info.name,', 'image missing: still listed'),
            ('library', '                unusable.remove(titleId);\n                shelf.setReady(titleId, false);', '                unusable.remove(titleId);',
             'image missing: marked on the shelf'),
            ('library', '        if (imageMissing.contains(titleId)) {', '        if (false) {', 'image missing: tapping says how'),
            ('zh', '一起放回导入时用的游戏目录', '一起放回导入文件夹', 'image missing: sentence (zh)'),
            ('gamelib', 'listener.onGameUnusable(boot.titleId, info.name,', 'listener.onGameAvailable(boot.titleId, info.name,', 'unusable: app mismatch is listed'),
            ('gamelib', '            listener.onGameUnusable(g.getName(), g.getName(), null, R.string.library_unusable_broken_text);\n'
             '            sb.append("\\n").append(g.getName()).append(": unreadable (").append(e.getMessage()).append(")");\n        }\n    }\n\n    private GameSession',
             '            sb.append("\\n").append(g.getName()).append(": unreadable (").append(e.getMessage()).append(")");\n        }\n    }\n\n    private GameSession',
             'unusable: unreadable pack is listed'),
            ('library', '                imageMissing.remove(titleId);\n                shelf.setReady(titleId, false);', '                imageMissing.remove(titleId);',
             'unusable: marked on the shelf'),
            ('library', 'if (unusable.remove(titleId) != null) { names.put(titleId, name); shelf.addGame(titleId, name, art); shelf.setReady(titleId, true); }', '',
             'unusable: sent again'),
            ('library', '        if (cannot != null) {', '        if (false) {', 'unusable: tapping says why'),
            ('en', 'made for a different version of this app', 'made for versionCode 5 of this app', 'unusable: sentence (en) library_unusable_app_text'),
            ('zh', '可能没传完或已损坏', '(BadPack: sha256 mismatch)', 'unusable: sentence (zh) library_unusable_broken_text'),
        ]:
            with self.subTest(mutant=key + ': ' + (new or old).strip()[:60]):
                src = self.sources()
                self.assertEqual(src[key].count(old), 1, old)
                src[key] = src[key].replace(old, new)
                bad = problems(src)
                hit = [b for b in bad if b.startswith(want)]
                self.assertTrue(hit, '%s: not red at %r; got %s' % ((new or old).strip(), want, bad))
                print('  %s → %s' % ((new or old).strip()[:60], hit[0]), flush=True)


if __name__ == '__main__':
    unittest.main()
