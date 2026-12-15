#!/bin/bash
# services/crash_summary.py：单测进程被信号打死时，把 .NET 崩溃报告里崩溃线程的栈打进门禁日志、删转储本体（12-08 --ro-rewrite-here rc=139 一次、日志无栈）。
#   夹具是手写的崩溃报告（.NET 10 crashreport.json 的字段：payload.threads[].crashed / native_thread_id / stack_frames[]，
#   托管帧 is_managed=true + filename + method_name，原生帧 native_module + unmanaged_name）。期望按格式手写：
#   ① 崩溃线程 0xa 两帧：托管帧写「dll!方法」、原生帧写「模块!符号」；另一线程 0xb 打栈顶第一个托管帧；转储本体删掉、报告留着；退出 0
#   ② 前缀对不上（别的专项的报告）→ 不打、退出 1；③ 报告坏 JSON → 打「读不了」、不中止、退出 0
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd); T=$(mktemp -d "${TMPDIR:-/tmp}/svc_crash_sum.XXXXXX"); trap 'rm -rf "$T"' EXIT
fails=0; ok() { echo "✓ $1"; }; bad() { echo "✗ $1"; fails=$((fails + 1)); }
cat > "$T/ro-rewrite-here.4242.crashreport.json" <<'J'
{"payload":{"protocol_version":"1.0.0","threads":[
 {"is_managed":"true","crashed":"true","native_thread_id":"0xa","stack_frames":[
  {"is_managed":"false","native_module":"libs2a_core.dylib","unmanaged_name":"s2a_nro_map","native_address":"0x10"},
  {"is_managed":"true","filename":"Ryujinx.HLE.dll","method_name":"Ryujinx.HLE.HOS.Services.Ro.IRoInterface.LoadNro(ServiceCtx)","native_address":"0x20"}]},
 {"is_managed":"true","crashed":"false","native_thread_id":"0xb","stack_frames":[
  {"is_managed":"false","native_module":"libsystem_kernel.dylib","unmanaged_name":"mach_msg2_trap","native_address":"0x30"},
  {"is_managed":"true","filename":"System.Private.CoreLib.dll","method_name":"System.Threading.Thread.Sleep(Int32)","native_address":"0x40"}]}]}}
J
: > "$T/ro-rewrite-here.4242"
got=$(python3 "$ROOT/services/crash_summary.py" "$T" ro-rewrite-here); rc=$?
want="    崩溃报告 ro-rewrite-here.4242.crashreport.json：线程 2 个
    崩溃线程 0xa（栈 2 帧，前 2 帧）：
      #0 libs2a_core.dylib!s2a_nro_map
      #1 Ryujinx.HLE.dll!Ryujinx.HLE.HOS.Services.Ro.IRoInterface.LoadNro(ServiceCtx)
    其余线程栈顶：
      0xb System.Private.CoreLib.dll!System.Threading.Thread.Sleep(Int32)"
if [ "$got" = "$want" ] && [ $rc = 0 ] && [ ! -e "$T/ro-rewrite-here.4242" ] && [ -f "$T/ro-rewrite-here.4242.crashreport.json" ]; then ok "① 崩溃线程栈 + 其余线程栈顶、转储本体删掉、报告留着"
else bad "① 期望「${want}」退出 0、转储删掉 → 真结果「${got}」退出 ${rc}、转储 $([ -e "$T/ro-rewrite-here.4242" ] && echo 还在 || echo 已删)"; fi
got=$(python3 "$ROOT/services/crash_summary.py" "$T" ro-rewrite); rc=$?
[ -z "$got" ] && [ $rc = 1 ] && ok "② 前缀对不上不打、退出 1" || bad "② 期望无输出退出 1 → 「${got}」退出 ${rc}"
echo '{"payload":' > "$T/main.7.crashreport.json"
got=$(python3 "$ROOT/services/crash_summary.py" "$T" main); rc=$?
[ "${got#    崩溃报告 main.7.crashreport.json 读不了：}" != "$got" ] && [ $rc = 0 ] && ok "③ 坏报告打「读不了」不中止" || bad "③ 期望「读不了」退出 0 → 「${got}」退出 ${rc}"
[ $fails = 0 ] && echo "✓ services_crash_summary：3 例全过" || { echo "✗ services_crash_summary：$fails 例不符"; exit 1; }
