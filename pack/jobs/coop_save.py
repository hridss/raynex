"""合作联机存档隔离（S1）的持久根目录与分代事务（设计见 docs/旷野之息联机/13-存档隔离设计.md）。

目录布局：<root>/coop/<本地用户>/<程序号>/<模式>/<世界 ID>/
    CURRENT                 当前已提交代的名字（同目录临时文件 + 原子替换写入）
    generations/<代名>/     已提交代：runtime/（这一代副本）、exchange/、snapshot/、manifest.json
    generations/.tmp-<代名> 未提交的临时副本（崩溃后原样保留供检查，不参与恢复）
清单 manifest.json 记录本代文件的相对路径 / 长度 / sha256，只有清单完整且摘要对得上的代才算已提交。
远端昵称、房间码、文件名一律不能直接拼进路径：本地用户、程序号、模式、世界 ID 各走 validate_component。
不静默回退到单机主档：CURRENT 缺失或损坏时 inspect() 只报告当前状态和可恢复代，由调用方决定下一步。
"""
from __future__ import annotations

import hashlib
import json
import os
import re
import shutil
import time
from pathlib import Path

MODES = ("host", "guest", "duel")
COMPONENT_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9_.-]{0,63}$")
PROGRAM_RE = re.compile(r"^[0-9a-fA-F]{16}$")
GEN_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9_.-]{0,95}$")
MANIFEST = "manifest.json"
CURRENT = "CURRENT"
LAYOUT_DIRS = ("runtime", "exchange", "snapshot")
PAYLOAD_DIRS = ("runtime", "exchange")
SPACE_MARGIN = 1 << 20


class CoopSaveError(Exception):
    pass


class CoopSaveRecovery(CoopSaveError):
    """旧联机档仍在，按启动器的存档恢复流程让玩家选择是否另开副本。"""


def validate_component(value: str, what: str) -> str:
    if not isinstance(value, str) or not COMPONENT_RE.match(value) or value in (".", ".."):
        raise CoopSaveError(f"{what} 不能用作本地路径片段：{value!r}")
    return value


def world_path(root, user_id: str, program_id: str, mode: str, world_id: str) -> Path:
    validate_component(user_id, "本地用户 ID")
    if not isinstance(program_id, str) or not PROGRAM_RE.match(program_id):
        raise CoopSaveError(f"程序号不是 16 位十六进制：{program_id!r}")
    validate_component(mode, "模式")
    if mode not in MODES:
        raise CoopSaveError(f"未知模式：{mode!r}")
    validate_component(world_id, "本地世界 ID")
    base = Path(root).resolve()
    path = base / "coop" / user_id / program_id.lower() / mode / world_id
    # 防止沿路符号链接把目标带出持久根
    cur = base
    for part in ("coop", user_id, program_id.lower(), mode, world_id):
        cur = cur / part
        if cur.is_symlink():
            raise CoopSaveError(f"联机存档路径含符号链接：{cur}")
    return path


def _walk_error(error):
    raise error


def _files_under(root: Path):
    if root.is_symlink():
        raise CoopSaveError(f"存档目录是符号链接：{root}")
    out = []
    for dirpath, dirnames, filenames in os.walk(root, onerror=_walk_error):
        dirnames.sort()
        for name in dirnames:
            sub = Path(dirpath) / name
            if sub.is_symlink():
                raise CoopSaveError(f"存档树里不允许符号链接：{sub.relative_to(root)}")
        for name in sorted(filenames):
            p = Path(dirpath) / name
            rel = p.relative_to(root).as_posix()
            if p.is_symlink():
                raise CoopSaveError(f"存档树里不允许符号链接：{rel}")
            out.append((rel, p))
    return out


def tree_digest(root: Path):
    """(文件数, 总字节, 摘要)。rel \\t size \\t sha256 \\n 排序后整体 sha256。"""
    root = Path(root)
    files = _files_under(root) if root.is_dir() else []
    h = hashlib.sha256()
    total = 0
    for rel, p in files:
        data = p.read_bytes()
        total += len(data)
        h.update(f"{rel}\t{len(data)}\t{hashlib.sha256(data).hexdigest()}\n".encode())
    return len(files), total, h.hexdigest()


def _fsync_dir(path: Path):
    try:
        fd = os.open(path, os.O_RDONLY)
    except OSError:
        return
    try:
        os.fsync(fd)
    except OSError:
        pass
    finally:
        os.close(fd)


def _write_atomic(path: Path, data: bytes):
    tmp = path.with_name(path.name + f".tmp-{os.getpid()}")
    with open(tmp, "wb") as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())
    os.replace(tmp, path)
    _fsync_dir(path.parent)


