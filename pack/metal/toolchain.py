# SPDX-License-Identifier: Apache-2.0
"""Fetch and unpack Apple's minimal Metal shader toolchain on Linux.

The Apple binaries themselves are not redistributed by S2Arm.  This module
downloads the pinned Apple MobileAsset, verifies its SHA-256, decrypts it with
`ipsw`, and extracts only the files a shader build needs:

  bin/metal
  bin/air-lld  (bin/metallib is a symlink)
  lib/clang/<version>/include/...
  lib/clang/<version>/lib/darwin/libmetal_rt_osx.a

It is used by the Linux launcher's one-click "offline shaders" setup.  The
Metal tools are then executed through Darling (tools/darling-metal/xcrun), not
through Wine.
"""
from __future__ import annotations

import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import shutil
import ssl
import subprocess
import sys
import tempfile
import urllib.error
import urllib.request

# Build 17B54 (Metal 32023.830), the minimal asset used by mini-metal-toolchain.
# Apple posts newer builds; S2Arm pins one so a release is reproducible.
# The shader compiler is Apple's tool.
VERSION = "17B54"
URL = ("https://updates.cdn-apple.com/2025/mobileassets/022-20354/"
       "192ADD28-31EE-43C8-972D-E5BED5FB1845/com_apple_MobileAsset_MetalToolchain/"
       "637B0E26-E00A-488B-BA3B-CB50A8ECFD74.aar")
SHA256 = "84f1cec3984878294777349e794f7bff0407e501a728bd600dc8605fa36abf6f"
# The archive key is not kept here: it is read at install time from Apple's own
# MobileAsset catalog (Pallas), the same entry the asset URL above comes from.
CATALOG_URL = "https://gdmf.apple.com/v2/assets"
CATALOG_AUDIENCE = "02d8e57e-dd1c-4090-aa50-b4ed2aef0062"  # Xcode's MetalToolchain audience
ASSET_TYPE = "com.apple.MobileAsset.MetalToolchain"
# The catalog's TLS chain ends at Apple's own root, which is not in the Mozilla / distro CA bundles that Linux
# Python uses, so the catalog request trusts exactly this public certificate
# (Apple Root CA, SHA-256 b0b1730ecbc7ff4505142c49f1295e6eda6bcaed7e2c68c5be91b5a11001f024).
APPLE_ROOT_CA = """-----BEGIN CERTIFICATE-----
MIIEuzCCA6OgAwIBAgIBAjANBgkqhkiG9w0BAQUFADBiMQswCQYDVQQGEwJVUzET
MBEGA1UEChMKQXBwbGUgSW5jLjEmMCQGA1UECxMdQXBwbGUgQ2VydGlmaWNhdGlv
biBBdXRob3JpdHkxFjAUBgNVBAMTDUFwcGxlIFJvb3QgQ0EwHhcNMDYwNDI1MjE0
MDM2WhcNMzUwMjA5MjE0MDM2WjBiMQswCQYDVQQGEwJVUzETMBEGA1UEChMKQXBw
bGUgSW5jLjEmMCQGA1UECxMdQXBwbGUgQ2VydGlmaWNhdGlvbiBBdXRob3JpdHkx
FjAUBgNVBAMTDUFwcGxlIFJvb3QgQ0EwggEiMA0GCSqGSIb3DQEBAQUAA4IBDwAw
ggEKAoIBAQDkkakJH5HbHkdQ6wXtXnmELes2oldMVeyLGYne+Uts9QerIjAC6Bg+
+FAJ039BqJj50cpmnCRrEdCju+QbKsMflZ56DKRHi1vUFjczy8QPTc4UadHJGXL1
XQ7Vf1+b8iUDulWPTV0N8WQ1IxVLFVkds5T39pyez1C6wVhQZ48ItCD3y6wsIG9w
tj8BMIy3Q88PnT3zK0koGsj+zrW5DtleHNbLPbU6rfQPDgCSC7EhFi501TwN22IW
q6NxkkdTVcGvL0Gz+PvjcM3mo0xFfh9Ma1CWQYnEdGILEINBhzOKgbEwWOxaBDKM
aLOPHd5lc/9nXmW8Sdh2nzMUZaF3lMktAgMBAAGjggF6MIIBdjAOBgNVHQ8BAf8E
BAMCAQYwDwYDVR0TAQH/BAUwAwEB/zAdBgNVHQ4EFgQUK9BpR5R2Cf70a40uQKb3
R01/CF4wHwYDVR0jBBgwFoAUK9BpR5R2Cf70a40uQKb3R01/CF4wggERBgNVHSAE
ggEIMIIBBDCCAQAGCSqGSIb3Y2QFATCB8jAqBggrBgEFBQcCARYeaHR0cHM6Ly93
d3cuYXBwbGUuY29tL2FwcGxlY2EvMIHDBggrBgEFBQcCAjCBthqBs1JlbGlhbmNl
IG9uIHRoaXMgY2VydGlmaWNhdGUgYnkgYW55IHBhcnR5IGFzc3VtZXMgYWNjZXB0
YW5jZSBvZiB0aGUgdGhlbiBhcHBsaWNhYmxlIHN0YW5kYXJkIHRlcm1zIGFuZCBj
b25kaXRpb25zIG9mIHVzZSwgY2VydGlmaWNhdGUgcG9saWN5IGFuZCBjZXJ0aWZp
Y2F0aW9uIHByYWN0aWNlIHN0YXRlbWVudHMuMA0GCSqGSIb3DQEBBQUAA4IBAQBc
NplMLXi37Yyb3PN3m/J20ncwT8EfhYOFG5k9RzfyqZtAjizUsZAS2L70c5vu0mQP
y3lPNNiiPvl4/2vIB+x9OYOLUyDTOMSxv5pPCmv/K/xZpwUJfBdAVhEedNO3iyM7
R6PVbyTi69G3cN8PReEnyvFteO3ntRcXqNx+IjXKJdXZD9Zr1KIkIxH3oayPc4Fg
xhtbCS+SsvhESPBgOJ4V9T0mZyCKM2r3DYLP3uujL/lTaltkwGMzd/c6ByxW69oP
IQ7aunMZT7XZNn/Bh1XZp5m5MkL72NVxnn6hUrcbvZNCJBIqxw8dtk2cXmPIS4AX
UKqK1drk/NAJBzewdXUh
-----END CERTIFICATE-----
"""


