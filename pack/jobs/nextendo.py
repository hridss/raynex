"""Nextendo 在线联机（Mac 启动器）：登录 / 退出 / 开关 / 状态。

与安卓 AndroidNextendoSettings 同一套：OAuth 2.0 PKCE 公开客户端（无 secret）+ 127.0.0.1 回环回调，
令牌写进 <privateRoot>/nextendo.json（与 services/S2A.Services/Online/NextendoConfig.cs 同一份字段与 camelCase）；
起局时 build.runtime_env 把 NEXTENDO_CONFIG 指到这份文件，服务层负责游戏内刷新令牌与心跳。
启动器设置页经作业操作 nextendoStatus / nextendoSignIn / nextendoSignOut / nextendoSetEnabled 调用。

登录会阻塞到浏览器回调（最长 300 秒）；一次只服务一个作业。运行中的游戏不会热加载新账号，退出重开生效。
"""
from __future__ import annotations

import base64
import contextlib
import functools
import hashlib
import http.server
import json
import os
import secrets
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request
import webbrowser
from datetime import datetime, timedelta, timezone

from core import Failure, make_dirs

CLIENT_ID = "nxc_j007IruuShJL"
API_BASE = "https://nextendo.network"
SERVER_HOST = "nex.nextendo.network"
NAT_HOST = "nat.nextendo.network"
SCOPE = "game.matchmaking identity"
CALLBACK_TIMEOUT_S = 300
CALLBACK_ZH = "已收到授权，请回到 Raynex 查看登录结果。"
CALLBACK_EN = "Authorization received. Return to Raynex to check sign-in."
NOT_DONE_ZH = "登录没有完成，请回到 Raynex 重试。"
NOT_DONE_EN = "Sign-in did not finish. Return to Raynex and try again."

DEFAULTS = {
    "enabled": False,
    "clientId": CLIENT_ID,
    "apiBase": API_BASE,
    "serverHost": SERVER_HOST,
    "natHost": NAT_HOST,
    "accessToken": "",
    "refreshToken": "",
    "accessExpiry": "",
    "nexToken": "",
    "nexExpiry": "",
    "pid": 0,
    "username": "",
    "friendCode": "",
    "baasUserId": "",
    "onlineBlocked": False,
    "generation": 0,
}


def path(c):
    return c.private / "nextendo.json"


class _InvalidSettings(Exception):
    pass


def load(c):
    try:
        saved = json.loads(path(c).read_text(encoding="utf-8"))
    except FileNotFoundError:
        return dict(DEFAULTS)
    except ValueError as error:
        raise _InvalidSettings from error

    # 只有首次使用才从缺省值开始。读盘失败时不能以空账号覆盖旧会话。
    if not isinstance(saved, dict):
        raise _InvalidSettings
    state = {**DEFAULTS, **saved}
    for key in ("generation", "pid"):
        value = state[key]
        if isinstance(value, str) and len(value) <= 20 and value.isascii() and value.isdecimal():
            value = int(value)
        if type(value) is not int or not 0 <= value < (1 << (64 if key == "pid" else 63)):
            raise _InvalidSettings
        state[key] = value
    return state


def _settings_job(action):
    @functools.wraps(action)
    def run(c):
        try:
            return action(c)
        except _InvalidSettings:
            return _failure("无法读取 Nextendo 账号配置，请检查或恢复 nextendo.json 后重试。")
        except OSError:
            return _failure("无法读写 Nextendo 账号配置，请检查可用空间和目录权限后重试。")

    return run


@contextlib.contextmanager
def _transaction(c):
    file = path(c)
    make_dirs(file.parent, mode=0o700)
    with open(str(file) + ".lock", "a+b") as lock:
        if os.name == "nt":
            import msvcrt
            lock.seek(0)
            msvcrt.locking(lock.fileno(), msvcrt.LK_LOCK, 1)
        else:
            import fcntl
            fcntl.lockf(lock, fcntl.LOCK_EX, 1)
        yield load(c)


def write(c, state):
    file = path(c)
    make_dirs(file.parent, mode=0o700)
    # 令牌在原子替换之前也只允许属主读写。
    fd, tmp = tempfile.mkstemp(dir=file.parent, prefix="nextendo-", suffix=".tmp")
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as output:
            json.dump(state, output, ensure_ascii=False)
            output.flush()
            os.fsync(output.fileno())
        os.replace(tmp, file)
    finally:
        with contextlib.suppress(FileNotFoundError):
            os.unlink(tmp)
    return file