def _gen_name(world: Path) -> str:
    gens = world / "generations"
    n = 0
    while True:
        name = f"gen-{time.time_ns()}-{n}"
        if not (gens / name).exists() and not (gens / (".tmp-" + name)).exists():
            return name
        n += 1


def _copy_tree(src: Path, dst: Path):
    if src.is_symlink():
        raise CoopSaveError(f"源存档目录是符号链接：{src}")
    dst.mkdir(parents=True)
    for rel, sp in _files_under(src):
        dp = dst / rel
        dp.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(sp, dp)


def _manifest_of(gen_dir: Path):
    mf = gen_dir / MANIFEST
    if not mf.is_file():
        return None
    try:
        meta = json.loads(mf.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None
    if not isinstance(meta, dict) or meta.get("version") != 1:
        return None
    return meta


def payload_digest(gen_dir: Path):
    """整代可写内容（runtime + exchange）的文件数、总字节、整体摘要。"""
    gen_dir = Path(gen_dir)
    h = hashlib.sha256()
    nfiles = total = 0
    for name in PAYLOAD_DIRS:
        root = gen_dir / name
        if not root.is_dir():
            raise CoopSaveError(f"代里缺少 {name}/：{gen_dir}")
        for rel, p in _files_under(root):
            data = p.read_bytes()
            nfiles += 1
            total += len(data)
            h.update(f"{name}/{rel}\t{len(data)}\t{hashlib.sha256(data).hexdigest()}\n".encode())
    return nfiles, total, h.hexdigest()


def generation_valid(gen_dir: Path) -> bool:
    meta = _manifest_of(gen_dir)
    if not meta or not isinstance(meta.get("digest"), str):
        return False
    try:
        n, total, digest = payload_digest(gen_dir)
    except (OSError, CoopSaveError):
        return False
    return meta.get("files") == n and meta.get("bytes") == total and meta.get("digest") == digest


def _ensure_layout(world: Path):
    if world.is_symlink():
        raise CoopSaveError(f"世界目录是符号链接：{world}")
    for d in (world / "generations",):
        d.mkdir(parents=True, exist_ok=True)


def create_generation(world, source=None, *, now_ns: int | None = None) -> Path:
    """把 source（可选）复制成一代并写完清单；只写临时目录并原子改名为正式代，不切换 CURRENT。"""
    world = Path(world)
    _ensure_layout(world)
    src_raw = Path(source) if source is not None else None
    if src_raw is not None and src_raw.is_symlink():
        raise CoopSaveError(f"源存档目录是符号链接：{src_raw}")
    src = src_raw.resolve() if src_raw is not None else None
    if src is not None:
        if not src.is_dir():
            raise CoopSaveError(f"源存档目录不存在：{src}")
        wres = world.resolve()
        inside_gens = src.is_relative_to(wres / "generations")
        if src == wres or wres.is_relative_to(src) or (src.is_relative_to(wres) and not inside_gens):
            raise CoopSaveError("源存档目录和联机存档目录互相包含")
        try:
            if src.exists() and world.exists() and os.path.samefile(src, world):
                raise CoopSaveError("源存档目录就是联机存档目录")
        except OSError:
            pass
        expected = tree_digest(src)
        nbytes = expected[1]
        free = shutil.disk_usage(world).free
        if free < nbytes + SPACE_MARGIN:
            raise CoopSaveError(f"可用空间不足：需要 {nbytes + SPACE_MARGIN} 字节，剩余 {free} 字节")
    name = _gen_name(world)
    tmp = world / "generations" / (".tmp-" + name)
    final = world / "generations" / name
    try:
        tmp.mkdir(parents=True)
        (tmp / "runtime").mkdir()
        exchange = tmp / "exchange"
        if src is not None:
            _copy_tree(src, exchange)
            if tree_digest(exchange) != expected:
                raise CoopSaveError("单机存档副本不完整，请在存档写入结束后重试。")
        else:
            exchange.mkdir()
        (tmp / "snapshot").mkdir()
        nfiles, nbytes, digest = payload_digest(tmp)
        meta = {
            "version": 1,
            "name": name,
            "created_ns": int(now_ns if now_ns is not None else time.time_ns()),
            "files": nfiles,
            "bytes": nbytes,
            "digest": digest,
        }
        _write_atomic(tmp / MANIFEST, json.dumps(meta, sort_keys=True).encode())
        _fsync_dir(tmp)
        os.replace(tmp, final)
        _fsync_dir(world / "generations")
        return final
    except BaseException:
        # 崩溃 / 失败时临时目录留着供检查（不删），这里是正常异常路径也保留；调用方用 inspect 区分
        raise


def seal_generation(gen_dir, created_ns: int | None = None):
    """把一代的 runtime 现状重新写成清单（会话正常退出、提交新代之前用）。"""
    gen_dir = Path(gen_dir)
    if not (gen_dir / "runtime").is_dir() or not (gen_dir / "exchange").is_dir():
        raise CoopSaveError(f"代里缺少 runtime/ 或 exchange/：{gen_dir}")
    nfiles, nbytes, digest = payload_digest(gen_dir)
    old = _manifest_of(gen_dir) or {}
    meta = {
        "version": 1,
        "name": gen_dir.name,
        "created_ns": int(old.get("created_ns", created_ns if created_ns is not None else time.time_ns())),
        "files": nfiles,
        "bytes": nbytes,
        "digest": digest,
    }
    _write_atomic(gen_dir / MANIFEST, json.dumps(meta, sort_keys=True).encode())


def commit(world, gen_name: str, *, reseal: bool = False) -> Path:
    world = Path(world)
    if not isinstance(gen_name, str) or not GEN_RE.match(gen_name):
        raise CoopSaveError(f"代名不合法：{gen_name!r}")
    gen = world / "generations" / gen_name
    if reseal:
        cur = current(world)
        if cur is not None and cur.name == gen_name:
            raise CoopSaveError(f"不能重封当前已提交代：{gen_name}")
        seal_generation(gen)
    if not generation_valid(gen):
        raise CoopSaveError(f"这一代清单不完整或摘要不符，不能切换 CURRENT：{gen_name}")
    _write_atomic(world / CURRENT, (gen_name + "\n").encode())
    return gen


def current(world):
    """当前已提交代；CURRENT 缺失 / 损坏 / 清单不符 → None（不猜、不回退主档）。"""
    world = Path(world)
    cur = world / CURRENT
    if not cur.is_file():
        return None
    try:
        name = cur.read_text(encoding="utf-8").strip()
    except (OSError, UnicodeError):
        return None
    if not name or not GEN_RE.match(name):
        return None
    gen = world / "generations" / name
    return gen if generation_valid(gen) else None


def inspect(world):
    """报告当前状态，不修改任何文件：current、可恢复代、未提交临时副本、损坏代。"""
    world = Path(world)
    gens = world / "generations"
    recoverable, incomplete, broken = [], [], []
    if gens.is_dir():
        for p in sorted(gens.iterdir()):
            if p.name.startswith(".tmp-"):
                incomplete.append(p.name[len(".tmp-"):])
            elif p.is_dir() and generation_valid(p):
                recoverable.append(p.name)
            elif p.is_dir():
                broken.append(p.name)
    cur_file = world / CURRENT
    cur = current(world)
    return {
        "current": cur.name if cur else None,
        "current_file": cur_file.is_file(),
        "recoverable": recoverable,
        "incomplete": incomplete,
        "broken": broken,
    }


def open_generation(world, gen_name: str):
    world = Path(world)
    if not isinstance(gen_name, str) or not GEN_RE.match(gen_name):
        raise CoopSaveError(f"代名不合法：{gen_name!r}")
    gen = world / "generations" / gen_name
    if not generation_valid(gen):
        raise CoopSaveError(f"代不完整或不存在：{gen_name}")
    return {"runtime": gen / "runtime", "exchange": gen / "exchange", "snapshot": gen / "snapshot"}




def _create_child_generation(world: Path, parent_gen: Path) -> Path:
    _ensure_layout(world)
    name = _gen_name(world)
    tmp = world / "generations" / (".tmp-" + name)
    final = world / "generations" / name
    tmp.mkdir(parents=True)
    for d in ("runtime", "exchange"):
        _copy_tree(parent_gen / d, tmp / d)
    (tmp / "snapshot").mkdir()
    nfiles, nbytes, digest = payload_digest(tmp)
    parent = _manifest_of(parent_gen)
    if not parent or digest != parent.get("digest"):
        raise CoopSaveError("联机存档副本不完整，原进度已保留，请重试。")
    meta = {"version": 1, "name": name, "created_ns": time.time_ns(),
            "files": nfiles, "bytes": nbytes, "digest": digest}
    _write_atomic(tmp / MANIFEST, json.dumps(meta, sort_keys=True).encode())
    _fsync_dir(tmp)
    os.replace(tmp, final)
    _fsync_dir(world / "generations")
    return final


def prepare_session(root, user_id: str, program_id: str, mode: str, world_id: str, source=None, *, allow_restart=False):
    """启动一次联机会话：已有已提交代 → 复制整代（runtime+exchange）出新代；没有 → 以 source（None = 空）
    新建一代。返回可写的 runtime/exchange/snapshot 路径，此时 CURRENT 仍指旧的已提交代；正常退出后调用
    commit(world, 代名, reseal=True)。崩溃时 CURRENT 保留上一完整代，新代作为未提交副本留给 inspect 报告。
    不静默回退单机档。"""
    world = world_path(root, user_id, program_id, mode, world_id)
    cur = current(world)
    if cur is None and not allow_restart:
        # CURRENT 丢失时不能把已有代当成首次起局。复制中断只留下 .tmp-*，可以直接重试。
        gens = world / "generations"
        if (world / CURRENT).exists() or any(p.is_dir() for p in gens.glob("gen-*")):
            start = "从单机存档复制一份新副本" if source is not None else "从空白副本开始"
            raise CoopSaveRecovery(f"无法读取上次联机进度。选择“仍要启动”将{start}，正常退出后从新副本续玩。"
                                   "旧联机副本会保留，单机存档不受影响。")
    gen = _create_child_generation(world, cur) if cur is not None else create_generation(world, source)
    paths = open_generation(world, gen.name)
    paths["generation"] = gen.name
    paths["world"] = world
    paths["parent"] = cur.name if cur else None
    return paths


def clear_session_config(path):
    """删除本局固定的 session-coop.ini（收局/起局失败都调用）：房间码等只属于这一局，不留在世界目录。"""
    try:
        Path(path).unlink(missing_ok=True)
        return True
    except OSError:
        return False


def read_coop_ini(path):
    """读启动器写的 coop.ini（与 runtime/src/s2a_coop_config.c 同口径）：只认 enabled/peer/code/name，缺省关闭。"""
    out = {"enabled": False, "peer": "", "code": "", "name": ""}
    try:
        text = Path(path).read_text(encoding="utf-8")
    except OSError:
        return out
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line[0] in "#;" or "=" not in line:
            continue
        k, v = (x.strip() for x in line.split("=", 1))
        if k == "enabled":
            if v == "1":
                out["enabled"] = True
            elif v == "0":
                out["enabled"] = False
        elif k in ("peer", "code", "name"):
            out[k] = v
    return out

SESSION_CONFIG = "session-coop.ini"
MOD_DIR = "coop-mod"   # 合作联机 Mod 共享库随本局世界放这里（宿主的 mod 发现会扫世界根）

# 与 runtime/src/s2a_coop_config.c 的 (缺省, 上限) 对齐，所有下限均为 0。
ROOM_RULES = {
    "pvp": (1, 1), "world": (1, 1), "story": (1, 1), "liveworld": (0, 1), "lwhits": (1, 1),
    "revive": (0, 3), "respawn": (0, 2), "enemy_hp": (0, 400),
    "prog": (0, 1), "inv": (0, 1), "rupees": (0, 1), "hostsave": (0, 1),
}
RULE_DEFAULTS = {key: spec[0] for key, spec in ROOM_RULES.items()}


def room_rules(cfg):
    """启动器按 rules 传，直接调用可传同名顶层字段。只输出明确提供的整数键。"""
    rules = cfg.get("rules", {})
    if not isinstance(rules, dict) or rules.keys() - ROOM_RULES.keys() or rules.keys() & cfg.keys():
        raise CoopSaveError("联机房规格式不对。")
    out = {}
    for key, (_, limit) in ROOM_RULES.items():
        if key not in rules and key not in cfg:
            continue
        value = rules.get(key, cfg.get(key))
        if type(value) is not int or not 0 <= value <= limit:
            raise CoopSaveError(f"联机房规 {key} 应为 0 到 {limit} 之间的整数。")
        out[key] = value
    return out


def write_session_config(world, cfg):
    """把本次启动固定的联机配置写到世界根（不放进 generation，不进 manifest 备份）。
    运行时通过 S2A_COOP_CONFIG 只读这一份，避免起局后全局 coop.ini 被改。权限 0600。"""
    world = Path(world)
    lines = ["enabled=1"]
    if not isinstance(cfg.get("duel", False), bool):
        raise CoopSaveError("决斗开关格式不对。")
    if cfg.get("duel"):
        lines.append("duel=1")
    lines.extend(f"{key}={value}" for key, value in room_rules(cfg).items())
    for k in ("peer", "code", "name"):
        v = str(cfg.get(k, "") or "")
        if "\n" in v or "\r" in v:
            raise CoopSaveError(f"联机配置 {k} 不能含换行")
        lines.append(f"{k}={v}")
    path = world / SESSION_CONFIG
    _write_atomic(path, ("\n".join(lines) + "\n").encode("utf-8"))
    try:
        os.chmod(path, 0o600)
    except OSError:
        pass
    return path