class ToolchainError(RuntimeError):
    pass


def default_root() -> Path:
    value = os.environ.get("S2A_METAL_TOOLCHAIN")
    return Path(value) if value else Path.home() / ".local/share/S2Arm/metal/toolchain"


def available(root: Path | None = None) -> bool:
    root = Path(root or default_root())
    return (root / "bin/metal").is_file() and (root / "bin/air-lld").is_file()


def _run(command: list[str], **kwargs) -> subprocess.CompletedProcess:
    result = subprocess.run(command, capture_output=True, text=True, **kwargs)
    if result.returncode:
        tail = (result.stdout + result.stderr).strip().splitlines()[-4:]
        raise ToolchainError(f"{Path(command[0]).name} exited {result.returncode}: " + " / ".join(tail))
    return result


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _download(url: str, destination: Path, sha256: str, progress=None) -> None:
    request = urllib.request.Request(url, headers={"User-Agent": "S2Arm-Linux-Metal/1"})
    with urllib.request.urlopen(request, timeout=60) as response, destination.open("wb") as output:
        total = int(response.headers.get("Content-Length") or 0)
        done = 0
        while True:
            chunk = response.read(1 << 20)
            if not chunk:
                break
            output.write(chunk)
            done += len(chunk)
            if progress:
                progress(done, total)
    got = _sha256(destination)
    if got != sha256:
        destination.unlink(missing_ok=True)
        raise ToolchainError(f"downloaded asset SHA-256 is {got}, expected {sha256}")


def key_from_catalog(response: str, build: str = VERSION, url: str = URL,
                     sha256: str = SHA256) -> str:
    """Return ArchiveDecryptionKey of the catalog entry for this pinned asset.

    The catalog answers with a JWT whose payload holds "Assets"; the entry must
    match the pinned build, file name and SHA-256 so a key never pairs with a
    different download.
    """
    parts = response.strip().split(".")
    if len(parts) < 2:
        raise ToolchainError("MobileAsset catalog reply is not a JWT")
    try:
        payload = json.loads(base64.urlsafe_b64decode(parts[1] + "=" * (-len(parts[1]) % 4)))
    except ValueError as error:
        raise ToolchainError(f"MobileAsset catalog reply does not decode: {error}") from None
    name = url.rsplit("/", 1)[-1]
    for asset in payload.get("Assets") or []:
        if asset.get("Build") != build or not str(asset.get("__RelativePath", "")).endswith(name):
            continue
        measured = asset.get("_Measurement-SHA256")
        if measured and base64.b64decode(measured).hex() != sha256:
            raise ToolchainError(f"catalog entry {build} has SHA-256 {base64.b64decode(measured).hex()}, expected {sha256}")
        key = asset.get("ArchiveDecryptionKey")
        if not key:
            raise ToolchainError(f"catalog entry {build} has no ArchiveDecryptionKey")
        return key
    status = payload.get("Status") or "no matching entry"
    raise ToolchainError(f"MobileAsset catalog has no {build} {name}: {status} {payload.get('Message') or ''}".rstrip())


def fetch_key(build: str = VERSION, url: str = URL, sha256: str = SHA256) -> str:
    body = json.dumps({"ClientVersion": 2, "AssetType": ASSET_TYPE,
                       "AssetAudience": CATALOG_AUDIENCE, "RequestedBuild": build}).encode()
    request = urllib.request.Request(CATALOG_URL, data=body, method="POST", headers={
        "Content-Type": "application/json", "User-Agent": "S2Arm-Linux-Metal/1"})
    try:
        context = ssl.create_default_context(cadata=APPLE_ROOT_CA)
        with urllib.request.urlopen(request, timeout=60, context=context) as response:
            text = response.read().decode("utf-8", "replace")
    except urllib.error.HTTPError as error:
        # Pallas puts the reason in a JWT body even on 4xx.
        text = error.read().decode("utf-8", "replace")
    return key_from_catalog(text, build, url, sha256)


