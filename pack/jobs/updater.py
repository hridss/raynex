#!/usr/bin/env python3
"""Raynex 启动器打开时要给玩家看什么（Mac / Windows 共用，只用标准库）。

v0.3.10 起，下载、验签、替换、回滚、重启都交给业界标准组件：Mac 用 Sparkle 2，Windows 用 NetSparkle（appcast 在 dl.s2arm.com/appcast/，
发版用 Ed25519 私钥签）。这里不再有任何换版代码，只剩：

check       查最新版本（官网签名清单，取不到回退 GitHub Release），打印一行 JSON。--fresh 跳过缓存，失败也返回 JSON。
inbox       启动器打开时要给玩家看什么：查版本 + 取公告（notice.json，取不到用随包那份），按「永远只给最新一期」算出
            最多一个弹窗（这版更新了什么 / 有新版）、横幅（最新一条重要公告）、消息列表与未读数；打印一行 JSON。只读。
            顺带清掉旧自写换版在 updates/ 下留的残留（clear_stale_pending）。
            新功能大窗（docs/site/feature.json，随包）：本机没看过这一期就弹（新装、更新上来都弹一次），排在更新弹窗前面。
            --notices-only 只取公告和新功能大窗，供更新模拟模式使用。
inbox-seen  玩家关掉了：记进数据目录 updates/seen.json（--update 版本 / --after 版本 / --notice 最新看过的公告号 / --feature 新功能期号）。
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import types
from pathlib import Path


API = "https://api.github.com/repos/jhaizhou-ops/S2Arm/releases/latest"
# 官网静态文件：发版时和 Release 里的 update-manifest.json / .sig 同一份字节（发版流程写入）。走 CDN、不占 GitHub 匿名查询次数（每 IP 每小时 60 次，
#   国内共享出口很容易被限流）。安全靠清单的 Ed25519 签名，不靠来源：官网那份验签不过就当没有，回退 GitHub。
MIRROR = "https://s2arm.com/update/latest.json"
MIRROR_TIMEOUT = 8   # 官网是首选，连不上要尽快回退 GitHub：只试一次、不重试
# 官网清单说「不比本机新」时再取一份：GitHub Release 最新版里的同一份签名清单。走下载地址（不是 API，不占每小时 60 次），只试一次、取不到就以官网为准。
#   #1768：官网两份检出互相覆盖，清单回退到旧版，老玩家一直看不到新版；两处取较新的那份，任一处停在旧版都不挡更新
RELEASE_MANIFEST = "https://github.com/jhaizhou-ops/S2Arm/releases/latest/download/" + "update-manifest.json"
# 安装包仍从 GitHub Release 下载（下载链接不是 API，没有 60 次限制）；版本号取自签过名的清单
RELEASE_DOWNLOAD = "https://github.com/jhaizhou-ops/S2Arm/releases/download/v{version}/{name}"
R2_DOWNLOAD = "https://dl.s2arm.com/v{version}/{name}"   # 官网清单命中时安装包先从这里下（发版先传 R2、核过 sha256 才发官网清单），不通再退回 GitHub
ASSETS = {"mac": "Raynex-mac-arm64.dmg", "windows": "Raynex-windows-x64.zip"}
DELTAS = {"mac": "Raynex-mac-arm64-delta-{}.zip", "windows": "Raynex-windows-x64-delta-{}.zip"}
# 改名前的发版名：过渡期的官网清单 / 旧发版机可能只有旧名，照旧认，老玩家不停在旧版（sign_update_manifest.py 两种名字都签进清单）
LEGACY_ASSETS = {"mac": "S2Arm-mac-arm64.dmg", "windows": "S2Arm-windows-x64.zip"}
LEGACY_DELTAS = {"mac": "S2Arm-mac-arm64-delta-{}.zip", "windows": "S2Arm-windows-x64-delta-{}.zip"}
MANIFEST = "update-manifest.json"
SIGNATURE = "update-manifest.json.sig"
# 发版清单的 Ed25519 公钥。私钥只在发版机上（tools/sign_update_manifest.py）：Release 或发布账号被改，也改不了这份清单。
PUBLIC_KEY = "d553da82bad575ce87bf521a080c9d0997f97d189f0d517e97f80808bafc5225"
TRUSTED_HOSTS = ("github.com", "api.github.com", "objects.githubusercontent.com", "release-assets.githubusercontent.com", "s2arm.com", "dl.s2arm.com")
# 旧版启动器交出替换进程后自己退出（Mac NSApp.terminate / Windows 退出）；#931：点了「现在更新并重启」旧版却一直没退，替换进程只被动等满两分钟报
#   update_app_busy。等 EXIT_GRACE 秒还在 → 由替换进程主动结束它（先 TERM，再等 EXIT_TERM_SECONDS 秒还在就 KILL）；只结束确认是这个安装目录里的程序的进程
EXIT_GRACE, EXIT_TERM_SECONDS = 15, 10
CHUNK = 1 << 20


class UpdateError(Exception):
    def __init__(self, code, message, detail=""):
        super().__init__(message)
        self.code = code
        self.detail = detail


def version_tuple(text):
    match = re.fullmatch(r"v?(\d+)\.(\d+)\.(\d+)", (text or "").strip())
    return tuple(int(n) for n in match.groups()) if match else None


_SEMVER = re.compile(r"v?(\d+)\.(\d+)\.(\d+)(?:-([0-9A-Za-z]+(?:\.[0-9A-Za-z]+)*))?")


def version_key(text):
    """比新旧用的键（语义版本 2.0.0 的先后）：X.Y.Z 或 X.Y.Z-预发布段（如 0.6.0-test.1）；认不出 → None。
    同号的预发布排在正式版之前（0.6.0-test.1 < 0.6.0）、预发布段逐段比（数字段按数、数字段先于字母段）：
    装了测试版的人能收到同号正式版，正式版之间照旧；正式版玩家看不看预发布见 newer"""
    m = _SEMVER.fullmatch((text or "").strip())
    if not m:
        return None
    pre = m[4]
    ids = tuple((0, int(p), "") if p.isdigit() else (1, 0, p) for p in pre.split(".")) if pre else ()
    return (int(m[1]), int(m[2]), int(m[3]), 0 if pre else 1, ids)


def newer(candidate, current):
    """更新源里的 candidate 要不要给本机 current：要比它新，且正式版玩家只收正式版——
    本机是正式版（0.5.8）时预发布版（0.6.0-test.1）一律不算更新，哪怕按语义版本更大（正式渠道永远不推测试版，11-19 维护者）；
    本机是测试版时正式版和更新的测试版都收（0.6.0-test.1 → 0.6.0-test.2 / 0.6.0）"""
    c, m = version_key(candidate), version_key(current)
    if not c or not m or c <= m:
        return False
    return c[3] == 1 or m[3] == 0


def trusted(url):
    """正式版只从 GitHub 下载；S2A_UPDATE_API 是验收用的本机假 Release，设了才放开。"""
    import urllib.parse
    parts = urllib.parse.urlsplit(url)
    return bool(os.environ.get("S2A_UPDATE_API")) or (parts.scheme == "https" and parts.hostname in TRUSTED_HOSTS)


def tls_context():
    """随包 Python 在 Mac 上没有证书库：用系统根证书。Windows 的缺省上下文本来就读系统证书库。"""
    import ssl
    context = ssl.create_default_context()
    if sys.platform == "darwin":
        roots = subprocess.run(["/usr/bin/security", "find-certificate", "-a", "-p", "/System/Library/Keychains/SystemRootCertificates.keychain"],
                               capture_output=True, text=True, timeout=30).stdout
        if roots:
            context.load_verify_locations(cadata=roots)
    return context


def open_url(url, timeout, start=0):
    import urllib.request
    if not trusted(url):
        raise UpdateError("update_bad_source", "更新地址不是官方来源，已停止。")
    headers = {"User-Agent": "S2Arm-Updater", "Accept": "application/octet-stream, application/json"}
    if start:
        headers["Range"] = f"bytes={start}-"
    request = urllib.request.Request(url, headers=headers)
    return urllib.request.urlopen(request, timeout=timeout, context=tls_context())


FETCH_ATTEMPTS = 3        # 查版本、取签名清单这几个小请求：断了 / 超时再试两次（国内连 GitHub 常有一次性断开）
FETCH_RETRY_SECONDS = 2


def network_error(error, what="连接 GitHub"):
    """网络异常 → 带错误码、玩家看得懂的 UpdateError（界面按码显示原因并给「打开下载页」）：
    限流（403 / 429 且带 X-RateLimit-Remaining: 0 或 Retry-After）→ update_rate_limited，附约几分钟后恢复；
    其它 HTTP 错误 → update_server；断网、DNS、超时、连接被掐、TLS → update_network（原因写进日志 detail）"""
    import urllib.error
    if isinstance(error, UpdateError):
        return error
    if isinstance(error, urllib.error.HTTPError):
        headers = error.headers or {}
        if error.code == 429 or (error.code == 403 and (headers.get("X-RateLimit-Remaining") == "0" or headers.get("Retry-After"))):
            wait = None
            try:
                if headers.get("Retry-After"):
                    wait = int(headers["Retry-After"])
                elif headers.get("X-RateLimit-Reset"):
                    wait = int(headers["X-RateLimit-Reset"]) - int(time.time())
            except ValueError:
                wait = None
            minutes = max(1, (wait + 59) // 60) if wait and wait > 0 else None
            return UpdateError("update_rate_limited", "GitHub 暂时限制了这个网络的查询次数" + (f"，约 {minutes} 分钟后恢复" if minutes else "，过一会儿会恢复")  # 非玩家句
                               + "。当前版本没有变化，稍后再试，或打开下载页手动下载。", f"HTTP {error.code} {dict(headers)}")  # 非玩家句
        return UpdateError("update_server", f"GitHub 返回错误（HTTP {error.code}），当前版本没有变化。稍后再试，或打开下载页手动下载。", f"HTTP {error.code} {error.reason}")
    reason = getattr(error, "reason", None) or error
    kind = "超时" if isinstance(reason, TimeoutError) or "timed out" in str(reason) else type(reason).__name__
    return UpdateError("update_network", f"{what}失败（{kind}），当前版本没有变化。请检查网络后重试，或打开下载页手动下载。", f"{type(error).__name__}: {error}")


def fetch(url, timeout, limit):
    """小请求（Release 信息、签名清单）：断了 / 超时再试，限流不再试（只会更久）；还不行按 network_error 报码"""
    import http.client
    import urllib.error
    for attempt in range(FETCH_ATTEMPTS):
        try:
            with open_url(url, timeout) as response:
                return response.read(limit)
        except UpdateError:
            raise
        except (OSError, http.client.HTTPException) as error:
            failure = network_error(error)
            if failure.code == "update_rate_limited" or (isinstance(error, urllib.error.HTTPError) and error.code < 500) or attempt == FETCH_ATTEMPTS - 1:
                raise failure from error
            time.sleep(FETCH_RETRY_SECONDS * (attempt + 1))


def public_key():
    """S2A_UPDATE_PUBKEY 只给验收用的本机假 Release，和 S2A_UPDATE_API 一起设才生效。"""
    return bytes.fromhex(os.environ.get("S2A_UPDATE_API") and os.environ.get("S2A_UPDATE_PUBKEY") or PUBLIC_KEY)


def signed_manifest(assets, tag_version):
    """下载并验清单：签名不对、版本和 Release 对不上一律抛错，后面什么都不下。"""
    sys.path.insert(0, str(Path(__file__).resolve().parent))   # 启动器用 python -I 跑本文件，脚本目录不在搜索路径里
    import ed25519
    raw = fetch(assets[MANIFEST]["browser_download_url"], 30, 1 << 20)
    signature = fetch(assets[SIGNATURE]["browser_download_url"], 30, 1024)
    if not ed25519.verify(public_key(), raw, signature):
        raise UpdateError("update_bad_signature", "新版的签名校验没通过，已停止，当前版本没有变化。")
    manifest = json.loads(raw)
    if version_key(manifest.get("version")) != version_key(tag_version) or not isinstance(manifest.get("files"), dict):
        raise UpdateError("update_bad_signature", "新版的清单和发布版本对不上，已停止，当前版本没有变化。")
    return manifest


LATEST_TTL = 15 * 60   # 查版本结果在本机留 15 分钟：启动时查一次、接着下载、失败后重试都用这一份，不重复调 api.github.com（匿名每 IP 每小时 60 次）


def latest_cache(platform, current):
    """查版本结果的本机缓存（系统给本用户的临时目录）：按平台、当前版本、查询地址分开"""
    import hashlib
    key = hashlib.sha256(f"{platform}|{current}|{os.environ.get('S2A_UPDATE_API') or API}|{mirror_url()}".encode()).hexdigest()[:16]
    return Path(tempfile.gettempdir()) / f"s2arm-update-latest-{key}.json"


def latest(platform, current, fresh=False):
    """→ {available, version, ...}，启动检查可读 15 分钟缓存。玩家主动检查时 fresh=True，现查并写回缓存。"""
    cache = latest_cache(platform, current)
    try:
        if not fresh and time.time() - cache.stat().st_mtime < LATEST_TTL:
            info = json.loads(cache.read_text(encoding="utf-8"))
            if isinstance(info, dict) and isinstance(info.get("available"), bool):
                return info
    except (OSError, ValueError):
        pass
    info = query_latest(platform, current)
    try:
        # 主动检查可以和启动检查并行，各自写自己的临时文件再替换缓存。
        with tempfile.NamedTemporaryFile(dir=cache.parent, prefix=cache.name + ".", delete=False, mode="w", encoding="utf-8") as out:
            tmp = Path(out.name)
            try:
                json.dump(info, out)
                out.close()
                tmp.replace(cache)
            finally:
                tmp.unlink(missing_ok=True)
    except OSError:
        pass
    return info


def mirror_url():
    """验收用的本机假 Release（S2A_UPDATE_API）只认 S2A_UPDATE_MIRROR，没设就不查官网：单测不连真网"""
    return os.environ.get("S2A_UPDATE_MIRROR", "") if os.environ.get("S2A_UPDATE_API") else MIRROR


def release_manifest_url():
    """验收用的本机假 Release（S2A_UPDATE_API）只认 S2A_UPDATE_RELEASE_MANIFEST，没设就不取：单测不连真网"""
    return os.environ.get("S2A_UPDATE_RELEASE_MANIFEST", "") if os.environ.get("S2A_UPDATE_API") else RELEASE_MANIFEST


def mirror_manifest(url=None):
    """官网那份签名清单（或给定地址的同格式清单，地址 + ".sig" 是签名）→ dict；连不上、非 200、验签不过、格式不对一律 None（调用方回退）。"""
    url = mirror_url() if url is None else url
    if not url:
        return None
    import http.client
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import ed25519
    try:
        with open_url(url, MIRROR_TIMEOUT) as response:
            raw = response.read(1 << 20)
        with open_url(url + ".sig", MIRROR_TIMEOUT) as response:
            signature = response.read(1024)
        if not ed25519.verify(public_key(), raw, signature):
            return None
        manifest = json.loads(raw)
    except (UpdateError, OSError, http.client.HTTPException, ValueError):
        return None
    return manifest if isinstance(manifest, dict) and version_key(manifest.get("version")) and isinstance(manifest.get("files"), dict) else None


def offer(platform, version, mine, files, url_of, notes=None):
    """签过名的清单 files + 每个文件的下载地址（url_of(名字)，没有为 None）→ 给启动器的结果。
    清单里没有本平台的安装包 = 这一版没给本平台出包（如只发了 Mac），按「没有新版」安静返回、标准错误记一行，不报错
    （11-11 维护者：原先按签名不对报 update_bad_signature，只发一个平台时另一平台的老用户每次启动都看到错误）。
    清单本身验签不过、清单与发布版本对不上、下载下来的包与清单校验值不符，仍各自报错（signed_manifest / prepare）"""
    name = next((n for n in (ASSETS[platform], LEGACY_ASSETS[platform]) if isinstance(files.get(n), dict)), ASSETS[platform])
    version = version.removeprefix("v") if isinstance(version, str) else ".".join(map(str, version))   # 版本号字串（可带预发布段）或旧的数字三元组
    wanted = files.get(name)
    if not isinstance(wanted, dict):
        print(f"更新：{version} 的签名清单里没有 {name}（这一版没给本平台出包），按没有新版处理", file=sys.stderr)
        return {"available": False}
    info = {"available": True, "version": version, "size": wanted["size"], "sha256": wanted["sha256"],
            "asset": url_of(name), "assetName": name}
    if notes_valid(notes):   # 这版给玩家看的更新说明（签过名的清单里带的，见 notes_from_markdown）
        info["notes"] = notes_valid(notes)
    mine_v = mine if isinstance(mine, str) else ".".join(map(str, mine))   # mine：本机版本（字串原样，测试版 0.6.0-test.1 没有差分包、走整包）
    delta = next((d for d in (DELTAS[platform].format(mine_v), LEGACY_DELTAS[platform].format(mine_v)) if isinstance(files.get(d), dict)), DELTAS[platform].format(mine_v))
    entry = files.get(delta)
    if isinstance(entry, dict) and url_of(delta):   # 差分包同样要在清单里，不在就只走整包
        info.update(delta=url_of(delta), deltaName=delta, deltaSize=entry["size"], deltaSha256=entry["sha256"])
    return info


def query_latest(platform, current):
    """→ {available, version, ...}。只提供严格更高的版本（防降级）；校验值和大小都取自签过名的清单，不信 Release 页面。
    先查官网（mirror_manifest）：验签通过就以它为准——不比当前新就是没有新版，不再去问 GitHub（省下的正是限流的那 60 次）；
    官网拿不到 / 验签不过才查 GitHub Release。"""
    mine_name = (current or "").strip().removeprefix("v")   # 本机可以是测试版（0.6.0-test.1）：比新旧见 newer
    manifest = mirror_manifest()
    if manifest is not None:
        version = str(manifest["version"]).strip().removeprefix("v")
        if not newer(version, current):
            # 官网可能停在旧版（#1768）：再看 GitHub Release 那份签名清单，比本机新就按它给，安装包从 Release 下载地址取（R2 不一定有这版）
            other = mirror_manifest(release_manifest_url()) if release_manifest_url() else None
            if other is None or not newer(str(other["version"]).strip().removeprefix("v"), current):
                return {"available": False}
            version = str(other["version"]).strip().removeprefix("v")
            template = os.environ.get("S2A_UPDATE_API") and os.environ.get("S2A_UPDATE_DOWNLOAD") or RELEASE_DOWNLOAD
            return offer(platform, version, mine_name, other["files"], lambda name: template.format(version=version, name=name), other.get("notes"))
        template = os.environ.get("S2A_UPDATE_API") and os.environ.get("S2A_UPDATE_DOWNLOAD") or RELEASE_DOWNLOAD   # 假 Release 验收时下载也指到本机
        v = version
        info = offer(platform, version, mine_name, manifest["files"], lambda name: template.format(version=v, name=name), manifest.get("notes"))
        # 安装包先走官方域名（R2）、GitHub 当退路；假 Release 验收只认 S2A_UPDATE_R2，没设就不走（单测不连真网）
        r2 = os.environ.get("S2A_UPDATE_R2", "") if os.environ.get("S2A_UPDATE_API") else R2_DOWNLOAD
        if info.get("available") and r2:
            info.update(asset=r2.format(version=v, name=info["assetName"]), assetFallback=info["asset"])
        return info
    release = json.loads(fetch(os.environ.get("S2A_UPDATE_API") or API, 15, 8 << 20))
    version = str(release.get("tag_name") or "").strip().removeprefix("v")
    assets = {a.get("name"): a for a in release.get("assets") or [] if isinstance(a, dict)}
    package = next((assets[n] for n in (ASSETS[platform], LEGACY_ASSETS[platform]) if n in assets), None)
    if not newer(version, current) or not package or MANIFEST not in assets or SIGNATURE not in assets:
        return {"available": False}
    manifest = signed_manifest(assets, version)
    return offer(platform, version, mine_name, manifest["files"], lambda name: assets[name]["browser_download_url"] if name in assets else None, manifest.get("notes"))


NOTICE_URL = "https://jhaizhou-ops.github.io/S2Arm/notice.json"   # docs/site/notice.json，Pages 发布（docs/site/README.md）
NOTICE_LINK_HOSTS = ("github.com", "jhaizhou-ops.github.io", "s2arm.com")   # 11-10 起 s2arm.com 是官方网站


def site_dir(jobs=None):
    """随包的 docs/site（引擎快照里，launchers/macos/bundle_engine.py INPUTS）：作业层在引擎树 pack/jobs 里（源码树、两端发版的引擎快照同一布局），往上两级"""
    jobs = Path(jobs) if jobs else Path(__file__).resolve().parent
    return jobs.parents[1] / "docs" / "site"


def notice_file():
    """随包那份：引擎快照里的 docs/site/notice.json"""
    return site_dir() / "notice.json"


def notice_valid(data):
    """→ 要显示的公告 {id, text: {zh-Hans, en}, url?}；没有 id 或中英文缺一 → None（= 不显示，撤公告就这么写）。只认纯文本，链接只认官方 https 地址"""
    import urllib.parse
    if not isinstance(data, dict) or data.get("schema") != 1:
        return None
    ident, text = data.get("id"), data.get("text")
    if not (isinstance(ident, str) and re.fullmatch(r"[A-Za-z0-9._-]{1,80}", ident) and isinstance(text, dict)):
        return None
    zh, en = text.get("zh-Hans"), text.get("en")
    if not (isinstance(zh, str) and isinstance(en, str) and zh.strip() and en.strip() and len(zh) <= 600 and len(en) <= 1200):
        return None
    out = {"id": ident, "text": {"zh-Hans": zh.strip(), "en": en.strip()}}
    url = data.get("url")
    if isinstance(url, str):
        parts = urllib.parse.urlsplit(url)
        if parts.scheme == "https" and parts.hostname in NOTICE_LINK_HOSTS:
            out["url"] = url
    return out


FEATURE_TEXTS = ("kicker", "title", "what", "how", "where")


def feature_file():
    """随包那份新功能大窗：引擎快照里的 docs/site/feature.json，图片路径相对 docs/site/"""
    return notice_file().with_name("feature.json")


def _bilingual(value):
    if not isinstance(value, dict):
        return None
    zh, en = value.get("zh-Hans"), value.get("en")
    return {"zh-Hans": zh.strip(), "en": en.strip()} if isinstance(zh, str) and zh.strip() and isinstance(en, str) and en.strip() else None


def feature_spotlight(platform, current, path=None, withdrawn=()):
    """docs/site/feature.json → 这一期新功能大窗 {id, badge, url?, pages:[…]}，每页 image = {zh-Hans, en} 绝对路径；不弹 → None。每页两种版式（通用多页轮播，两端照 layout 画）：
      poster = 只写 image：一张图铺满大窗（首页海报）；detail = image + kicker / title / what / how / where（各中英两份）：上大图、下说明。
    不弹的情形：文件没有 / 格式不对 / 不给本平台 / 本机版本低于 minVersion（功能还没进这一版，热修不能先把大窗带出去）/ 官网 notice.json 的 featureWithdrawn 列了这一期。
    图不在、或说明页的文字缺一项 / 中英缺一，这一页不要；一页都不剩就不弹。
    每页还可以写（0.6.0 起，11-19 维护者定）：platforms = 只给这几个平台看（不写 = 文件里列的平台都看；iPhone App 读同一份文件、只取标了 ios 的页）；
      audience = "upgrade"：只给从旧版升上来的玩家看（inbox 判，新装的跳过）；labels = 三栏标题换字（如 where 写「要知道」），各中英两份。"""
    import urllib.parse
    path = Path(path) if path else feature_file()
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None
    if not isinstance(data, dict) or data.get("schema") != 1:
        return None
    ident = data.get("id")
    if not (isinstance(ident, str) and re.fullmatch(r"[A-Za-z0-9._-]{1,80}", ident)) or ident in withdrawn:
        return None
    platforms = data.get("platforms")
    if isinstance(platforms, list) and platform not in platforms:
        return None
    floor = version_tuple(data.get("minVersion") or "0.0.0")
    mine = re.match(r"v?(\d+)\.(\d+)\.(\d+)", (current or "").strip())
    if floor is None or not mine or tuple(int(n) for n in mine.groups()) < floor:
        return None
    def picture(rel):   # 相对 docs/site 的图 → 绝对路径；不在 docs/site 里或文件不在 → None
        if not isinstance(rel, str):
            return None
        image = (path.parent / rel).resolve()
        return str(image) if path.parent.resolve() in image.parents and image.is_file() else None
    pages = []
    for row in data.get("pages") or []:
        if not isinstance(row, dict):
            continue
        only = row.get("platforms")
        if isinstance(only, list) and platform not in only:
            continue
        # 图跟界面语言走（11-14 维护者：海报和启动器语言要一致）：image 写一个路径 = 两种语言同图；写 {zh-Hans, en} = 各用各的，英文缺了用中文
        raw = row.get("image")
        raw = raw if isinstance(raw, dict) else {"zh-Hans": raw}
        zh = picture(raw.get("zh-Hans"))
        if not zh:
            continue
        image = {"zh-Hans": zh, "en": picture(raw.get("en")) or zh}
        if not any(key in row for key in FEATURE_TEXTS):   # 海报页：只有一张图，铺满大窗
            pages.append({"layout": "poster", "image": image})
            continue
        texts = {key: _bilingual(row.get(key)) for key in FEATURE_TEXTS}
        if None not in texts.values():   # 说明页：大图 + 标题 + 是什么 / 怎么用 / 在哪用
            page = dict(texts, layout="detail", image=image)
            labels = {k: v for k, v in ((k, _bilingual(v)) for k, v in (row.get("labels") or {}).items() if k in ("what", "how", "where")) if v} \
                if isinstance(row.get("labels"), dict) else {}
            if labels:
                page["labels"] = labels
            if row.get("audience") == "upgrade":
                page["audience"] = "upgrade"
            pages.append(page)
    if not pages:
        return None
    out = {"kind": "feature", "id": ident, "badge": _bilingual(data.get("badge")) or {"zh-Hans": "新功能", "en": "New"}, "pages": pages}  # 非玩家句
    url = data.get("url")
    if isinstance(url, str):
        parts = urllib.parse.urlsplit(url)
        if parts.scheme == "https" and parts.hostname in NOTICE_LINK_HOSTS:
            out["url"] = url
    return out


def notice_remote(timeout=5):
    """官方下载页上的 notice.json → (取到了没有, 原文)。取到但内容无效 / 已撤照撤（notice_messages 给空列表），不退回随包那份"""
    import urllib.request
    url = os.environ.get("S2A_NOTICE_URL") or NOTICE_URL
    try:
        request = urllib.request.Request(url, headers={"User-Agent": "S2Arm-Launcher", "Accept": "application/json"})
        with urllib.request.urlopen(request, timeout=timeout, context=tls_context() if url.startswith("https:") else None) as response:
            body = response.read(64 << 10)
    except (OSError, ValueError, __import__("http.client").client.HTTPException, subprocess.SubprocessError):
        return False, None
    try:
        return True, json.loads(body)
    except ValueError:
        return False, None   # 拿到的不是 JSON（门户页、被劫持的网络）：当没取到


NOTE_ITEMS, NOTE_TEXT = 40, 600


def _note_item(item):
    if not isinstance(item, dict):
        return None
    zh, en = item.get("zh-Hans"), item.get("en")
    if not (isinstance(zh, str) and zh.strip() and len(zh) <= NOTE_TEXT):
        return None
    out = {"zh-Hans": zh.strip()}
    if isinstance(en, str) and en.strip() and len(en) <= NOTE_TEXT * 2:
        out["en"] = en.strip()
    return out


def notes_valid(notes):
    """清单里的 notes → {highlights: [项], sections: [{title, items: [项]}]}（项 = {zh-Hans, en?}，纯文本）；不对就 None（= 只显示版本号，不挡更新）"""
    if not isinstance(notes, dict):
        return None
    highlights = [x for x in map(_note_item, notes.get("highlights") or [])][:NOTE_ITEMS] if isinstance(notes.get("highlights"), list) else []
    sections = []
    for sec in notes.get("sections") or [] if isinstance(notes.get("sections"), list) else []:
        if isinstance(sec, dict) and isinstance(sec.get("title"), str) and sec["title"].strip() and isinstance(sec.get("items"), list):
            items = [x for x in map(_note_item, sec["items"]) if x][:NOTE_ITEMS]
            if items:
                sections.append({"title": sec["title"].strip()[:80], "items": items})
    highlights = [x for x in highlights if x]
    return {"highlights": highlights, "sections": sections} if highlights or sections else None


def notes_from_markdown(text):
    """发版说明 notes/vX.Y.Z.md → 清单里的 notes（tools/sign_update_manifest.py --notes 调）。
    「## 小节」→ sections；每条「- 」开头的中文行取加粗那句（没有加粗取整行，去掉 Markdown 记号），紧跟的缩进斜体行当英文；
    「## 亮点」一节只进 highlights（更新后第一次打开弹「这版更新了什么」只认它，程序不替人挑）"""
    def plain(line):
        line = re.sub(r"\*\*(.+?)\*\*", r"\1", line)
        line = re.sub(r"(?<!\w)[*_](.+?)[*_](?!\w)", r"\1", line)
        return re.sub(r"`([^`]*)`", r"\1", line).strip()
    sections, current = [], None
    for raw in text.splitlines():
        line = raw.rstrip()
        m = re.match(r"##\s+(.+)", line)
        if m:
            current = {"title": plain(m.group(1)), "items": []}
            sections.append(current)
            continue
        if current is None:
            continue
        m = re.match(r"\s*[-*]\s+(.+)", line)
        if m and not raw.startswith((" ", "\t")):
            bold = re.match(r"\*\*(.+?)\*\*", m.group(1).strip())
            current["items"].append({"zh-Hans": plain(bold.group(1) if bold else m.group(1))})
            continue
        m = re.match(r"\s+\*(.+)\*\s*$", line)
        if m and current["items"] and "en" not in current["items"][-1]:
            current["items"][-1]["en"] = plain(m.group(1))
    highlights = [i for s in sections if s["title"] == "亮点" for i in s["items"]]  # 非玩家句
    return notes_valid({"highlights": highlights, "sections": [s for s in sections if s["title"] != "亮点"]})  # 非玩家句


