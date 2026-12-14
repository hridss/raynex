"""诊断包补采（D-K8NM：Windows「编译着色器库」批量进程以 -1 退出、build.log 一个字不留，0.6.4–0.6.13 同签名反复出现）。
原先诊断包只收 <私有目录>/logs 下的作业日志，着色器库那一步的 build.log 在直连缓存目录里、不进包，报错只剩拼进一行的末尾两三行；
进程是被别人结束（杀毒 / 安全中心拦截、系统错误报告）还是自己退的，Windows 只记在事件日志里。这里补两样，都按导出同一套脱敏：
  · logs/windows-events.log（只 Windows）：应用程序日志里 Application Error / Windows Error Reporting / .NET Runtime 近 14 天、
    提到我们工具的条目（dsh_batch、dotnet、python、metal、Raynex），加 Windows Defender 运行日志里的检测 / 处置 / 受控文件夹访问拦截条目；
    读不了（没有 wevtutil、没权限、超时）写一行原因，不挡导出。
  · logs/direct-build-<游戏号>.log：这几款最近一次直连出库的 build.log 末尾 TAIL 行（出库失败时 direct_lib 保留 work.stage.<进程号>/）。"""
from __future__ import annotations
import os
import re
import subprocess
from pathlib import Path

TAIL = 80
DAYS = 14
OURS = re.compile(r"dsh_batch|dotnet|python|metal\.exe|metallib|s2arm|s2a[_\\/]", re.I)   # 事件里提到我们工具的才收（别的程序崩溃与我们无关、也不该带走）
APP_PROVIDERS = ("Application Error", "Windows Error Reporting", ".NET Runtime")
DEFENDER_LOG = "Microsoft-Windows-Windows Defender/Operational"
# 1006 / 1015 / 1116 / 1117：检测到 / 可疑行为 / 已处置；1123 / 1124：受控文件夹访问拦截 / 审核（拦写盘也会让工具异常退出）
DEFENDER_IDS = (1006, 1015, 1116, 1117, 1123, 1124)


def _query(log, xpath, count=60, timeout=15, run=subprocess.run):
    """wevtutil 查一份事件日志（新的在前、文本格式）→ (文本, 错误)；读不了给错误原因"""
    try:
        r = run(["wevtutil", "qe", log, f"/q:{xpath}", f"/c:{count}", "/rd:true", "/f:text"], capture_output=True, timeout=timeout)
    except FileNotFoundError:
        return "", "没有 wevtutil"  # 非玩家句
    except subprocess.TimeoutExpired:
        return "", f"超过 {timeout} 秒"  # 非玩家句
    except OSError as e:
        return "", f"起不来：{e}"  # 非玩家句
    out = _text(r.stdout)
    if r.returncode:
        err = _text(r.stderr)
        return out, f"退出码 {r.returncode}：{err.strip()[:200]}"  # 非玩家句
    return out, None


def _text(b):
    """wevtutil 的文本输出按控制台代码页（中文 Windows 是 GBK）：先试 UTF-8，不行按系统代码页（同 winenv._exit_reason）"""
    if not isinstance(b, bytes):
        return b or ""
    try:
        return b.decode("utf-8")
    except UnicodeDecodeError:
        return b.decode("mbcs" if os.name == "nt" else "gbk", errors="replace")


def events_of(text):
    """wevtutil /f:text 的输出 → 每条事件一段（以「Event[n]」开头）"""
    parts = re.split(r"(?m)^(?=Event\[\d+\])", text or "")
    return [p for p in parts if p.startswith("Event[")]


def ours(events):
    return [e for e in events if OURS.search(e)]


def windows_events(run=subprocess.run):
    """→ (日志正文, 摘要 dict)。非 Windows → (None, None)"""
    if os.name != "nt" and run is subprocess.run:
        return None, None
    ms = DAYS * 86400 * 1000
    when = f"TimeCreated[timediff(@SystemTime) <= {ms}]"
    prov = " or ".join(f"@Name='{p}'" for p in APP_PROVIDERS)
    ids = " or ".join(f"EventID={i}" for i in DEFENDER_IDS)
    out, summary = [], {}
    for name, log, xpath in (("application", "Application", f"*[System[Provider[{prov}] and {when}]]"),
                             ("defender", DEFENDER_LOG, f"*[System[({ids}) and {when}]]")):
        text, err = _query(log, xpath, run=run)
        evs = events_of(text); hit = ours(evs)
        summary[name] = dict(scanned=len(evs), kept=len(hit), error=err)
        out.append(f"===== {log}（近 {DAYS} 天，查到 {len(evs)} 条，提到 Raynex 工具的 {len(hit)} 条{'；读不了：' + err if err else ''}）=====\n")  # 非玩家句
        out.extend(hit)
    return "".join(out), summary


def build_tail(cache_dir, tail=TAIL):
    """这款直连缓存里最近一次出库的 build.log（work.stage.<进程号>/build.log，按改动时间取最新）末尾 tail 行 → (正文, 文件改动时刻) / (None, None)"""
    try:
        logs = sorted(Path(cache_dir).glob("work.stage.*/build.log"), key=lambda p: p.stat().st_mtime)
    except OSError:
        return None, None
    if not logs:
        return None, None
    p = logs[-1]
    try:
        with open(p, "rb") as f:
            f.seek(0, 2); size = f.tell(); f.seek(max(0, size - (256 << 10)))   # 只读最后 256 KB：大款 build.log 可达几十 MB
            lines = f.read().decode("utf-8", "replace").splitlines()
    except OSError:
        return None, None
    return "\n".join(lines[-tail:]) + "\n", p.stat().st_mtime


def collect(c, games, cache_dir_of):
    """诊断包要补的成员 → dict(files=[(成员名, 正文)], summary=…)；games = 这次导出收了出包任务的游戏号，cache_dir_of(c, 游戏号) = 直连缓存目录"""
    files, summary = [], {}
    text, ev = windows_events()
    if text is not None:
        files.append(("logs/windows-events.log", text)); summary["events"] = ev
    builds = {}
    for gid in sorted({str(g).upper() for g in games if g}):
        try:
            body, mtime = build_tail(cache_dir_of(c, gid))
        except OSError:
            body, mtime = None, None
        builds[gid] = bool(body)
        if body:
            files.append((f"logs/direct-build-{gid}.log", body))
    summary["directBuildLogs"] = builds
    return dict(files=files, summary=summary)
