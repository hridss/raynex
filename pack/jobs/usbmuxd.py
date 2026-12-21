#!/usr/bin/env python3
"""随包 usbmuxd（Linux 装机用）：系统没有可用的 /var/run/usbmuxd 时，用 ThirdParty/usbmuxd 起一份用户态守护，
socket 放 <XDG_RUNTIME_DIR>/raynex/usbmuxd.sock，并把 USBMUXD_SOCKET_ADDRESS 交给 s2a-devpush / plumesign
（idevice 的 UsbmuxdAddr::from_env_var 读它）。

设备节点默认只有 root 能开：第一次插着手机却看不到设备时，用 pkexec 装一次 udev 规则（uaccess），再重启守护、
重新扫设备；弹不出 pkexec（没装 polkit / 用户拒绝）就给出可复制的 sudo 命令，不挡别的操作。

出包完全用不到这一层；只有「装到 iPhone / 推资源包 / 读手机存档」会调 ensure()。
"""
from __future__ import annotations

import hashlib
import os
import re
import shutil
import socket
import subprocess
import sys
import time
from pathlib import Path

from core import make_dirs

SOCKET_NAME = "usbmuxd.sock"
SYSTEM_SOCKET = "/var/run/usbmuxd"
RULE_NAME = "99-raynex-usbmuxd.rules"
APPLE_PRODUCT = re.compile(r"^(?:12[9a][0-9a-f]|8600)$", re.I)   # iPhone / iPad 的 USB 产品号（同 39-usbmuxd.rules）

_ours: str | None = None   # 本进程起的私有 socket；系统守护接管时只清掉自己设的那条环境变量


def _alive(path: str) -> bool:
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(0.4)
    try:
        s.connect(path)
        return True
    except OSError:
        return False
    finally:
        s.close()


def bundled(resources) -> Path | None:
    """随包目录（<resources>/ThirdParty/usbmuxd）里有没有 bin/usbmuxd；没有 → None。"""
    if not resources:
        return None
    d = Path(resources) / "ThirdParty/usbmuxd"
    return d if (d / "bin/usbmuxd").is_file() else None


def _run_dir(c) -> Path:
    """socket 目录：优先 XDG_RUNTIME_DIR（短、tmpfs、登出自动清）；没有就退回私有目录。"""
    base = os.environ.get("XDG_RUNTIME_DIR")
    d = Path(base) / "raynex" if base and Path(base).is_dir() else Path(c.private) / "run"
    make_dirs(d)
    st = d.stat()
    if st.st_uid != os.getuid():   # 别人的目录（/tmp 之类）不放 socket
        d = Path(c.private) / "run"
        make_dirs(d)
    return d


def _log(c):
    logs = Path(c.logs)
    make_dirs(logs)
    return logs / "usbmuxd.log"


def _stable(c, d: Path) -> Path:
    """随包 usbmuxd 复制到用户数据目录再起：AppImage 的 /tmp/.mount_* 每次启动都换名、退出就没了，
    守护进程不能从那里长跑（映射还在时能跑，缺页 / 之后换包就找不到文件）。按 bin + lib + 规则的
    SHA-256 记版本，只有随包件换了才停旧守护、重拷。"""
    dst = Path(c.private) / "usbmuxd"
    stamp = dst / "stamp"
    digest = hashlib.sha256()
    for rel in ("bin/usbmuxd", *(f"lib/{p.name}" for p in sorted((d / "lib").glob("*")) if p.is_file()), RULE_NAME):
        p = d / rel
        if rel == RULE_NAME and not p.is_file():   # 规则文件可缺（下面照样按「有才拷」）：缺了不能让整个设备服务起不来
            continue
        digest.update(rel.encode() + b"\0" + p.read_bytes() + b"\0")
    want = digest.hexdigest()
    try:
        have = stamp.read_text().strip()
    except OSError:
        have = ""
    if have == want and (dst / "bin/usbmuxd").is_file():
        return dst
    stop(c)   # 旧守护可能正从旧副本跑：先停，避免换文件后两份抢接口
    if dst.exists():
        shutil.rmtree(dst)
    for sub in ("bin", "lib"):
        make_dirs(dst / sub)
    shutil.copy2(d / "bin/usbmuxd", dst / "bin/usbmuxd")
    (dst / "bin/usbmuxd").chmod(0o755)
    for p in (d / "lib").glob("*"):
        if p.is_file():
            shutil.copy2(p, dst / "lib" / p.name)
    if (d / RULE_NAME).is_file():
        shutil.copy2(d / RULE_NAME, dst / RULE_NAME)
    stamp.write_text(want + "\n", encoding="utf-8")
    return dst


