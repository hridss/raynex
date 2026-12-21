// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
using S2Arm.Launcher.Protocol;

/// <summary>Linux 平台层（EnvironmentProbe.Arguments 的 /bin/sh 那支）真起进程：Runtime/raynex_env.sh → cd 引擎 → python3 linuxenv.py。
/// 非 Windows 都跑（Linux 宿主就是这条路；Mac 上同一个 /bin/sh，测的是引号与变量展开）。路径里故意放中文、空格、&amp;、单引号和 $变量：
/// 用户路径只经环境变量进命令行，变量的值不会再被 shell 展开一遍。</summary>
internal static class UnixProbeCases
{
    public static async Task Run(Action<bool, string> check)
    {
        if (OperatingSystem.IsWindows())
        {
            Console.WriteLine("Unix process cases: NOT RUN (requires /bin/sh)");
            return;
        }
        var python = Environment.GetEnvironmentVariable("S2A_TEST_PYTHON") ?? "/usr/bin/python3";
        if (!File.Exists(python))
            throw new InvalidOperationException("Set S2A_TEST_PYTHON to an existing python3 for the Unix process cases.");
        var tempBase = Path.GetFullPath(Path.GetTempPath());
        var root = Path.Combine(tempBase, "s2arm-launcher-" + Guid.NewGuid().ToString("N"));
        var folder = Path.Combine(root, "中文 & spaces $S2A_TEST_MARKER it's");
        var engine = Path.Combine(folder, "Engine");
        var runtime = Path.Combine(folder, "Runtime");
        var script = Path.Combine(engine, "pack", "jobs", "linuxenv.py");
        var previousPython = Environment.GetEnvironmentVariable("S2A_TEST_PY_DIR");
        var previousMarker = Environment.GetEnvironmentVariable("S2A_TEST_MARKER");
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(script)!);
            Directory.CreateDirectory(runtime);
            Environment.SetEnvironmentVariable("S2A_TEST_PY_DIR", Path.GetDirectoryName(python));
            Environment.SetEnvironmentVariable("S2A_TEST_MARKER", "MUST_NOT_EXPAND");
            // 环境脚本只把测试用的 python3 所在目录放到 PATH 最前（同随包 raynex_env.sh 把 Runtime/python/bin 放前面）
            await File.WriteAllTextAsync(Path.Combine(runtime, "raynex_env.sh"), "export PATH=\"$S2A_TEST_PY_DIR:$PATH\"\n");
            var paths = new LauncherPaths(engine, runtime, Path.Combine(folder, "Shell"));
            check(!EnvironmentProbe.BundleIncomplete(paths), "Linux bundle check looks for Runtime/raynex_env.sh, not raynex_env.cmd");
            var start = EnvironmentProbe.StartInfo(paths, Path.Combine(folder, "request.json"));
            check(start.FileName == "/bin/sh" && start.Arguments.StartsWith("-c "), "non-Windows jobs run through /bin/sh -c, not cmd.exe");
            await File.WriteAllTextAsync(script, """
import argparse, json, os, sys
parser = argparse.ArgumentParser()
parser.add_argument('--json', action='store_true')
parser.add_argument('--request', required=True)
args = parser.parse_args()
with open(args.request, encoding='utf-8') as source:
    request = json.load(source)
assert set(request) == {'schema', 'shell', 'resources'} and request['schema'] == 1
assert os.path.realpath(os.getcwd()) == os.path.realpath(os.path.join(os.path.dirname(__file__), '..', '..')), 'cd into the engine'
assert 'MUST_NOT_EXPAND' not in os.getcwd() and '$S2A_TEST_MARKER' in os.getcwd(), 'a $VAR inside the path stays literal'
assert os.path.realpath(request['shell']) == os.path.realpath(os.path.join(os.path.dirname(os.getcwd()), 'Shell'))
print(json.dumps({'schema':1,'ready':True,'checks':[{'id':'host','name':'中文','status':'ok','message':'correct cwd','code':None,'action':None}]}, ensure_ascii=False))
print('separate stderr', file=sys.stderr)
print('request-file=' + args.request, file=sys.stderr)
""");
            using var deadline = new CancellationTokenSource(TimeSpan.FromSeconds(15));
            var output = await EnvironmentProbe.RunAsync(paths, deadline.Token);
            if (output.ExitCode != 0)
                throw new Exception($"Probe rc={output.ExitCode}: {output.StandardOutput}\n{output.StandardError}");
            check(output.StandardError.Contains("separate stderr"), "stdout/stderr and exit captured through /bin/sh");
            check(EnvironmentReport.Parse(output.StandardOutput, 0).Checks[0].Name == "中文",
                "UTF8 and literal special-character paths survive the raynex_env.sh wrapper");
            var requestFile = output.StandardError.Split('\n').Single(line => line.StartsWith("request-file="))[13..].TrimEnd('\r');
            check(!File.Exists(requestFile), "temporary request removed after probe");

            File.Delete(Path.Combine(runtime, "raynex_env.sh"));
            check(EnvironmentProbe.BundleIncomplete(paths), "missing Runtime/raynex_env.sh reads as an incomplete bundle");
            Console.WriteLine("Unix process cases: 6 assertions passed (synthetic backend, no device probe)");
        }
        finally
        {
            Environment.SetEnvironmentVariable("S2A_TEST_PY_DIR", previousPython);
            Environment.SetEnvironmentVariable("S2A_TEST_MARKER", previousMarker);
            var resolved = Path.GetFullPath(root);
            if (!resolved.StartsWith(tempBase.TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar, StringComparison.Ordinal))
                throw new InvalidOperationException("Test cleanup escaped temporary root.");
            if (Directory.Exists(resolved)) Directory.Delete(resolved, recursive: true);
        }
    }
}
