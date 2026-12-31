# 生成原型的合成夹具：不含任何游戏文件与真实密钥。
# 用法：python3 servers/store/prototype/make_fixture.py [--sign]
# --sign 用测试私钥（32 字节 0x11，公钥 d04ab2…8737，仅原型）签 update/latest.json。
import hashlib
import json
import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / "pack/jobs"))
import ed25519  # noqa: E402

CONTENT = HERE / "content"
TEST_SECRET = bytes.fromhex("11" * 32)
BLOB = os.urandom(4096)

manifest = {
    "schema": 1,
    "version": "0.6.2",
    "files": {"S2Arm-mac-arm64.dmg": {"sha256": hashlib.sha256(BLOB).hexdigest(), "size": len(BLOB)}},
    "notes": {"highlights": [{"zh-Hans": "原型夹具", "en": "Prototype fixture"}], "sections": []},
}
body = json.dumps(manifest, sort_keys=True, separators=(",", ":"), ensure_ascii=False).encode()

notices = {
    "schema": 1,
    "messages": [
        {"id": "proto-001", "level": "important", "platforms": ["mac"], "text": {"zh-Hans": "原型公告", "en": "Prototype notice"}},
        {"id": "proto-000", "level": "info", "text": {"zh-Hans": "全平台公告", "en": "All platforms"}},
    ],
}
games = [
    {
        "slug": "example-game",
        "titleId": "0000000000000000",
        "title": {"zh-Hans": "示例游戏", "en": "Example Game"},
        "cover": "/dl/covers/example-game.jpg",
        "tags": ["60fps"],
        "badges": ["fullscreen"],
        "size": len(BLOB),
        "updatedAt": "2026-12-16T00:00:00Z",
        "variants": [
            {"variantId": "base", "kind": "base", "version": 0, "target": "ios", "size": len(BLOB),
             "sha256": hashlib.sha256(BLOB).hexdigest(), "packId": "0" * 64, "ready": True}
        ],
    }
]

(CONTENT / "update").mkdir(parents=True, exist_ok=True)
(CONTENT / "store").mkdir(parents=True, exist_ok=True)
(CONTENT / "blobs").mkdir(parents=True, exist_ok=True)
(CONTENT / "update/latest.json").write_bytes(body)
(CONTENT / "notices.json").write_text(json.dumps(notices, ensure_ascii=False, indent=1), encoding="utf-8")
(CONTENT / "store/games.json").write_text(json.dumps(games, ensure_ascii=False, indent=1), encoding="utf-8")
(CONTENT / "blobs/update").mkdir(parents=True, exist_ok=True)
(CONTENT / "blobs/S2Arm-mac-arm64.dmg").write_bytes(BLOB)
(CONTENT / "blobs/update/latest.json").write_bytes(body)
if "--sign" in sys.argv:
    (CONTENT / "update/latest.json.sig").write_bytes(ed25519.sign(TEST_SECRET, body))
    (CONTENT / "blobs/update/latest.json.sig").write_bytes(ed25519.sign(TEST_SECRET, body))
print("测试公钥", ed25519.public_key(TEST_SECRET).hex())