def linked(state):
    return int(state.get("pid") or 0) != 0 and bool(state.get("nexToken"))


def _status(state):
    return {
        "ok": True,
        "enabled": bool(state.get("enabled")),
        "linked": linked(state),
        **({"generation": state["generation"]} if linked(state) else {}),
        "username": state.get("username") or "",
        "friendCode": state.get("friendCode") or "",
    }


def _failure(message):
    return {"ok": False, "error": message}


def _http(url, *, bearer=None, client_id=None, form=None, timeout=15):
    data = urllib.parse.urlencode(form).encode("utf-8") if form is not None else None
    request = urllib.request.Request(url, data=data)
    if bearer:
        request.add_header("Authorization", "Bearer " + bearer)
    if client_id:
        request.add_header("X-Nextendo-Client-Id", client_id)
    if form is not None:
        request.add_header("Content-Type", "application/x-www-form-urlencoded")
    try:
        with urllib.request.urlopen(request, timeout=timeout) as answer:
            body = answer.read().decode("utf-8", "replace")
    except urllib.error.HTTPError as error:
        # 作业结果会存进本地历史，服务端响应正文可能带有账号信息。
        error.close()
        raise OSError(f"登录服务返回 HTTP {error.code}，请稍后重试。") from error
    except (urllib.error.URLError, TimeoutError) as error:
        raise OSError(str(getattr(error, "reason", error))) from error
    try:
        return json.loads(body)
    except ValueError as error:
        raise OSError("invalid JSON answer") from error


def _b64(data):
    return base64.urlsafe_b64encode(data).decode("ascii").rstrip("=")


def _verifier():
    return _b64(secrets.token_bytes(48))


def _challenge(verifier):
    return _b64(hashlib.sha256(verifier.encode("ascii")).digest())


def _authorize_url(client_id, redirect, challenge, state):
    query = urllib.parse.urlencode({
        "response_type": "code",
        "client_id": client_id,
        "redirect_uri": redirect,
        "scope": SCOPE,
        "state": state,
        "code_challenge": challenge,
        "code_challenge_method": "S256",
    })
    return API_BASE + "/api/oauth/authorize?" + query


def _expiry(seconds):
    return (datetime.now(timezone.utc) + timedelta(seconds=int(seconds or 0))).strftime("%Y-%m-%dT%H:%M:%SZ")


class _Callback(http.server.BaseHTTPRequestHandler):
    result = None

    def do_GET(self):   # noqa: N802（BaseHTTPRequestHandler 的约定名）
        url = urllib.parse.urlparse(self.path)
        if url.path != "/callback":
            self.send_error(404)
            return
        query = urllib.parse.parse_qs(url.query)
        self.server.result = {key: values[0] for key, values in query.items() if values}
        ok = (bool(self.server.result.get("code")) and not self.server.result.get("error")
              and self.server.result.get("state") == self.server.expected_state)
        sentence = f"<p>{CALLBACK_ZH}<br>{CALLBACK_EN}</p>" if ok else f"<p>{NOT_DONE_ZH}<br>{NOT_DONE_EN}</p>"
        body = f"<!doctype html><meta charset=utf-8><title>Nextendo</title>{sentence}".encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):   # 作业日志不收浏览器请求行
        pass


def _wait_callback(server, expected_state):
    """等一次回环回调（最长 CALLBACK_TIMEOUT_S）；校验 state，返回授权码。"""
    server.expected_state = expected_state
    server.timeout = CALLBACK_TIMEOUT_S
    server.result = None
    deadline = time.monotonic() + CALLBACK_TIMEOUT_S
    while time.monotonic() < deadline and server.result is None:
        server.timeout = max(1, deadline - time.monotonic())
        server.handle_request()
    result = server.result
    if not result:
        raise OSError("登录没有完成（等浏览器回调超时）。")
    if result.get("error"):
        raise OSError("登录请求未获授权，请重试。")
    if result.get("state") != expected_state:
        raise OSError("登录回调和本次请求对不上，请重试。")
    if not result.get("code"):
        raise OSError("登录没有完成（没有收到授权码）。")
    return result["code"]


@_settings_job
def status(c):
    return _status(load(c))


@_settings_job
def set_enabled(c):
    enabled = c.r.get("enabled")
    if not isinstance(enabled, bool):
        raise Failure("nextendoSetEnabled 需要布尔值 enabled。", code="nextendo_bad_request")   # 非玩家句
    with _transaction(c) as state:
        state["enabled"] = enabled
        write(c, state)
        return _status(state)