def _find_one(root: Path, pattern: str) -> Path:
    matches = sorted(root.glob(pattern))
    if not matches:
        raise ToolchainError(f"toolchain asset has no {pattern}")
    return matches[0]


def _extract_minimal(dmg: Path, work: Path) -> tuple[Path, Path]:
    """Extract the Metal files from the cryptex DMG; return (metal, resource dir)."""
    seven = os.environ.get("S2A_7Z") or shutil.which("7z") or shutil.which("7zz")
    if not seven:
        raise ToolchainError("7z is required to unpack Apple's MetalToolchain DMG")
    out = work / "xctoolchain"
    patterns = [
        "Metal.xctoolchain/usr/metal/current",
        "Metal.xctoolchain/usr/metal/*/bin/metal",
        "Metal.xctoolchain/usr/metal/*/bin/air-lld",
        # All clang resources: headers and every libmetal_rt_*/libair_rt_* for ios/osx/tvos/...
        # (extracting only libmetal_rt_osx.a makes `metal -target air64-apple-ios...` fail to open
        #  libmetal_rt_ios.a).
        "Metal.xctoolchain/usr/metal/*/lib/clang/*",
        "Metal.xctoolchain/ToolchainInfo.plist",
    ]
    _run([seven, "x", "-y", f"-o{out}", str(dmg), *patterns])
    metal = _find_one(out, "Metal.xctoolchain/usr/metal/*/bin/metal")
    resource = metal.parent.parent / "lib/clang"
    return metal, resource


def install_from_directory(source: Path, root: Path | None = None) -> Path:
    """Normalize an existing Metal.xctoolchain / toolchain directory."""
    source = Path(source)
    root = Path(root or default_root())
    if (source / "bin/metal").is_file():
        metal, air, resource = source / "bin/metal", source / "bin/air-lld", source / "lib/clang"
    else:
        metal, resource = _extract_layout(source)
        air = metal.parent / "air-lld"
    if not metal.is_file() or not air.is_file():
        raise ToolchainError(f"{source} is not a Metal toolchain (metal / air-lld missing)")
    _install(metal, air, resource, root)
    return root


def _extract_layout(xctoolchain: Path) -> tuple[Path, Path]:
    metal = _find_one(xctoolchain, "usr/metal/*/bin/metal")
    return metal, metal.parent.parent / "lib/clang"


def _install(metal: Path, air: Path, resource: Path, root: Path) -> None:
    root.mkdir(parents=True, exist_ok=True)
    bin_dir = root / "bin"
    bin_dir.mkdir(parents=True, exist_ok=True)
    shutil.copy2(metal, bin_dir / "metal")
    shutil.copy2(air, bin_dir / "air-lld")
    for path in (bin_dir / "metal", bin_dir / "air-lld"):
        path.chmod(path.stat().st_mode | 0o111)
    link = bin_dir / "metallib"
    link.unlink(missing_ok=True)
    link.symlink_to("air-lld")
    if resource.is_dir():
        destination = root / "lib/clang"
        if destination.exists():
            shutil.rmtree(destination)
        shutil.copytree(resource, destination)
    (root / "version.txt").write_text(f"MetalToolchain {VERSION}\n", encoding="utf-8")


def install(root: Path | None = None,
            url: str = URL, sha256: str = SHA256, key: str | None = None,
            progress=None) -> Path:
    root = Path(root or default_root())
    ipsw = os.environ.get("S2A_IPSW") or shutil.which("ipsw")
    if not ipsw:
        raise ToolchainError("ipsw is required to decrypt Apple's MetalToolchain asset")
    root.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="s2arm-metal-", dir=root.parent) as temporary:
        work = Path(temporary)
        asset = work / "asset.aar"
        if not key:
            key = fetch_key(VERSION, url, sha256)
        _download(url, asset, sha256, progress)
        _run([ipsw, "ota", "extract", str(asset), "--key-val", key, "-o", str(work / "unpack")])
        dmg = _find_one(work / "unpack", "**/*.dmg")
        metal, resource = _extract_minimal(dmg, work)
        air = metal.parent / "air-lld"
        _install(metal, air, resource, root)
    return root


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("command", choices=("install", "check", "path"))
    parser.add_argument("--from-directory", type=Path)
    parser.add_argument("--root", type=Path)
    parser.add_argument("--url", default=URL)
    parser.add_argument("--sha256", default=SHA256)
    parser.add_argument("--key", help="archive key; default: read from Apple's MobileAsset catalog")
    args = parser.parse_args(argv)
    try:
        if args.command == "path":
            print(default_root() if args.root is None else args.root)
            return 0
        if args.command == "check":
            root = args.root or default_root()
            print(f"{root}: {'ok' if available(root) else 'missing'}")
            return 0 if available(root) else 1
        if args.from_directory:
            root = install_from_directory(args.from_directory, args.root)
        else:
            root = install(args.root, args.url, args.sha256, args.key)
        print(root)
        return 0
    except (ToolchainError, OSError, urllib.error.URLError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())