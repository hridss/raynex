#!/usr/bin/env python3
"""游戏进程宿主日志直取（不经 logcat）：android/native/logpull.c 的取用端。

有的机型 logd 对应用日志限速，整局吞掉游戏进程的行，测量 / 诊断看不到加载进度。游戏进程在本机抽象套接字
s2arm-log.<进程名> 上开了只读口（只认 adb shell 对端）：写一行十进制偏移，回日志文件从该偏移到当前末尾的字节。

用法：python3 android/tools/game_log_pull.py --serial <设备> --package <包名> --out <文件> [--interval 秒] [--until-exit]
  按 --interval 增量拉，追加写进 --out；游戏进程号变了（重起了一局）从头拉新文件并在 --out 里记一行分隔；
  --until-exit：进程没了就停（不带则一直跑到被杀）。
"""
import argparse
import socket
import subprocess
import sys
import time


def adb(serial, *args, timeout=30):
    return subprocess.run(['adb', '-s', serial, *args], capture_output=True, text=True, timeout=timeout)


def game_pid(serial, package):
    r = adb(serial, 'shell', 'pidof', package + ':game')
    return r.stdout.strip().split()[0] if r.returncode == 0 and r.stdout.strip() else ''


def fetch(port, offset, timeout=10):
    """连一次：发偏移，读到对端断开为止。回读到的字节（可能为空）。"""
    with socket.create_connection(('127.0.0.1', port), timeout=timeout) as s:
        s.sendall(f'{offset}\n'.encode())
        chunks = []
        while True:
            b = s.recv(1 << 16)
            if not b:
                break
            chunks.append(b)
    return b''.join(chunks)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--serial', required=True)
    ap.add_argument('--package', required=True, help='游戏包名，如 com.hrids.game.t0100f2c0115b6000')
    ap.add_argument('--out', required=True)
    ap.add_argument('--interval', type=float, default=5.0)
    ap.add_argument('--until-exit', action='store_true')
    a = ap.parse_args()
    name = 'localabstract:s2arm-log.' + a.package + ':game'
    port = int(adb(a.serial, 'forward', 'tcp:0', name).stdout.strip())
    pid, offset, seen_pid = '', 0, False
    try:
        with open(a.out, 'ab') as out:
            while True:
                now = game_pid(a.serial, a.package)
                if not now:
                    if a.until_exit and seen_pid:
                        break
                    time.sleep(a.interval)
                    continue
                if now != pid:   # 新的一局：日志是新文件，从头拉
                    pid, offset, seen_pid = now, 0, True
                    out.write(f'\n===== game_log_pull：游戏进程 {pid}（{time.strftime("%H:%M:%S")}）=====\n'.encode())
                try:
                    data = fetch(port, offset)
                except OSError as e:   # 游戏还没开口（会话日志未绑）或刚退出：下一轮再试
                    print(f'game_log_pull：{pid} 暂时连不上（{e}）', file=sys.stderr)
                    data = b''
                if data:
                    out.write(data)
                    out.flush()
                    offset += len(data)
                time.sleep(a.interval)
    finally:
        adb(a.serial, 'forward', '--remove', f'tcp:{port}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
