#!/usr/bin/env python3
"""Mac 宿主金手指面板（#534）的六语宿主资源与打包契约单测：
  ① 六张表（ios/l10n/<语言>.lproj/RaynexHost.strings）都有面板的三个键（cheats.mac.settings / empty / readError），
     en 值与面板代码（macos/*.m 的 s2a_mac_cheat_text(@"键", 英文兜底)）里的兜底逐字一致——宿主包带表时与 CLI 直跑没包时同一句话；
  ② 宿主包带上六张表：pack/jobs/build.py 的 stage_host_lproj 把 ios/l10n/<语言>.lproj/RaynexHost.strings 拷进
     RaynexGame.app/Contents/Resources/<语言>.lproj/，摘要随 ready.json 记（host_lproj_digest）；
  ③ 引擎快照收 ios/（表要随包发出去，否则宿主包里没有表、面板只剩英文兜底）；
  ④ 运行时取表的路走通：按面板同样的取法（主 bundle 的 <语言>.lproj → localizedStringForKey）六种语言各出自己的文案；
     没有宿主包时取不到表（面板退回英文兜底）。
缓存复用的判定（没记表摘要的旧缓存不许复用）由 pack/jobs/tests/test_host_cache.py 核。
期望按规则手写，不跑被测实现推导。
"""
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

H = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(H / "pack/jobs"))
import build as jobs_build

LANGS = ("en", "es", "fr", "ja", "zh-Hans", "zh-Hant")
TABLE = "RaynexHost.strings"
PANEL_KEYS = ("cheats.mac.settings", "cheats.mac.empty", "cheats.mac.readError")

results = []


def ck(name, ok, detail=''):
    results.append(ok)
    print(f'{"通" if ok else "不通"} {name}' + (f'：{detail}' if detail and not ok else ''))


def parse_strings(path):
    """旧式 .strings 表（"键" = "值";）：逐行读，键与值原样"""
    pairs, err = [], None
    try:
        for line in path.read_text(encoding='utf-8').splitlines():
            line = line.strip()
            if not line or line.startswith('/*') or line.startswith('//'):
                continue
            m = re.match(r'^"([^"]+)"\s*=\s*"(.*)";$', line)
            if m:
                pairs.append((m.group(1), m.group(2)))
    except OSError as error:
        err = str(error)
    return dict(pairs), err


# ① 六张表 + 面板键 + 英文兜底
tables = {}
for lang in LANGS:
    path = H / f"ios/l10n/{lang}.lproj/{TABLE}"
    values, err = parse_strings(path)
    ck(f'① {lang} 表可读', err is None and values, err or '')
    tables[lang] = values
miss = sorted(k for k in PANEL_KEYS if any(k not in tables[lang] for lang in LANGS))
ck(f'① 面板的 {len(PANEL_KEYS)} 个键在 {len(LANGS)} 张表里都有', not miss, ' '.join(miss))

fallbacks = {}
for path in sorted((H / "macos").glob("*.m")):
    text = path.read_text(encoding='utf-8')
    for key, fb in re.findall(r's2a_mac_cheat_text\(\s*@"([^"\\]+)"\s*,\s*@"([^"\\]*)"', text):
        fallbacks.setdefault(key, fb)
    for key, fb in re.findall(r'key:@"((?:cheats|common|mods)\.[^"\\]+)"\s+fallback:@"([^"\\]*)"', text):
        fallbacks.setdefault(key, fb)   # showError:key:fallback: 一类的写法，查找在函数里做
drift = sorted(f'{k}：表 {tables["en"].get(k)!r} ≠ 面板兜底 {fb!r}' for k, fb in fallbacks.items()
               if k in PANEL_KEYS and tables["en"].get(k) != fb)
ck('① 面板键的 en 值与面板代码里的英文兜底逐字一致（带包 / 不带包同一句）', not drift, ' | '.join(drift))
no_fb = sorted(k for k in PANEL_KEYS if k not in fallbacks)
ck(f'① 面板代码里给这三个键都写了英文兜底', not no_fb, ' '.join(no_fb))

# 两半分开跑（① 是两半共用的输入核对）：--pack = ②③ 打包契约，纯 Python、任何宿主（tests/macos_host_l10n_pack_test.sh）；
#   --runtime = ④ 运行时取表，要 macOS + Xcode 编探针（tests/macos_host_l10n_test.sh）；不给 = 全跑
MODE = sys.argv[1] if len(sys.argv) > 1 else ""
tmp = pathlib.Path(tempfile.mkdtemp(prefix="s2arm mac l10n "))


def done():
    shutil.rmtree(tmp, ignore_errors=True)
    fails = results.count(False)
    print(f'{"✓" if not fails else "✗"} macos_host_l10n{MODE and " " + MODE}：{len(results)} 项断言，{fails} 项不通')
    sys.exit(1 if fails else 0)