def _start(c, d: Path, sock: Path) -> bool:
    try:
        sock.unlink()
    except OSError:
        pass
    env = dict(os.environ, USBMUXD_SOCKET_PATH=str(sock), LD_LIBRARY_PATH=str(d / "lib"))
    with _log(c).open("ab") as out:
        out.write(f"\n--- {time.strftime('%F %T')} 启动随包 usbmuxd（socket {sock}）---\n".encode())  # 非玩家句
        out.flush()
        try:
            p = subprocess.Popen([str(d / "bin/usbmuxd"), "-f"], stdout=out, stderr=out, env=env, start_new_session=True)
        except OSError as error:
            out.write(f"起不来：{error}\n".encode())  # 非玩家句
            return False
    for _ in range(60):
        if _alive(str(sock)):
            return True
        if p.poll() is not None:
            return False
        time.sleep(0.1)
    return False


def stop(c):
    """停掉本启动器起的随包守护（按 <socket>.pid；只杀 pid 文件里那个）。"""
    sock = _run_dir(c) / SOCKET_NAME
    pid_file = Path(str(sock) + ".pid")
    try:
        pid = int(pid_file.read_text().strip())
    except (OSError, ValueError):
        return
    try:
        os.kill(pid, 15)
    except OSError:
        pass
    for _ in range(30):
        try:
            os.kill(pid, 0)
        except OSError:
            break
        time.sleep(0.1)
    for p in (pid_file, sock):
        try:
            p.unlink()
        except OSError:
            pass


def _use(sock: Path | str) -> str:
    global _ours
    os.environ["USBMUXD_SOCKET_ADDRESS"] = str(sock)
    _ours = str(sock)
    return str(sock)


def _device_ids(sock: Path | str) -> list[str]:
    """这个 socket 里现在列出的设备号；问不了 → []。
    两份 usbmuxd 同时活着时（随包那份先启动、插线后 udev 又拉起系统那份）用它们各自列出的设备挑：
    系统那份在插线时才启动，常报 LIBUSB_ERROR_BUSY（接口已被随包那份拿走），看起来「连着」却列不出设备。"""
    try:
        import install_win   # pack/orch；调用方（install / target / host_update）都已把它放进 sys.path
    except ImportError:
        return []
    old = os.environ.get("USBMUXD_SOCKET_ADDRESS")
    os.environ["USBMUXD_SOCKET_ADDRESS"] = str(sock)
    try:
        return [u for u, _, _ in install_win.mux_devices() if u]
    except Exception:   # 连不上 / 回包不是 plist / 超时：当这份没有设备
        return []
    finally:
        if old is None:
            os.environ.pop("USBMUXD_SOCKET_ADDRESS", None)
        else:
            os.environ["USBMUXD_SOCKET_ADDRESS"] = old


def _from_stable(c, stable: Path) -> bool:
    """现在跑着的随包守护是不是从稳定副本起的（旧版 / 旧 AppImage 起的在 /tmp/.mount_* 下，退出就没了）。"""
    try:
        pid = int(Path(str(_run_dir(c) / SOCKET_NAME) + ".pid").read_text().strip())
        exe = os.path.realpath(f"/proc/{pid}/exe")
    except (OSError, ValueError):
        return False
    return exe.startswith(str(stable / "bin"))


def _system() -> None:
    global _ours
    if _ours and os.environ.get("USBMUXD_SOCKET_ADDRESS") == _ours:
        os.environ.pop("USBMUXD_SOCKET_ADDRESS", None)
    _ours = None
    return None