@_settings_job
def sign_in(c):
    state = load(c)
    original_pid = state["pid"]
    if linked(state):
        return _failure("已有登录账号，请先退出再切换账号。")
    verifier, expected = _verifier(), _b64(secrets.token_bytes(24))
    challenge, redirect = _challenge(verifier), None
    try:
        server = http.server.HTTPServer(("127.0.0.1", 0), _Callback)
    except OSError:
        return _failure("无法接收浏览器的登录回调，请重试。")
    try:
        redirect = f"http://127.0.0.1:{server.server_port}/callback"
        url = _authorize_url(state.get("clientId") or CLIENT_ID, redirect, challenge, expected)
        try:
            opened = webbrowser.open(url)
        except webbrowser.Error as error:
            return _failure(f"打不开浏览器：{error}")
        if opened is False:
            return _failure("打不开浏览器，请检查默认浏览器设置。")
        try:
            code = _wait_callback(server, expected)
            tokens = _http(API_BASE + "/api/oauth/token", client_id=state.get("clientId") or CLIENT_ID, form={
                "grant_type": "authorization_code",
                "code": code,
                "redirect_uri": redirect,
                "client_id": state.get("clientId") or CLIENT_ID,
                "code_verifier": verifier,
            })
            access, refresh = tokens.get("access_token") or "", tokens.get("refresh_token") or ""
            if not access or not refresh:
                return _failure("登录服务没有返回令牌，请稍后重试。")
            state["accessToken"], state["refreshToken"] = access, refresh
            state["accessExpiry"] = _expiry(tokens.get("expires_in") or 3600)

            nex = _http(API_BASE + "/api/nex-token", bearer=access, client_id=state.get("clientId") or CLIENT_ID)
            nex_token = nex.get("nex_token") or ""
            if not nex_token:
                return _failure("登录服务没有返回游戏令牌，请稍后重试。")
            state["nexToken"], state["pid"] = nex_token, int(nex.get("pid") or 0)
            state["username"] = nex.get("username") or state.get("username") or ""
            state["friendCode"] = nex.get("friend_code") or state.get("friendCode") or ""
            state["nexExpiry"] = _expiry(nex.get("expires_in") or 86400)

            me = _http(API_BASE + "/api/me", bearer=access)
            account = me.get("account") if isinstance(me.get("account"), dict) else {}
            state["username"] = account.get("username") or state["username"]
            state["friendCode"] = account.get("friend_code") or state["friendCode"]
            state["baasUserId"] = account.get("nsa") or me.get("nsa") or state.get("baasUserId") or ""
            if not state["pid"]:
                state["pid"] = int(account.get("pid") or 0)
        except OSError as error:
            return _failure(str(error))
        except (ValueError, TypeError, OverflowError, AttributeError):
            return _failure("无法读取登录服务的回复，请稍后重试。")
    finally:
        server.server_close()

    if not 0 < state["pid"] < (1 << 64):
        return _failure("登录服务没有返回账号，请重试。")
    with _transaction(c) as latest:
        if latest["generation"] != state["generation"] or latest["pid"] != original_pid or linked(latest):
            return _failure("账号已更改，请重新打开设置。")
        if latest["enabled"] == state["enabled"]:
            latest["enabled"] = True
        for key in _SESSION_KEYS:
            latest[key] = state[key]
        latest["pid"] = state["pid"]
        latest["onlineBlocked"] = False
        latest["generation"] += 1
        write(c, latest)
        return _status(latest)


_SESSION_KEYS = ("accessToken", "refreshToken", "accessExpiry", "nexToken", "nexExpiry", "username", "friendCode", "baasUserId")


@_settings_job
def sign_out(c):
    with _transaction(c) as state:
        if c.r.get("generation", state["generation"]) != state["generation"]:
            return _failure("账号已更改，请重新打开设置。")
        refresh = state.get("refreshToken") or ""
        for key in _SESSION_KEYS:
            state[key] = ""
        state["pid"] = 0
        state["onlineBlocked"] = False
        state["generation"] += 1
        write(c, state)
    if refresh:
        try:
            _http(API_BASE + "/api/oauth/revoke", client_id=state.get("clientId") or CLIENT_ID, form={"token": refresh})
        except OSError:
            pass   # 服务端撤回失败不挡住本地退出
    return status(c)
