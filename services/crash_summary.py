#!/usr/bin/env python3
# 服务单测进程崩溃留栈（12-08：--ro-rewrite-here 在门禁里 rc=139 一次，日志里一行栈都没有，14 天 249 次门禁只此一次，堆局数复现不出来）。
#   services/test.sh 给每个单测进程开 .NET 自带的崩溃转储（DOTNET_DbgEnableMiniDump + DOTNET_EnableCrashReport，文件名 <前缀>.<进程号>）；
#   进程被信号打死时，这里读 <目录>/<前缀>.*.crashreport.json，把崩溃线程的栈（托管方法名 / 原生模块!符号）打进门禁日志，
#   其余线程各打栈顶第一个托管帧（看当时谁在干什么）。转储本体（几十 MB）读完就删，只留 .crashreport.json。
# 用法：crash_summary.py <目录> <前缀>   退出码 0 = 打出了至少一份；1 = 没有崩溃报告（.NET 没来得及写，例如被 SIGKILL）
import glob
import json
import os
import sys

MAX_FRAMES = 30


def frame_text(f):
    if f.get('is_managed') in ('true', True) and f.get('method_name'):
        return f"{f.get('filename', '?')}!{f['method_name']}"
    name = f.get('unmanaged_name') or f.get('native_address', '?')
    return f"{f.get('native_module', '?')}!{name}"


def top_managed(frames):
    for f in frames:
        if f.get('is_managed') in ('true', True) and f.get('method_name'):
            return frame_text(f)
    return frame_text(frames[0]) if frames else '（空栈）'


def summarize(path):
    with open(path, encoding='utf-8', errors='replace') as fh:
        threads = json.load(fh)['payload']['threads']
    crashed = [t for t in threads if t.get('crashed') in ('true', True)]
    lines = [f'    崩溃报告 {os.path.basename(path)}：线程 {len(threads)} 个']
    for t in crashed:
        frames = t.get('stack_frames', [])
        lines.append(f"    崩溃线程 {t.get('native_thread_id', '?')}（栈 {len(frames)} 帧，前 {min(len(frames), MAX_FRAMES)} 帧）：")
        lines += [f'      #{i} {frame_text(f)}' for i, f in enumerate(frames[:MAX_FRAMES])]
    if not crashed:
        lines.append('    报告里没有标为崩溃的线程')
    lines.append('    其余线程栈顶：')
    lines += [f"      {t.get('native_thread_id', '?')} {top_managed(t.get('stack_frames', []))}" for t in threads if t not in crashed]
    return lines


def main():
    if len(sys.argv) != 3:
        print('用法：crash_summary.py <目录> <前缀>', file=sys.stderr)
        return 2
    d, prefix = sys.argv[1], sys.argv[2]
    reports = sorted(glob.glob(os.path.join(glob.escape(d), glob.escape(prefix) + '.*.crashreport.json')))
    for r in reports:
        try:
            print('\n'.join(summarize(r)))
        except (OSError, ValueError, KeyError, TypeError) as e:
            print(f'    崩溃报告 {os.path.basename(r)} 读不了：{type(e).__name__} {e}')
        dump = r[:-len('.crashreport.json')]
        if os.path.isfile(dump):
            os.remove(dump)
    return 0 if reports else 1


if __name__ == '__main__':
    sys.exit(main())
