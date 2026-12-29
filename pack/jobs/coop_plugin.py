"""U 线：按款合作联机插件描述符、私有偏好与一次性入房意图（docs/旷野之息联机/16 界面设置与文案规格.md）。

- 插件描述符只对匹配的游戏安装项生成（程序号 + 目标构建 + 平台），通用启动设置页只渲染描述符。
- 私有偏好按本地用户、游戏安装项、插件 ID 隔离，存这款游戏文件夹的 coop.json（0600）；
  只保存玩家明确选择记住的地址与昵称，房间码默认不落盘。
- Mac 常驻设置单独保存在私有的 coop-mac.json，房间码只供生成本局配置，描述符只返回是否已保存。
- 一次性入房意图存 coop-next.json（0600），只在匹配的游戏安装项 / 玩家 / 构建启动时消费一次；
  起局前固定到本局世界目录的 session-coop.ini（由 build.coop_launch_session 调用 consume）。
- 旧全局 coop.ini 不参与普通启动；玩家进入匹配插件时可选择导入（仅地址与昵称）或跳过，
  处理结果记在合作插件状态里，写入成功前不动旧文件，也不删除旧文件。
"""
from __future__ import annotations

import json
import os
import secrets
from pathlib import Path

from core import Failure, atomic
import layout
from coop_save import CoopSaveError, RULE_DEFAULTS, read_coop_ini, room_rules

PLUGIN_ID = "s2a.coop.botw"
PROGRAM_ID = "01007EF00011E000"
REQUIRED_VERSION = "1.9.0"
PLUGIN_VERSION = "0.1.0"
CONFIG_VERSION = 1
NAME_KEY = "settings.coop"
APPLY = "restart"
# D2 已接的宿主：Mac 与鸿蒙（鸿蒙按款设置在 PlayerSettings.ets，起局参数与 Mac 共用 S2A_COOP_CONFIG）。
# 其它平台明确报「这台设备不能联机」，不假装可用。
PLATFORMS = ("mac", "ohos")
PLATFORM = PLATFORMS[0]
ACTIONS = ("join", "host")
STATE_FILE = "coop.json"
MAC_CONFIG_FILE = "coop-mac.json"   # 塞尔达专用下面那组配置的常驻保存（configure / mac_config）
INTENT_FILE = "coop-next.json"
LEGACY_FILE = "coop.ini"
LEGACY_SOURCE = "coop.ini"


def _packs(game):
    return [p for p in (game.get("packages") or []) if p.get("type") in ("base", "update")]


def installed_version(c, gid):
    """已安装记录（游戏文件夹的 game.json）：{packages / display / version}。库目录的 catalog 记录有时没有包版本
    （较早导入的项），这里补读一份；读不到返回 {}。"""
    try:
        path = layout.path(c, gid, "game.json", create=False)
        data = json.loads(Path(path).read_text(encoding="utf-8"))
    except (OSError, ValueError, TypeError):
        return {}
    return data if isinstance(data, dict) else {}


def game_version(game, c=None):
    rec = game or {}
    if c is not None and not rec.get("display") and not rec.get("version") and not _packs(rec):
        rec = installed_version(c, rec.get("id", "")) or rec
    packs = sorted(_packs(rec), key=lambda p: (p.get("type") == "update", p.get("version", 0)))
    shown = [p.get("display") for p in packs if p.get("display")]
    v = shown[-1] if shown else (rec.get("display") or rec.get("version") or "")
    return str(v).lstrip("vV")


def game_build(game):
    packs = sorted(_packs(game), key=lambda p: (p.get("type") == "update", p.get("version", 0)))
    for p in reversed(packs):
        builds = p.get("builds")
        if isinstance(builds, dict) and builds.get("main"):
            return str(builds["main"]).lower()
    return game_version(game)


def supports(game):
    return str((game or {}).get("id", "")).upper() == PROGRAM_ID