PLATFORMS = ("mac", "windows")


def notice_messages(data, platform, current=None):
    """notice.json → 本平台的公告列表，最新的在前：[{id, level, text, url?}]。
    新版读 messages 数组（每条 id / level important|info / platforms / text / url，数组按最新在前排）；没有 messages 时把顶层那条（旧版也认）当一条全平台「重要」。
    platforms 不写 = 全平台；写了只给列着的平台（11-12：Mac 上不再看到 Windows 的公告）。
    maxVersion（11-14）：只给这一版及更早的本机看（如「0.3.9 及更早请下 dmg」不该一直挂在新版上）；current 给不出版本号时照常显示"""
    if not isinstance(data, dict) or data.get("schema") != 1:
        return []
    rows = data.get("messages") if isinstance(data.get("messages"), list) else None
    if rows is None:
        top = notice_valid(data)
        return [dict(top, level="important")] if top else []
    out = []
    for row in rows[:50]:
        item = notice_valid(dict(row, schema=1)) if isinstance(row, dict) else None
        platforms = row.get("platforms") if isinstance(row, dict) else None
        if item is None or (platforms is not None and (not isinstance(platforms, list) or platform not in platforms)):
            continue
        ceiling, mine = version_tuple(row.get("maxVersion") or ""), re.match(r"v?(\d+)\.(\d+)\.(\d+)", (current or "").strip())
        if ceiling and mine and tuple(int(n) for n in mine.groups()) > ceiling:
            continue
        item["level"] = "important" if row.get("level") == "important" else "info"
        out.append(item)
    return out


