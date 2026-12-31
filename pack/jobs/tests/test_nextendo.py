"""Nextendo（pack/jobs/nextendo.py）：PKCE 登录 / 回环回调 / 状态 / 退出，不连真服务。

期望值按协议手写：回环回调校验 state；令牌请求带 form 与 client id 头；退出撤回 refresh token；
nextendo.json 与安卓 / C# 同一份 camelCase 字段，未知字段原样保留，权限 0600（非 Windows）。
"""
import json
import os
import shutil
import sys
import tempfile
import threading
import time
import unittest
from unittest import mock
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import nextendo  # noqa: E402
from core import Failure  # noqa: E402

CODE = "test-code"
ACCESS = "access-token"
REFRESH = "refresh-token"


class Api(BaseHTTPRequestHandler):
    seen = []
    token_ok = True

    def _json(self, code, payload):
        body = json.dumps(payload).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):   # noqa: N802
        length = int(self.headers.get("Content-Length") or 0)
        form = urllib.parse.parse_qs(self.rfile.read(length).decode())
        Api.seen.append((self.path, dict(self.headers), {k: v[0] for k, v in form.items()}))
        if self.path == "/api/oauth/token":
            self._json(200, {"access_token": ACCESS, "refresh_token": REFRESH, "expires_in": 3600})
        elif self.path == "/api/oauth/revoke":
            self._json(200, {})
        else:
            self._json(404, {})

    def do_GET(self):   # noqa: N802
        Api.seen.append((self.path, dict(self.headers), None))
        if self.path == "/api/nex-token":
            self._json(200, {"nex_token": "nex-token", "pid": 4242, "username": "player", "friend_code": "SW-1234-5678", "expires_in": 86400})
        elif self.path == "/api/me":
            self._json(200, {"account": {"username": "player2", "friend_code": "SW-9999-0000", "nsa": "nsa-1", "pid": 4242}})
        else:
            self._json(404, {})

    def log_message(self, *args):
        pass


class NextendoTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.api = HTTPServer(("127.0.0.1", 0), Api)
        cls.api_url = f"http://127.0.0.1:{cls.api.server_port}"
        threading.Thread(target=cls.api.serve_forever, daemon=True).start()
        cls.saved = nextendo.API_BASE
        nextendo.API_BASE = cls.api_url   # 授权 / 令牌 / nex-token / me / revoke 全走本地假服务

    @classmethod
    def tearDownClass(cls):
        nextendo.API_BASE = cls.saved
        cls.api.shutdown()

    def setUp(self):
        Api.seen.clear()
        self.t = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.t, True)
        self.c = SimpleNamespace(private=self.t, r={})
        self.saved_open = nextendo.webbrowser.open
        self.addCleanup(setattr, nextendo.webbrowser, "open", self.saved_open)

    def browser(self, query):
        """假浏览器：解析授权 URL 的回环地址，按 query 回调一次（code / state 可替换）。"""
        seen = {}

        def open_(url):
            target = urllib.parse.urlparse(url)
            params = urllib.parse.parse_qs(target.query)
            seen["url"] = url
            seen["params"] = params
            redirect = params["redirect_uri"][0]
            suffix = "?code=%s&state=%s" % (query.get("code", CODE), query.get("state", params["state"][0]))
            def callback():
                with urllib.request.urlopen(redirect + suffix, timeout=5) as reply:
                    seen["page"] = reply.read().decode("utf-8")
            seen["thread"] = threading.Thread(target=callback, daemon=True)
            seen["thread"].start()
            return True

        nextendo.webbrowser.open = open_
        return seen

    def config(self):
        return json.loads((self.t / "nextendo.json").read_text(encoding="utf-8"))

    def test_sign_in_writes_shared_schema(self):
        (self.t / "nextendo.json").write_text(json.dumps({"generation": 7, "custom": "kept"}), encoding="utf-8")
        seen = self.browser({})
        result = nextendo.sign_in(self.c)
        self.assertTrue(result["ok"] and result["linked"], result)
        self.assertEqual(result["friendCode"], "SW-9999-0000")   # /api/me 的账号信息覆盖 nex-token 的
        state = self.config()
        self.assertEqual((state["accessToken"], state["refreshToken"], state["nexToken"], state["pid"]), (ACCESS, REFRESH, "nex-token", 4242))
        self.assertEqual((state["username"], state["friendCode"], state["baasUserId"], state["enabled"]), ("player2", "SW-9999-0000", "nsa-1", True))
        self.assertEqual((state["generation"], state["custom"]), (8, "kept"))   # 序号 +1，未知字段原样保留
        self.assertTrue(state["accessExpiry"].endswith("Z") and state["nexExpiry"].endswith("Z"))
        if os.name != "nt":
            self.assertEqual((self.t / "nextendo.json").stat().st_mode & 0o777, 0o600)
        # 授权地址与令牌请求：PKCE S256、state、回环 redirect、client id 头
        params = seen["params"]
        self.assertEqual((params["response_type"][0], params["code_challenge_method"][0], params["client_id"][0]), ("code", "S256", nextendo.CLIENT_ID))
        token = [entry for entry in Api.seen if entry[0] == "/api/oauth/token"][0]
        self.assertEqual(token[2]["grant_type"], "authorization_code")
        self.assertEqual(token[2]["code"], CODE)
        self.assertEqual(token[1].get("X-Nextendo-Client-Id"), nextendo.CLIENT_ID)
        nex = [entry for entry in Api.seen if entry[0] == "/api/nex-token"][0]
        self.assertEqual(nex[1].get("Authorization"), "Bearer " + ACCESS)

    def test_state_mismatch_is_refused(self):
        self.browser({"state": "not-the-state"})
        result = nextendo.sign_in(self.c)
        self.assertFalse(result["ok"])
        self.assertIn("对不上", result["error"])
        self.assertFalse((self.t / "nextendo.json").exists())

    def test_token_answer_without_refresh_is_refused(self):
        self.browser({})
        original = Api.do_POST
        try:
            def only_access(handler):
                length = int(handler.headers.get("Content-Length") or 0)
                handler.rfile.read(length)
                handler._json(200, {"access_token": ACCESS})
            Api.do_POST = only_access
            result = nextendo.sign_in(self.c)
        finally:
            Api.do_POST = original
        self.assertFalse(result["ok"])
        self.assertIn("令牌", result["error"])
        self.assertFalse((self.t / "nextendo.json").exists())

    def test_browser_acknowledges_callback_only(self):
        seen = self.browser({})
        self.assertTrue(nextendo.sign_in(self.c)["ok"])
        seen["thread"].join(3)
        self.assertIn("已收到授权", seen["page"])
        self.assertNotIn("Signed in.", seen["page"])

    def test_account_replaced_while_browser_was_open(self):
        self.browser({})
        open_browser = nextendo.webbrowser.open
        def replace(url):
            nextendo.write(self.c, dict(nextendo.DEFAULTS, pid=77, generation=2, nexToken="replacement"))
            return open_browser(url)
        nextendo.webbrowser.open = replace
        self.assertFalse(nextendo.sign_in(self.c)["ok"])
        self.assertEqual(self.config()["pid"], 77)

    def test_disable_during_login_survives(self):
        nextendo.write(self.c, dict(nextendo.DEFAULTS, enabled=True))
        self.browser({})
        open_browser = nextendo.webbrowser.open
        def disable(url):
            nextendo.write(self.c, dict(nextendo.DEFAULTS, enabled=False, custom="kept"))
            return open_browser(url)
        nextendo.webbrowser.open = disable
        result = nextendo.sign_in(self.c)
        self.assertTrue(result["ok"] and result["linked"])
        self.assertFalse(result["enabled"])
        self.assertEqual(self.config()["custom"], "kept")

    def test_invalid_settings_are_never_replaced_by_defaults(self):
        file = nextendo.path(self.c)
        self.c.r = {"enabled": True}
        for damaged in ("{", "[]", '{"generation":"invalid"}'):
            file.write_text(damaged, encoding="utf-8")
            for action in (nextendo.status, nextendo.set_enabled, nextendo.sign_out):
                with self.subTest(damaged=damaged, action=action.__name__):
                    self.assertFalse(action(self.c)["ok"])
                    self.assertEqual(file.read_text(encoding="utf-8"), damaged)

    def test_failed_replace_leaves_account_and_no_pending_file(self):
        nextendo.write(self.c, dict(nextendo.DEFAULTS, generation=4, pid=42, nexToken="synthetic"))
        self.c.r = {"generation": 4}
        with mock.patch.object(nextendo.os, "replace", side_effect=OSError("disk full")):
            self.assertFalse(nextendo.sign_out(self.c)["ok"])
        self.assertEqual(self.config()["pid"], 42)
        self.assertEqual(list(self.t.glob("*.tmp")), [])
        self.assertEqual(Api.seen, [])

    def test_stale_sign_out_does_not_revoke_new_account(self):
        nextendo.write(self.c, dict(nextendo.DEFAULTS, generation=5, pid=77, nexToken="replacement", refreshToken=REFRESH))
        self.c.r = {"generation": 4}
        self.assertFalse(nextendo.sign_out(self.c)["ok"])
        self.assertEqual(self.config()["pid"], 77)
        self.assertEqual(Api.seen, [])

    def test_api_errors_do_not_echo_response_body(self):
        def rejected(handler):
            handler._json(400, {"detail": "synthetic-response-marker"})

        self.browser({})
        with mock.patch.object(Api, "do_POST", rejected):
            result = nextendo.sign_in(self.c)
        self.assertFalse(result["ok"])
        self.assertIn("400", result["error"])
        self.assertNotIn("synthetic-response-marker", result["error"])

    def test_status_and_enable(self):
        self.assertEqual(nextendo.status(self.c), {"ok": True, "enabled": False, "linked": False, "username": "", "friendCode": ""})
        self.c.r = {"enabled": True}
        self.assertTrue(nextendo.set_enabled(self.c)["enabled"])
        self.c.r = {"enabled": "yes"}
        with self.assertRaises(Failure) as error:
            nextendo.set_enabled(self.c)
        self.assertEqual(error.exception.code, "nextendo_bad_request")

    def test_sign_out_revokes_and_clears_but_keeps_enabled(self):
        self.browser({})
        self.assertTrue(nextendo.sign_in(self.c)["ok"])
        result = nextendo.sign_out(self.c)
        self.assertFalse(result["linked"])
        state = self.config()
        self.assertEqual((state["accessToken"], state["refreshToken"], state["nexToken"], state["pid"]), ("", "", "", 0))
        self.assertTrue(state["enabled"])   # 开关是玩家的选择，退出登录不改
        self.assertEqual(state["generation"], 2)
        revoke = [entry for entry in Api.seen if entry[0] == "/api/oauth/revoke"][0]
        self.assertEqual(revoke[2]["token"], REFRESH)


if __name__ == "__main__":
    unittest.main()