def applicable(game):
    """这款游戏有没有合作联机插件（只看程序号，不看平台 / 版本 / 状态）。

    给「按款设置」用（community.mac_settings 的 zeldaOnly 选项）：别的页面要完整描述符用 plugins_for。"""
    return supports(game)


def availability(game, platform=PLATFORM):
    """(可用, 原因)。原因：not_applicable / platform / build_mismatch / ""。"""
    if not supports(game):
        return False, "not_applicable"
    if platform not in PLATFORMS:
        return False, "platform"
    if game_version(game) != REQUIRED_VERSION:
        return False, "build_mismatch"
    return True, ""


def current_user(c):
    r = getattr(c, "r", None)
    if isinstance(r, dict) and r.get("player") is not None:
        from saves import requested_player
        return requested_player(r)["user"]
    return "default"


def _state_path(c, gid, create=False):
    return layout.path(c, gid, STATE_FILE, create=create)


def _intent_path(c, gid, create=False):
    return layout.path(c, gid, INTENT_FILE, create=create)


def _read_json(path):
    try:
        data = json.loads(Path(path).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None
    return data if isinstance(data, dict) else None


def _write_private(path, data):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.is_symlink():
        raise Failure("联机配置文件不能用符号链接。", code="job_failed")
    atomic(path, data)
    try:
        os.chmod(path, 0o600)
    except OSError:
        pass


def _load_state(c, gid):
    data = _read_json(_state_path(c, gid))
    if not data or data.get("pluginID") != PLUGIN_ID or not isinstance(data.get("users"), dict):
        return {"schema": 1, "pluginID": PLUGIN_ID, "users": {}}
    return data


def _clean_text(value, what, limit, ascii_only=False):
    if value is None:
        return ""
    if not isinstance(value, str):
        raise Failure(f"联机配置 {what} 格式不对。", code="job_failed")
    v = value.strip()
    if len(v) > limit:
        raise Failure(f"联机配置 {what} 太长。", code="job_failed")
    for ch in v:
        o = ord(ch)
        if o < 0x20 or o == 0x7f:
            raise Failure(f"联机配置 {what} 含不可用字符。", code="job_failed")
        if ascii_only and (o > 0x7e or o <= 0x20):
            raise Failure(f"联机配置 {what} 只能填可见 ASCII 字符。", code="job_failed")
    return v


def _mask_peer(peer):
    host, sep, port = str(peer).partition(":")
    parts = host.split(".")
    if len(parts) == 4:
        masked = ".".join(parts[:3] + ["*"])
    elif len(host) > 2:
        masked = host[:2] + "***"
    else:
        masked = "*"
    return masked + (sep + port if sep else "")


def _mask_name(name):
    s = str(name or "")
    return (s[:1] + "***") if s else ""


def _checked_rules(payload):
    try:
        return room_rules(payload)
    except CoopSaveError as exc:
        raise Failure(str(exc), code="job_failed") from None


def legacy_preview(c, gid, user):
    state = _load_state(c, gid)
    marked = ((state["users"].get(user) or {}).get("legacy") or {})
    if marked.get("handled") and marked.get("source") == LEGACY_SOURCE:
        return {"available": False, "handled": True}
    cfg = read_coop_ini(c.private / LEGACY_FILE)
    if not cfg.get("peer") and not cfg.get("name"):
        return {"available": False, "handled": False}
    return {"available": True, "handled": False,
            "peerMasked": _mask_peer(cfg["peer"]) if cfg.get("peer") else "",
            "nameMasked": _mask_name(cfg["name"])}


def status(c, gid, user, game=None):
    state = _load_state(c, gid)
    u = state["users"].get(user) or {}
    remembered = u.get("remember") if isinstance(u.get("remember"), dict) else {}
    intent = _read_json(_intent_path(c, gid))
    armed = bool(intent and intent.get("pluginID") == PLUGIN_ID and intent.get("enabled") is True and
                 intent.get("userId") == user and str(intent.get("gameId", "")).upper() == str(gid).upper())
    if armed and game is not None:
        armed = bool(intent.get("build") == game_build(game) and intent.get("requiredVersion") == game_version(game))
    peer = remembered.get("peer", "") if isinstance(remembered.get("peer"), str) else ""
    name = remembered.get("name", "") if isinstance(remembered.get("name"), str) else ""
    if armed:
        peer = peer or str(intent.get("peer") or "")
        name = name or str(intent.get("name") or "")
    role = u.get("role") if u.get("role") in ("host", "join") else ("join" if peer else "host")
    mac = mac_config(c, gid, user)
    if mac:
        peer = mac.get("peer") or peer
        name = mac.get("name") or name
    options = mac or (intent if armed else {})
    return {
        "remembered": bool(remembered.get("peer") or remembered.get("name")),
        "peer": peer,
        "name": name,
        "armed": armed,
        "armedMode": ("guest" if intent.get("peer") else "host") if armed else "",
        "role": mac.get("role", role),
        "configured": bool(mac),
        "enabled": mac.get("enabled", False),
        "hasCode": bool(mac.get("code")),
        "duel": options.get("duel") is True,
        "rules": RULE_DEFAULTS | _checked_rules(options),
        "legacy": legacy_preview(c, gid, user),
    }


def describe(c, game, platform=PLATFORM, user=None):
    if not supports(game):
        return None
    # 库记录里没有包版本时补读游戏文件夹的 game.json；仍读不到就按「待定」照常给配置，起局时再按 build 校验
    if not game_version(game) and c is not None:
        rec = dict(game)
        for k, v in (installed_version(c, game.get("id", "")) or {}).items():
            rec.setdefault(k, v)
        ok, reason = availability(rec, platform)
    else:
        ok, reason = availability(game, platform)
    if reason == "build_mismatch" and not game_version(game, c):
        ok, reason = True, ""
    user = user or current_user(c)
    missing_version = not game_version(game, c) if c is not None else not game_version(game)
    # Mac 上真能联机要宿主支持 SW129（runtime/src/s2a_coop_net.c，129 版）。版本不匹配时明说；读不到版本按「待定」照常给配置，起局再核
    disabled = ""
    if not ok and reason == "build_mismatch":
        disabled = "联机插件只支持《旷野之息》1.9.0；这款现在是 %s，先把游戏更新到 1.9.0 再配置。" % (game_version(game, c) if c is not None else game_version(game))  # 非玩家句
    elif not ok and reason == "platform":
        disabled = "这台设备不能联机（Mac 与鸿蒙端支持）。"
    return {
        "pluginID": PLUGIN_ID,
        "programId": PROGRAM_ID,
        "nameKey": NAME_KEY,
        "version": PLUGIN_VERSION,
        "platform": platform,
        "actions": list(ACTIONS) if ok else [],
        "configVersion": CONFIG_VERSION,
        "apply": APPLY,
        "available": ok,
        "reason": reason,
        "disabledText": disabled,
        "buildUnknown": missing_version,
        "remote": platform in PLATFORMS,
        "build": {"required": REQUIRED_VERSION, "actual": game_version(game, c) if c is not None else game_version(game),
                  "match": reason != "build_mismatch"},
        "config": status(c, game["id"], user, game if ok else None),
    }


def plugins_for(c, game, platform=PLATFORM):
    d = describe(c, game, platform)
    return [d] if d else []


def remember(c, gid, user, remember, peer="", name="", role=None):
    state = _load_state(c, gid)
    u = state["users"].setdefault(user, {})
    if role in ("host", "join"):
        u["role"] = role
    if remember:
        p = _clean_text(peer, "对端地址", 128, ascii_only=True)
        n = _clean_text(name, "昵称", 32)
        u["remember"] = {"peer": p, "name": n}
    else:
        u.pop("remember", None)
    _write_private(_state_path(c, gid, create=True), state)
    return status(c, gid, user)


def arm(c, game, user, enabled, peer="", code="", name="", duel=False, role=None, rules=None):
    ok, reason = availability(game)
    if not supports(game):
        raise Failure("这款游戏没有合作联机插件。", code="job_failed")
    if not enabled:
        try:
            _intent_path(c, game["id"], create=False).unlink(missing_ok=True)
        except OSError:
            pass
        return status(c, game["id"], user, game)
    if not ok:
        raise Failure("联机插件与这款游戏的版本不匹配，请先匹配版本再预约下次启动。" if reason == "build_mismatch"
                      else "联机插件在这台设备上不可用。", code="job_failed")
    if not isinstance(duel, bool):
        raise Failure("决斗开关格式不对。", code="job_failed")
    options = _checked_rules({"rules": rules} if rules is not None else {})
    p = _clean_text(peer, "对端地址", 128, ascii_only=True)
    n = _clean_text(name, "昵称", 32)
    cd = _clean_text(code, "房间码", 64, ascii_only=True)
    if not cd:
        raise Failure("房间码不能为空。", code="job_failed")
    if role not in (None, "host", "join"):
        raise Failure("联机角色不认（只能是创建房间或加入房间）。", code="job_failed")
    if role is None:
        saved = (_load_state(c, game["id"])["users"].get(user) or {}).get("role")
        role = saved if saved in ("host", "join") else ("join" if p else "host")
    if role == "host":
        p = ""   # 创建房间：由本机开房，不需要对端地址（填了也不带）
    st = _load_state(c, gid := game["id"])
    st["users"].setdefault(user, {})["role"] = role
    _write_private(_state_path(c, gid, create=True), st)
    intent = {
        "schema": 1,
        "pluginID": PLUGIN_ID,
        "programId": PROGRAM_ID,
        "gameId": str(game["id"]).upper(),
        "userId": user,
        "build": game_build(game),
        "requiredVersion": game_version(game),
        "launchToken": secrets.token_hex(8),
        "enabled": True,
        "peer": p,
        "code": cd,
        "name": n,
        "duel": duel,
        "rules": options if role == "host" else {},
    }
    _write_private(_intent_path(c, game["id"], create=True), intent)
    return status(c, game["id"], user, game)


def _mac_users(c, gid):
    """旧文件只存一位用户。首次编辑后按用户分开，另一玩家保存或关闭不清掉原来的房规和房间码。"""
    data = _read_json(layout.path(c, gid, MAC_CONFIG_FILE, create=False))
    if data and data.get("schema") == 1 and isinstance(data.get("userId"), str):
        return {data["userId"]: {k: v for k, v in data.items() if k not in ("schema", "userId")}}
    if data and data.get("schema") == 2 and isinstance(data.get("users"), dict):
        return data["users"]
    return {}


def mac_config(c, gid, user):
    """只供本地起局读取，不能将含房间码的原始配置返回界面。"""
    data = _mac_users(c, gid).get(user)
    if not isinstance(data, dict):
        return {}
    out = {"enabled": data.get("enabled", True) is True,
           "duel": data.get("duel") is True, "rules": RULE_DEFAULTS | _checked_rules(data),
           "role": data.get("role") if data.get("role") in ("host", "join") else "join",
           "mode": "host" if data.get("role") == "host" else "guest",
           "peer": str(data.get("peer") or ""), "code": str(data.get("code") or ""), "name": str(data.get("name") or "")}
    return out


def configure(c, game, user, payload):
    """常驻保存联机配置。空房间码沿用同用户已保存的值，禁用时无需先补齐地址和房间码。"""
    gid = game["id"]
    if not isinstance(payload, dict):
        raise Failure("联机设置格式不对。", code="job_failed")
    if set(payload) - {"role", "peer", "code", "name", "enabled", "rules", "duel"} - RULE_DEFAULTS.keys():
        raise Failure("联机设置项不认。", code="job_failed")
    users = _mac_users(c, gid)
    previous = users.get(user) if isinstance(users.get(user), dict) else {}
    enabled = payload.get("enabled", True)
    duel = payload.get("duel", previous.get("duel", False))
    if not isinstance(enabled, bool) or not isinstance(duel, bool):
        raise Failure("联机或决斗开关格式不对。", code="job_failed")
    rules = RULE_DEFAULTS | _checked_rules(previous) | _checked_rules(payload)
    role = payload.get("role", previous.get("role", "join"))
    if role not in ("host", "join"):
        raise Failure("联机角色不认（只能是创建房间或加入房间）。", code="job_failed")
    peer = _clean_text(payload.get("peer", previous.get("peer", "")), "房主地址", 128, ascii_only=True)
    name = _clean_text(payload.get("name", previous.get("name", "")), "昵称", 32)
    code = _clean_text(payload.get("code", ""), "房间码", 64, ascii_only=True) or previous.get("code", "")
    if enabled and not code:
        raise Failure("房间码不能为空。", code="job_failed")
    if enabled and role == "join" and not peer:
        raise Failure("加入房间要填房主地址。", code="job_failed")
    path = layout.path(c, gid, MAC_CONFIG_FILE, create=True)
    users[user] = {"role": role, "peer": "" if role == "host" else peer, "code": code, "name": name,
                   "enabled": enabled, "duel": duel, "rules": rules}
    _write_private(path, {"schema": 2, "users": users})
    # 常驻配置保存成功后，只撤销这位玩家旧的一次性预约。
    pending = _intent_path(c, gid, create=False)
    if (_read_json(pending) or {}).get("userId") == user:
        pending.unlink(missing_ok=True)
    st = _load_state(c, gid)
    st["users"].setdefault(user, {})["role"] = role
    _write_private(_state_path(c, gid, create=True), st)
    return status(c, gid, user, game)



def migrate_legacy(c, gid, user, decision):
    if decision not in ("import", "skip"):
        raise Failure("旧联机配置处理方式不对。", code="job_failed")
    state = _load_state(c, gid)
    u = state["users"].setdefault(user, {})
    if decision == "import":
        cfg = read_coop_ini(c.private / LEGACY_FILE)
        p = _clean_text(cfg.get("peer", ""), "对端地址", 128, ascii_only=True)
        n = _clean_text(cfg.get("name", ""), "昵称", 32)
        if p or n:
            u["remember"] = {"peer": p, "name": n}
    u["legacy"] = {"handled": True, "decision": decision, "source": LEGACY_SOURCE}
    _write_private(_state_path(c, gid, create=True), state)
    return status(c, gid, user)


def handle_save(c, game, payload, user=None):
    """处理启动设置请求里的 coop 段：{remember?, peer?, name?, arm?, code?, migrate?}。房间码不写状态文件。"""
    if not supports(game):
        raise Failure("这款游戏没有合作联机插件。", code="job_failed")
    if not isinstance(payload, dict):
        raise Failure("联机设置格式不对。", code="job_failed")
    allowed = {"remember", "peer", "name", "arm", "code", "migrate", "duel", "role", "rules"} | RULE_DEFAULTS.keys()
    if set(payload) - allowed:
        raise Failure("联机设置项不认。", code="job_failed")
    rules = _checked_rules(payload)
    user = user or current_user(c)
    gid = game["id"]
    st = status(c, gid, user, game)
    if "remember" in payload:
        if not isinstance(payload["remember"], bool):
            raise Failure("联机设置格式不对。", code="job_failed")
        peer = payload.get("peer", st["peer"] if st["remembered"] else "")
        name = payload.get("name", st["name"] if st["remembered"] else "")
        st = remember(c, gid, user, payload["remember"], peer, name, payload.get("role"))
    if "migrate" in payload:
        st = migrate_legacy(c, gid, user, payload["migrate"])
    used = "remember" in payload
    if "arm" in payload:
        if not isinstance(payload["arm"], bool):
            raise Failure("联机设置格式不对。", code="job_failed")
        if payload["arm"]:
            peer = payload["peer"] if "peer" in payload else st["peer"]
            name = payload["name"] if "name" in payload else st["name"]
            st = arm(c, game, user, True, peer, payload.get("code", ""), name, payload.get("duel", False),
                     payload.get("role"), rules)
        else:
            st = arm(c, game, user, False)
    elif any(k in payload for k in ("peer", "name", "role")):
        if not used:
            raise Failure("联机设置缺少启动操作。", code="job_failed")
    elif "code" in payload or "duel" in payload or rules:
        raise Failure("联机设置缺少启动操作。", code="job_failed")
    return st


def intent_matches(intent, game, user):
    if not isinstance(intent, dict):
        return False
    return (intent.get("pluginID") == PLUGIN_ID and intent.get("enabled") is True and
            str(intent.get("gameId", "")).upper() == str(game.get("id", "")).upper() and
            intent.get("userId") == user and intent.get("build") == game_build(game) and
            intent.get("requiredVersion") == game_version(game) and bool(intent.get("code")))


COOP_PATCH = "coop.pchtxt"


def entrance_patch(c, game):
    """→ 入口补丁（VFR→跳板）在补丁列表里的编号（cpatch.tsv 第 1 列）与随包文件名；没进包返回 None。
    按内容哈希算编号（同 pack/cpatch.py：<类>:<sha256 前 16 位>），类看 INDEX 目录：coop-patches 下按 other。"""
    import hashlib
    from pathlib import Path
    root = getattr(c, "engine", None)
    if not root:
        return None
    src = Path(root) / "launchers/shared/coop-patches/full/botw" / COOP_PATCH
    try:
        data = src.read_bytes()
    except OSError:
        return None
    return {"id": "other:" + hashlib.sha256(data).hexdigest()[:16], "name": COOP_PATCH,
            "gameId": str(game.get("id", "")).upper()}


def session_config(c, game, user, *, consume_intent=True):
    """起局要用的联机配置：常驻配置（coop-mac.json）优先；没有才取一次性预约（consume）。都没有返回 None。
    常驻配置不消费：之后每次起局都按它联机，直到玩家在启动设置里改或关掉。"""
    # 不按「版本是否匹配」挡：玩家已经存下的常驻配置就照它起局（起局后再按构建核；真不匹配时对端也不会握手）
    if supports(game):
        m = mac_config(c, game["id"], user)
        if m and m.get("enabled", True):
            # 访客保留自己的开房偏好但不写进本局，否则 world/pvp 会在收到房主声明前关闭本机处理。
            return {"enabled": True, "peer": "" if m["role"] == "host" else m["peer"], "code": m["code"], "name": m["name"],
                    "mode": m["mode"], "duel": m["duel"], "rules": m["rules"] if m["role"] == "host" else {}, "token": "mac"}
    return _intent_config(c, game, user, remove=consume_intent)


def consume(c, game, user, *, expected_token=None):
    """准备存档期间玩家可能改约，只有同一份预约能被本次启动消费。"""
    return _intent_config(c, game, user, remove=True, expected_token=expected_token)


def _intent_config(c, game, user, *, remove, expected_token=None):
    if not availability(game)[0]:
        return None
    path = _intent_path(c, game["id"], create=False)
    intent = _read_json(path)
    if not intent_matches(intent, game, user):
        return None
    if expected_token is not None and intent.get("launchToken") != expected_token:
        return None
    rules = _checked_rules(intent)
    if remove:
        try:
            path.unlink()
        except OSError:
            return None
    peer = str(intent.get("peer") or "")
    return {"enabled": True, "peer": peer, "code": str(intent.get("code") or ""),
            "name": str(intent.get("name") or ""), "mode": "guest" if peer else "host",
            "duel": intent.get("duel") is True, "rules": {} if peer else rules, "token": str(intent.get("launchToken") or "")}