def ensure(c, resources=None, restart=False) -> str | None:
    """确保有一个可连的 usbmuxd。返回本次要用的 socket 路径；None = 用系统缺省（/var/run/usbmuxd 活着或没有随包件）。
    Windows 等非 Linux 平台是空操作（那一端有自己的设备服务）。"""
    global _ours
    if not sys.platform.startswith("linux"):
        return None
    env_sock = os.environ.get("USBMUXD_SOCKET_ADDRESS")
    if env_sock and ":" not in env_sock and _alive(env_sock):
        return env_sock
    d = bundled(resources if resources is not None else c.r.get("resources"))
    stable = _stable(c, d) if d else None   # 随包件先落到用户目录；换了版本会停掉旧守护
    sock = _run_dir(c) / SOCKET_NAME
    if restart:
        stop(c)
    ours = not restart and _alive(str(sock))
    if ours and stable and not _from_stable(c, stable):
        stop(c)   # 旧 AppImage 的 /tmp/.mount_* 守护：迁到稳定副本
        ours = False
    system = _alive(SYSTEM_SOCKET)
    if ours and system and stable:
        # 两份都在：先看谁真正列得出设备（随包那份通常先启动、已经拿到接口；系统那份插线时才起，常 BUSY）
        if _device_ids(sock):
            return _use(sock)
        if _device_ids(SYSTEM_SOCKET):
            return _system()
        return _use(sock)
    if ours:
        return _use(sock)
    if system:
        if not stable or _device_ids(SYSTEM_SOCKET):
            return _system()
        # 系统那份活着但列不出设备（常见于它插线时才起、接口已被旧随包守护拿走）：让稳定副本接手
        if not _start(c, stable, sock):
            return _system()
        return _use(sock)
    if not stable:
        return None
    if not _alive(str(sock)) and not _start(c, stable, sock):
        return None
    return _use(sock)


def apple_usb_unreadable() -> bool:
    """有没有插着 iPhone / iPad、但当前用户打不开它的 USB 节点（即需要一次 uaccess 规则）。
    没插设备时返回 False——不能因为「现在没有手机」就先弹管理员授权。"""
    if not sys.platform.startswith("linux"):
        return False
    base = Path("/sys/bus/usb/devices")
    try:
        entries = list(base.iterdir())
    except OSError:
        return False
    for e in entries:
        try:
            if (e / "idVendor").read_text().strip().lower() != "05ac":
                continue
            if not APPLE_PRODUCT.match((e / "idProduct").read_text().strip()):
                continue
            bus = int((e / "busnum").read_text().strip())
            dev = int((e / "devnum").read_text().strip())
        except (OSError, ValueError):
            continue
        node = Path(f"/dev/bus/usb/{bus:03d}/{dev:03d}")
        if node.exists() and not os.access(node, os.R_OK | os.W_OK):
            return True
    return False


def _rule_file(c, resources=None) -> Path | None:
    """要装进 /etc/udev/rules.d 的那份规则：取用户目录里的稳定副本（_stable），不取随包目录。
    AppImage 的随包目录在 /tmp/.mount_* 的 FUSE 挂载里，挂载不带 allow_other，pkexec / sudo 起的 root 进程读不到它；随包件不在 → None。"""
    d = bundled(resources if resources is not None else c.r.get("resources"))
    if not d or not (d / RULE_NAME).is_file():
        return None
    rule = _stable(c, d) / RULE_NAME
    return rule if rule.is_file() else None


def manual_command(c, resources=None) -> str | None:
    """弹不出 pkexec 时给玩家一条能自己跑的命令；随包件不在就 None。"""
    rule = _rule_file(c, resources)
    if not rule:
        return None
    return (f"sudo install -m 0644 '{rule}' /etc/udev/rules.d/{RULE_NAME} && "
            "sudo udevadm control --reload-rules && sudo udevadm trigger")


def rule_install(c, resources=None) -> bool:
    """首次装机看不到设备（udev 权限）：pkexec 装一次 uaccess 规则并 reload。返回装成没有。
    没装 pkexec / 玩家取消 / 失败都返回 False，由调用方把 manual_command 告诉玩家。"""
    rule = _rule_file(c, resources)
    udevadm = shutil.which("udevadm")
    if not rule or shutil.which("pkexec") is None or udevadm is None:
        return False
    cmd = ["pkexec", "/bin/sh", "-c",
           f"install -m 0644 '{rule}' /etc/udev/rules.d/{RULE_NAME} && "
           f"'{udevadm}' control --reload-rules && '{udevadm}' trigger"]
    try:
        done = subprocess.run(cmd, capture_output=True, timeout=300)
    except (OSError, subprocess.SubprocessError):
        return False
    return done.returncode == 0