if MODE != "--runtime":
    # ② 宿主包带上六张表
    engine = tmp / "engine"
    for lang in LANGS:
        source = engine / "ios/l10n" / f"{lang}.lproj" / TABLE
        source.parent.mkdir(parents=True, exist_ok=True)
        source.write_text((H / f"ios/l10n/{lang}.lproj/{TABLE}").read_text(encoding='utf-8'), encoding='utf-8')
    app = tmp / "RaynexGame.app"

    class _Ctx:
        engine = engine

        def emit(self, *args, **kwargs):
            pass

    staged = jobs_build.stage_host_lproj(_Ctx(), app)
    ck('② 宿主包带上六张表', sorted(staged) == sorted(LANGS), ' '.join(staged))
    bad = sorted(lang for lang in LANGS if not (app / "Contents/Resources" / f"{lang}.lproj" / TABLE).is_file())
    ck('② 六张表都在宿主包 Contents/Resources/<语言>.lproj/ 里', not bad, ' '.join(bad))
    same = sorted(lang for lang in LANGS
                  if (app / "Contents/Resources" / f"{lang}.lproj" / TABLE).read_bytes()
                  != (engine / "ios/l10n" / f"{lang}.lproj" / TABLE).read_bytes())
    ck('② 宿主包里的表与源表逐字相同', not same, ' '.join(same))
    digest = jobs_build.host_lproj_digest(app)
    ck('② 摘要随表变（表改了就对不上）', digest != jobs_build.host_lproj_digest(app.parent / "other.app"))

    # ③ 引擎快照收 ios/（表随包发出去）
    sys.path.insert(0, str(H / "launchers/macos"))
    try:
        import bundle_engine
        ck('③ 引擎快照收 ios/（表随包发出去）', "ios" in bundle_engine.INPUTS, ' '.join(bundle_engine.INPUTS[:8]))
    except Exception as error:   # noqa: BLE001 - 导入失败也要报出来
        ck('③ 引擎快照收 ios/（表随包发出去）', False, str(error))
if MODE == "--pack":
    done()

# ④ 运行时取表的路走通：用生产的取法（macos/cheat_panel.m 的 s2a_mac_cheat_text，不复制一份同样的函数），
#    编一个普通可执行文件（不是 .app：不注册到系统、不会弹意外退出），六张表放在它旁边当资源目录，
#    核六种语言各出自己的文案；没有表时（CLI 直跑、缺宿主包）退回调用处写的英文兜底。
main = tmp / "probe_main.m"
main.write_text(
    '#import <Foundation/Foundation.h>\n'
    '#import "cheat_panel.h"\n'
    'int main(void) { @autoreleasepool {\n'
    '  NSString *v = s2a_mac_cheat_text(@"cheats.mac.empty", @"' + fallbacks.get("cheats.mac.empty", "") + '");\n'
    '  printf("%s\\n", v ? v.UTF8String : "(nil)");\n'
    '} return 0; }\n', encoding='utf-8')
binary = tmp / "probe"
compiled = subprocess.run(
    ["bash", "-c", 'source "$1/tools/toolchain.sh" > /dev/null && xcrun clang -fobjc-arc -O1 '
     '-Iruntime/include -Iios -Imacos "$2" macos/cheat_panel.m ios/cheats_parse.m -o "$3" '
     '-framework AppKit -framework Foundation', "_", str(H), str(main), str(binary)],
    cwd=str(H), capture_output=True)
ck('④ 取表用的探针编得出（链生产的 macos/cheat_panel.m + ios/cheats_parse.m）', compiled.returncode == 0,
   compiled.stderr.decode(errors="replace")[:300])
if compiled.returncode == 0:
    for lang in LANGS:
        dest = tmp / f"{lang}.lproj" / TABLE
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(H / f"ios/l10n/{lang}.lproj/{TABLE}", dest)
    wrong = []
    for lang in LANGS:
        out = subprocess.run([str(binary)], capture_output=True, env=dict(os.environ, S2A_UI_LANGUAGE=lang))
        got = out.stdout.decode("utf-8", errors="replace").strip()
        if got != tables[lang]["cheats.mac.empty"]:
            wrong.append(f'{lang}：{got!r}')
    ck('④ 六种语言各出自己的文案（生产函数，资源目录在可执行文件旁边）', not wrong, ' | '.join(wrong))
    bare = tmp / "bare"
    bare.mkdir()
    shutil.copy2(binary, bare / "probe")
    out = subprocess.run([str(bare / "probe")], capture_output=True, env=dict(os.environ, S2A_UI_LANGUAGE="zh-Hans"))
    got = out.stdout.decode("utf-8", errors="replace").strip()
    ck('④ 没有宿主包时退回英文兜底（CLI 直跑）', got == fallbacks.get("cheats.mac.empty"), repr(got))
done()
