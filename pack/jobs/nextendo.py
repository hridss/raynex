"""Nextendo 在线联机（Mac 启动器）：登录 / 退出 / 开关 / 状态。

与安卓 AndroidNextendoSettings 同一套：OAuth 2.0 PKCE 公开客户端（无 secret）+ 127.0.0.1 回环回调，
令牌写进 <privateRoot>/nextendo.json（与 services/S2A.Services/Online/NextendoConfig.cs 同一份字段与 camelCase）；
起局时 build.runtime_env 把 NEXTENDO_CONFIG 指到这份文件，服务层负责游戏内刷新令牌与心跳。
启动器设置页经作业操作 nextendoStatus / nextendoSignIn / nextendoSignOut / nextendoSetEnabled 调用。

登录会阻塞到浏览器回调（最长 300 秒）；一次只服务一个作业。运行中的游戏不会热加载新账号，退出重开生效。
"""
from __future__ import annotations

import base64
import hashlib
import http.server
import json
import os
import secrets
import time
import urllib.error
import urllib.parse
import urllib.request
import webbrowser
from datetime import datetime, timedelta, timezone

from core import Failure, atomic

CLIENT_ID = "nxc_j007IruuShJL"
API_BASE = "https://nextendo.network"
SERVER_HOST = "nex.nextendo.network"
NAT_HOST = "nat.nextendo.network"
SCOPE = "game.matchmaking identity"
CALLBACK_TIMEOUT_S = 300
SIGNED_IN_ZH = "登录成功，可以回到 Raynex 了。"
SIGNED_IN_EN = "Signed in. You can return to Raynex."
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


def load(c):
    state = dict(DEFAULTS)
    file = path(c)
    if file.is_file():
        try:
            saved = json.loads(file.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            saved = {}
        if isinstance(saved, dict):   # 保留玩家手改过的字段（未知键也原样留着）
            state.update(saved)
    return state


def write(c, state):
    file = path(c)
    atomic(file, state)
    try:
        os.chmod(file, 0o600)   # 令牌只归本用户
    except OSError:
        pass
    return file


def linked(state):
    return int(state.get("pid") or 0) != 0 and bool(state.get("nexToken"))


def _status(state):
    return {
        "ok": True,
        "enabled": bool(state.get("enabled")),
        "linked": linked(state),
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
        detail = error.read().decode("utf-8", "replace")
        raise OSError(f"HTTP {error.code}" + (": " + detail if detail else "")) from error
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
        query = urllib.parse.parse_qs(urllib.parse.urlparse(self.path).query)
        self.server.result = {key: values[0] for key, values in query.items() if values}
        ok = bool(self.server.result.get("code")) and not self.server.result.get("error")
        sentence = f"<p>{SIGNED_IN_ZH}<br>{SIGNED_IN_EN}</p>" if ok else f"<p>{NOT_DONE_ZH}<br>{NOT_DONE_EN}</p>"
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
        raise OSError(f"登录被拒绝：{result['error']}")
    if result.get("state") != expected_state:
        raise OSError("登录回调和本次请求对不上，请重试。")
    if not result.get("code"):
        raise OSError("登录没有完成（没有收到授权码）。")
    return result["code"]


def status(c):
    return _status(load(c))


def set_enabled(c):
    enabled = c.r.get("enabled")
    if not isinstance(enabled, bool):
        raise Failure("nextendoSetEnabled 需要布尔值 enabled。", code="nextendo_bad_request")   # 非玩家句
    state = load(c)
    state["enabled"] = enabled
    write(c, state)
    return _status(state)


def sign_in(c):
    state = load(c)
    verifier, expected = _verifier(), _b64(secrets.token_bytes(24))
    challenge, redirect = _challenge(verifier), None
    server = http.server.HTTPServer(("127.0.0.1", 0), _Callback)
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
    finally:
        server.server_close()

    state["enabled"] = True
    state["generation"] = int(state.get("generation") or 0) + 1
    write(c, state)
    return _status(state)


def sign_out(c):
    state = load(c)
    refresh = state.get("refreshToken") or ""
    if refresh:
        try:
            _http(API_BASE + "/api/oauth/revoke", client_id=state.get("clientId") or CLIENT_ID, form={"token": refresh})
        except OSError:
            pass   # 服务端撤回失败不挡住本地退出：令牌照清
    for key in ("accessToken", "refreshToken", "accessExpiry", "nexToken", "nexExpiry", "username", "friendCode", "baasUserId"):
        state[key] = ""
    state["pid"] = 0
    state["onlineBlocked"] = False
    state["generation"] = int(state.get("generation") or 0) + 1
    write(c, state)
    return _status(state)