def notice_data(remote=None, bundled=None):
    """先官方下载页，取不到用随包那份 → notice.json 原文 dict（没有就 {}）"""
    got, raw = (remote or notice_remote)()
    if got:
        return raw if isinstance(raw, dict) else {}
    try:
        return json.loads((bundled or notice_file()).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}


def save_json(path, data):
    path = Path(path); path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_text(json.dumps(data, ensure_ascii=False), encoding="utf-8")
    tmp.replace(path)


def seen_path(private_root):
    return Path(private_root) / "updates" / "seen.json"


def seen_state(private_root):
    try:
        data = json.loads(seen_path(private_root).read_text(encoding="utf-8"))
        return data if isinstance(data, dict) else {}
    except (OSError, ValueError):
        return {}


def installed_notes(private_root, version):
    try:
        return notes_valid(json.loads((Path(private_root) / "updates" / "notes" / f"{version}.json").read_text(encoding="utf-8")))
    except (OSError, ValueError):
        return None


def inbox(platform, current, private_root, check=None, notices=None, feature=None, *, notices_only=False):
    """启动器打开时要给玩家看什么（两端共用，11-13 维护者定：永远只给最新一期，不叠加、不补弹）→
      popup：最多一个。「这版更新了什么」（刚换上新版、这版说明里有「亮点」、没关过）优先，其次「有新版」（这一版没提示过）；
             跳过的版本不补弹——只看当前版本和最新那一版。
      banner：本平台最新一条「重要」公告，玩家没看过才给；更旧的重要公告不再出横幅。
      messages：公告（最新在前）+ 更新说明（最新版 / 当前版），只在「消息」里列着；unread 只算最新那条公告没看过。
    「看过」按最新一条公告的号记（seen.json noticeSeen）：列表里排在它后面（更旧）的都算看过，跳过的几期自然不补。
    check：本次查版本的结果（latest()）；notices：本平台公告列表（notice_messages）；feature：这一期新功能大窗（feature_spotlight）。
    新功能大窗排在最前：本机没看过这一期（seen.json featureSeen）就弹，新装（没有 seen.json）和更新上来都算；更新弹窗留到下次打开。
    只读，不改 seen.json（玩家关掉时 inbox_seen 才记）"""
    seen = seen_state(private_root)
    check = check if not notices_only and isinstance(check, dict) else {"available": False}
    notices = notices or []
    seen_at = next((i for i, n in enumerate(notices) if n["id"] == seen.get("noticeSeen")), None)
    def is_seen(i):
        return seen_at is not None and i >= seen_at
    for i, n in enumerate(notices):
        n["unread"] = not is_seen(i) and i == 0
    popup = None
    # 这版的说明只在「从旧版里点更新、换上这一版」时记在本机（启动器开始下载新版时写 updates/notes/<版本>.json），有它就说明是刚更新上来的；手动装的新版没有，不弹
    mine = None if notices_only else installed_notes(private_root, current)
    # 只给升级上来的玩家看的页（audience=upgrade）：本机记过「看过什么」（seen.json）或有从旧版点更新留下的这版说明 = 升级上来的；新装的去掉这几页
    if feature and not (seen or mine) and any(p.get("audience") == "upgrade" for p in feature.get("pages") or []):
        pages = [p for p in feature["pages"] if p.get("audience") != "upgrade"]
        feature = dict(feature, pages=pages) if pages else None
    if feature and seen.get("featureSeen") != feature["id"]:
        popup = feature
    elif mine and mine.get("highlights") and seen.get("afterShown") != current:
        popup = {"kind": "afterUpdate", "version": current, "notes": mine}
    elif check.get("available") and check.get("version") and seen.get("updatePrompted") != check["version"]:
        popup = {"kind": "update", "version": check["version"], "notes": check.get("notes")}
    important = next(((i, n) for i, n in enumerate(notices) if n.get("level") == "important"), None)
    banner = important[1] if important and not is_seen(important[0]) else None
    messages = [dict(n, kind="notice") for n in notices]
    if feature:   # 新功能大窗看过之后在「消息」里留一条，点开再看一遍（11-19 维护者定）
        messages.append(dict(feature, kind="feature"))
    if check.get("available") and check.get("version"):
        messages.append({"kind": "update", "version": check["version"], "notes": check.get("notes"), "installed": False})
    if mine:
        messages.append({"kind": "update", "version": current, "notes": mine, "installed": True})
    return {"popup": popup, "banner": banner, "messages": messages, "unread": sum(1 for n in notices if n["unread"]), "update": check}


def inbox_seen(private_root, update=None, after=None, notice=None, feature=None):
    """玩家关掉了：update = 「有新版」那一版（以后再说）；after = 「这版更新了什么」那一版；notice = 看过的最新一条公告号（关横幅 / 打开消息）；
    feature = 看过的新功能大窗期号（关掉 / 看完都算）"""
    seen = seen_state(private_root)
    for key, value, pattern in (("updatePrompted", update, r"\d+\.\d+\.\d+"), ("afterShown", after, r"\d+\.\d+\.\d+"),
                                ("noticeSeen", notice, r"[A-Za-z0-9._-]{1,80}"), ("featureSeen", feature, r"[A-Za-z0-9._-]{1,80}")):
        if value is not None:
            if not re.fullmatch(pattern, value):
                raise ValueError(f"{key} 不对")  # 非玩家句
            seen[key] = value
    save_json(seen_path(private_root), seen)
    return seen


def emit(**fields):
    print(json.dumps(fields, ensure_ascii=False), flush=True)


VERSION_DIR = re.compile(r"\d+(?:\.\d+)+")
# 旧自写换版（v0.3.9 及以前的 prepare / apply）在 updates/ 下留的东西：v0.3.10 起换版交给 Sparkle / NetSparkle，没人再读，启动时清掉
LEGACY = ("pending.json", "health.ok", "last_failure.json", "apply.log", ".update.lock", "runner")


def legacy_apply_running(updates):
    """旧自写换版（v0.3.9 及以前）的替换进程还在：它换版全程持着 updates/.update.lock（内核文件锁，进程没了自动放）"""
    lock = Path(updates) / ".update.lock"
    try:
        fd = os.open(lock, os.O_RDWR)
    except OSError:
        return False
    try:
        if os.name == "nt":
            import msvcrt
            try:
                msvcrt.locking(fd, msvcrt.LK_NBLCK, 1)
            except OSError:
                return True
            os.lseek(fd, 0, 0); msvcrt.locking(fd, msvcrt.LK_UNLCK, 1)
        else:
            import fcntl
            try:
                fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except OSError:
                return True
            fcntl.flock(fd, fcntl.LOCK_UN)
        return False
    finally:
        os.close(fd)


def clear_stale_pending(private_root, current):
    """启动时清掉旧自写换版的残留（pending.json、health.ok、runner/、按版本号命名的整份新版……，可达几百 MB）；
    updates/notes/（换上新版后弹「这版更新了什么」用，启动器开始下载时写）和 seen.json 不动。返回是否清了东西。
    旧版（v0.3.9 及以前）用自写更新器升上来时，它的替换进程换完版、拉起新版后会等 updates/health.ok（HEALTH_SECONDS 秒）证明新版起来了，
    等不到就当「新版没能启动」把正在跑的新版目录挪走删掉、装回旧版（11-14 本机复现：0.3.9 → 0.3.10 换上 90 秒后回滚，新版进程脚下
    的 App 变回 0.3.9、又拉起一个 0.3.9；中途读到半份 App 就是「内置 Python 缺失」、新旧件混装、封存坏）。所以这里先回它这一声；
    它还持着锁（还在换版）就什么都不删——runner/ 是它正在跑的 Python，删了它会中途崩出半新半旧；它确认后自己删备份，下次启动再清残留"""
    updates = Path(private_root) / "updates"
    if not updates.is_dir():
        return False
    if (updates / "pending.json").exists() or legacy_apply_running(updates):
        try:
            (updates / "health.ok").write_text("ok", encoding="utf-8")
        except OSError:
            pass
        if legacy_apply_running(updates):
            return False
    gone = False
    for item in list(updates.iterdir()):
        if item.name in LEGACY or (item.is_dir() and VERSION_DIR.fullmatch(item.name)):
            try:
                shutil.rmtree(item) if item.is_dir() and not item.is_symlink() else item.unlink()
                gone = True
            except OSError:
                pass
    return gone


LEFTOVER_SUFFIXES = (".s2arm-old", ".s2arm-new", ".s2arm-bad")   # 旧自写换版（≤0.3.9 apply / swap）在安装目录旁边起的名字


def install_dir(here=None):
    """本文件所在的安装目录：Mac Raynex.app/Contents/Resources/Engine/pack/jobs/updater.py 往上五层、Windows <安装目录>/Engine/pack/jobs/updater.py 往上三层。
    认不出（源码树里跑）→ None"""
    up = Path(here or __file__).resolve().parents
    app, win = up[5] if len(up) > 5 else None, up[3]
    if app is not None and app.name.endswith(".app") and (app / "Contents" / "Info.plist").is_file():
        return app
    if (win / "Raynex.exe").is_file() and (win / "Engine").is_dir():
        return win
    return None


def running_executables():
    """当前所有进程的可执行文件路径（看不了进程表 → None，调用方当「在用」不删）。
    Windows 不能靠「改名失败 = 在用」：11-14 Windows 实测，目录里的 python.exe 正在跑，整目录改名照样成功"""
    try:
        if os.name == "nt":
            cmd = ["powershell", "-NoProfile", "-Command", "Get-CimInstance Win32_Process | ForEach-Object { $_.ExecutablePath }"]
        else:
            cmd = ["/bin/ps", "-axww", "-o", "command="]
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=30, encoding="utf-8", errors="replace")
    except (OSError, subprocess.SubprocessError):
        return None
    if r.returncode != 0:
        return None
    return [line.strip() for line in r.stdout.splitlines() if line.strip()]


def in_use_by(executables):
    """→ folder 判定函数：有进程的可执行文件在这个目录里（启动器、内置 Python、游戏宿主……）；进程表拿不到一律算在用"""
    def check(folder):
        if executables is None:
            return True
        prefix = os.path.normcase(str(folder)) + os.sep
        return any(os.path.normcase(line).startswith(prefix) for line in executables)
    return check


def sweep_install_leftovers(private_root, install=None, *, in_use=None):
    """旧自写换版留在安装目录旁的残骸（11-14 Windows 实测：0.3.9 → 0.3.10 回滚没成，旁边留下完整的 Raynex.s2arm-old 约 680 MB 和空的 .s2arm-bad；
    Mac 半途换版也会留 .s2arm-new / .s2arm-old）启动时清掉。只认「安装目录名 + 这三个后缀」，不碰别的；旧替换进程还持着更新锁（还在换版）就不动；
    有进程在用的不删——Mac 看进程表；Windows 先整目录改名到临时名，文件被占用改名就失败、照样跳过。清掉的每一个记进 update.log。返回清掉的目录名"""
    install = Path(install) if install else install_dir()
    if install is None or legacy_apply_running(Path(private_root) / "updates"):
        return []
    candidates = [install.with_name(install.name + suffix) for suffix in LEFTOVER_SUFFIXES] + list(install.parent.glob(install.name + ".s2arm-*.deleting"))
    if not any(c.is_dir() for c in candidates):
        return []   # 绝大多数启动走这里：不起进程表
    if in_use is None:
        in_use = in_use_by(running_executables())
    log = lambda what: record_failure(types.SimpleNamespace(private_root=str(private_root)), "update_leftover_removed", what)
    gone = []
    for suffix in LEFTOVER_SUFFIXES:
        leftover = install.with_name(install.name + suffix)
        if not leftover.is_dir() or leftover.is_symlink() or in_use(leftover):
            continue
        try:
            size = sum(f.stat().st_size for f in leftover.rglob("*") if f.is_file() and not f.is_symlink())
        except OSError:
            size = 0
        doomed = leftover.with_name(leftover.name + ".deleting")
        try:
            if doomed.exists():
                shutil.rmtree(doomed, ignore_errors=True)
            os.rename(leftover, doomed)   # 先改名再删：删到一半断电 / 被杀，下次认 .deleting 接着删，不留半个像样的旧版
        except OSError:
            continue
        shutil.rmtree(doomed, ignore_errors=True)
        if doomed.exists():
            continue   # 只删掉一部分：留着 .deleting，下次启动接着删
        gone.append(leftover.name)
        log(f"清掉了旧版应用内更新留下的 {leftover}（{size / 1048576:.0f} MB）")
    for left in install.parent.glob(install.name + ".s2arm-*.deleting"):   # 上次删到一半的
        if not left.is_dir() or left.is_symlink() or in_use(left):
            continue
        shutil.rmtree(left, ignore_errors=True)
        if not left.exists():
            gone.append(left.name)
            log(f"清掉了上次没删完的 {left}")
    return gone


def _sha256(path):
    """文件的 sha256 十六进制（同 core.digest；本文件不 import core，换版进程里只有 updater.py）"""
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def sweep_engine_strays(private_root, install=None):
    """Windows 安装目录 Engine 里「历史版本发过、本版不再发」的文件，每个新版本第一次打开时删掉（D-4688）。
    便携版 zip 解压覆盖旧目录不删旧版多出来的文件（安装程序 InstallDelete 会整删 Engine，App 内更新也走安装程序，都没有这个问题）：
    0.7.3 把 dsh/Pull.cs 挪进 dsh/pull/，覆盖解压后旧 Pull.cs 留在原处，按目录算的预编件源码摘要（translator/dsh_batch.py src_digest）
    多算一个文件，对不上，每款「更新这款」都失败。按目录认文件的地方不止这一处，所以在这里统一清，不在各摘要里各自过滤。
    要清的只是「我们自己发过、新版不再发的文件」：engine.json 的 removed 表（发版时按 git 历史算，launchers/macos/bundle_engine.py removed_paths）
    列着路径和当时发出的 sha256；本地文件哈希等于其中一个才删。玩家改过的同名文件、清单外别的一切（玩家放进程序文件夹的游戏库、密钥、mod、存档等）
    原地不动，只在 update.log 记一行。只在 Windows 安装目录做（Mac 的 Engine 在签了名的 .app 里，动了签名就坏）。
    同一引擎号做过就不再扫（标记在私有目录 updates/engine-swept.json）；有删不掉的不记标记、下次再清。清单读不到 / 不完整：一个不动，记日志。返回删掉的相对路径"""
    install = Path(install) if install else install_dir()
    if install is None or not (install / "Raynex.exe").is_file():
        return []
    engine = install / "Engine"
    args = types.SimpleNamespace(private_root=str(private_root))
    try:
        manifest = json.loads((engine / "engine.json").read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        record_failure(args, "engine_manifest_unreadable", "引擎清单读不到，没有清理引擎目录", f"{engine / 'engine.json'}: {error}")   # 非玩家句：只写 update.log
        return []
    files, identity, removed = (manifest.get("files"), manifest.get("id"), manifest.get("removed", {})) if isinstance(manifest, dict) else (None, None, None)
    if not isinstance(files, dict) or not files or not isinstance(identity, str) or not identity or not isinstance(removed, dict):
        record_failure(args, "engine_manifest_unreadable", "引擎清单不完整（缺文件表、引擎号或已移除表），没有清理引擎目录", str(engine / "engine.json"))   # 非玩家句：只写 update.log
        return []
    mark = Path(private_root) / "updates" / "engine-swept.json"
    try:
        if json.loads(mark.read_text(encoding="utf-8")).get("id") == identity:
            return []
    except (OSError, ValueError, AttributeError):
        pass
    keep = {k.replace("\\", "/") for k in files} | {"engine.json"}   # Windows 发版机写的清单是反斜杠
    gone, changed, stuck = [], [], 0
    for rel, sums in sorted(removed.items()):
        parts = Path(rel.replace("\\", "/")).parts
        if not parts or Path(rel).is_absolute() or ".." in parts or "/".join(parts) in keep or not isinstance(sums, list):
            continue
        path = engine.joinpath(*parts)
        try:
            if not path.is_file() or path.is_symlink():
                continue
            if _sha256(path) not in sums:
                changed.append("/".join(parts))
                continue
            path.unlink()
        except OSError:   # 被占用 / 读不了：这次不记标记，下次打开再清
            stuck += 1
            continue
        gone.append("/".join(parts))
    listed = keep | set(gone) | set(changed)
    others = sorted(rel for top, _, names in os.walk(engine) for rel in (os.path.relpath(os.path.join(top, n), engine).replace(os.sep, "/") for n in names) if rel not in listed)
    if gone:
        record_failure(args, "engine_stray_removed", f"删掉了引擎目录里旧版发过、本版不再发的 {len(gone)} 个文件（覆盖解压留下的）", "\n".join(gone[:200]))   # 非玩家句：只写 update.log
    if changed:
        record_failure(args, "engine_stray_kept", f"引擎目录里有 {len(changed)} 个旧版文件被改过，没有删", "\n".join(changed[:200]))   # 非玩家句：只写 update.log
    if others:
        record_failure(args, "engine_extra_kept", f"引擎目录里有 {len(others)} 个清单外的文件，没有动", "\n".join(others[:50]))   # 非玩家句：只写 update.log
    if stuck:
        return gone
    try:
        mark.parent.mkdir(parents=True, exist_ok=True)
        mark.write_text(json.dumps({"id": identity}) + "\n", encoding="utf-8")
    except OSError:
        pass
    return gone



def record_failure(args, code, message, detail=""):
    """失败原因写进诊断包会收的日志（core.logs_root：默认位置的 logs/，库没建好时私有目录/logs）：界面只有一句话，玩家反馈时靠这里定位"""
    root = getattr(args, "private_root", None)
    if not root:
        return
    try:
        # 与 core.logs_root 同一条规则（<私有目录>/logs）。不 import core：替换进程跑在 updates/runner/，那里只有 updater.py，
        #   原先 from core import logs_root 在换版时必然 ImportError、被下面吞掉——换版失败从没写进过 update.log（#828）
        log = Path(root).expanduser().resolve() / "logs" / "update.log"
        log.parent.mkdir(parents=True, exist_ok=True)
        with open(log, "a", encoding="utf-8") as out:
            out.write(f"{time.strftime('%Y-%m-%d %H:%M:%S')} {code} {message}\n{str(detail or '').strip()[-2000:]}\n")
    except (OSError, ImportError):
        pass


def main(argv=None):
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="command", required=True)
    p = sub.add_parser("check")
    p.add_argument("--platform", required=True, choices=sorted(ASSETS))
    p.add_argument("--current", required=True)
    p.add_argument("--fresh", action="store_true")
    p = sub.add_parser("inbox"); p.add_argument("--private-root", required=True); p.add_argument("--platform", required=True, choices=sorted(ASSETS))
    p.add_argument("--current", required=True)
    p.add_argument("--notices-only", action="store_true")
    p = sub.add_parser("inbox-seen"); p.add_argument("--private-root", required=True)
    p.add_argument("--update"); p.add_argument("--after"); p.add_argument("--notice"); p.add_argument("--feature")
    a = ap.parse_args(argv)
    # 打开时要看什么（inbox）：查版本、取公告都可能失败，失败不走下面的更新失败记录（不写 update.log），查不到就当没有新版、没有公告，界面照常
    if a.command == "inbox":
        check = None
        if not a.notices_only:
            try:
                clear_stale_pending(a.private_root, a.current)
            except OSError:
                pass
            try:
                sweep_install_leftovers(a.private_root)
            except OSError:
                pass
            try:
                sweep_engine_strays(a.private_root)
            except OSError:
                pass
            try:
                check = latest(a.platform, a.current)
            except (UpdateError, OSError, ValueError, KeyError, __import__("http.client").client.HTTPException) as error:
                check = {"available": False, "error": getattr(error, "code", type(error).__name__)}
        data = notice_data()
        withdrawn = [i for i in data.get("featureWithdrawn") or [] if isinstance(i, str)] if isinstance(data.get("featureWithdrawn"), list) else []
        feature = feature_spotlight(a.platform, a.current, withdrawn=withdrawn)
        print(json.dumps(inbox(a.platform, a.current, a.private_root, check, notice_messages(data, a.platform, a.current),
                               feature, notices_only=a.notices_only), ensure_ascii=False))
        return 0
    if a.command == "inbox-seen":
        try:
            inbox_seen(a.private_root, a.update, a.after, a.notice, a.feature)
        except (OSError, ValueError) as error:
            print(json.dumps({"error": str(error)}, ensure_ascii=False))
            return 1
        print(json.dumps({"ok": True}))
        return 0
    try:
        print(json.dumps(latest(a.platform, a.current, fresh=a.fresh), ensure_ascii=False))   # check
        return 0
    except UpdateError as error:
        if a.fresh:
            emit(available=False, error=error.code)
            return 0
        record_failure(a, error.code, str(error), error.detail)
        emit(state="failed", code=error.code, message=str(error))
    except (OSError, ValueError, KeyError, TypeError, AttributeError, ImportError, subprocess.SubprocessError,
            __import__("zipfile").BadZipFile, __import__("http.client").client.HTTPException) as error:
        if a.fresh:
            emit(available=False, error="update_failed")
            return 0
        record_failure(a, "update_failed", type(error).__name__, f"{error}\n{getattr(error, 'stderr', '') or ''}")
        emit(state="failed", code="update_failed", message=f"更新没有完成，旧版没有变化（{type(error).__name__}）。请检查网络后重试。")
    return 1


if __name__ == "__main__":
    sys.exit(main())
