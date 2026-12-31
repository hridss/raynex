// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
using System;
using System.IO;
using System.Text;
using System.Threading;
using System.Net;
using System.Net.Http;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using S2A.Services.Online;
using Ryujinx.HLE;
using Ryujinx.HLE.HOS.Services.Sockets.Bsd;
using Ryujinx.HLE.HOS.Services.Sockets.Bsd.Impl;
using Ryujinx.HLE.HOS.Services.Sockets.Bsd.Proxy;

namespace S2A.Services.Tests
{
    public static unsafe partial class Program
    {
        [SoloTest("--nextendo-core", Booted = true)]
        private static void NextendoCore()
        {
            NextendoDnsRedirectRules();
            NextendoIdTokenClaims();
            NextendoCertificateValidation();
            NextendoConfigEnvironment();
            NextendoSignInDisabledDoesNotStart();
        }

        [SoloTest("--nextendo-store", Booted = true)]
        private static void NextendoStoreWrites()
        {
            WriteNextendoConfig("""{"enabled":true,"pid":42,"generation":1,"nexToken":"synthetic"}""");
            NextendoStore.Reload();
            WriteNextendoConfig("""{"enabled":false,"pid":42,"generation":1,"nexToken":"synthetic"}""");
            NextendoSession.SignOutAsync().GetAwaiter().GetResult();
            NextendoStore.Reload();
            Check("退出保留另一进程已关闭的开关", false, NextendoStore.Current.Enabled);

            WriteNextendoConfig("""{"enabled":true,"pid":42,"generation":3,"nexToken":"synthetic"}""");
            NextendoStore.Reload();
            WriteNextendoConfig("""{"enabled":true,"pid":77,"generation":4,"nexToken":"replacement"}""");
            try { NextendoSession.SignOutAsync().GetAwaiter().GetResult(); }
            catch (IOException) { }
            NextendoStore.Reload();
            Check("旧会话不能覆盖新账号", 77UL, NextendoStore.Current.Pid);
        }

        // Python lockf 与 Android FileChannel 都锁第一个字节。Android 联测传入已编译的 Java 用例目录。
        [SoloTest("--nextendo-transaction")]
        private static int NextendoTransaction()
        {
            var dir = Directory.CreateTempSubdirectory("nextendo-transaction-");
            try
            {
                string file = Path.Combine(dir.FullName, "nextendo.json");
                Environment.SetEnvironmentVariable("NEXTENDO_CONFIG", file);
                Environment.SetEnvironmentVariable("NEXTENDO_ENABLED", null);
                File.WriteAllText(file, """{"enabled":true,"pid":42,"generation":2,"nexToken":"synthetic"}""");
                NextendoStore.Reload();
                var before = NextendoStore.Current;
                string? classes = Environment.GetEnvironmentVariable("S2A_NEXTENDO_TEST_CLASSES");
                using var child = new System.Diagnostics.Process();
                child.StartInfo = classes != null
                    ? new System.Diagnostics.ProcessStartInfo("java")
                    {
                        ArgumentList = { "-cp", classes, "com.hrids.android.NextendoSettingsTest", file },
                    }
                    : new System.Diagnostics.ProcessStartInfo("python3")
                    {
                        ArgumentList = { "-c", """
                            import fcntl, json, pathlib, sys, time
                            path = pathlib.Path(sys.argv[1])
                            with open(str(path) + ".lock", "a+b") as lock:
                                fcntl.lockf(lock, fcntl.LOCK_EX, 1)
                                data = json.loads(path.read_text())
                                print("locked", flush=True)
                                time.sleep(0.25)
                                data["enabled"] = False
                                path.write_text(json.dumps(data))
                            """, file },
                    };
                child.StartInfo.UseShellExecute = false;
                child.StartInfo.RedirectStandardOutput = true;
                child.Start();
                if (child.StandardOutput.ReadLine() != "locked") return 1;
                int count = classes == null ? 1 : 128;
                for (int i = 0; i < count; i++)
                    NextendoStore.Update(before, latest => latest.Username = $"round-{i}");
                if (!child.WaitForExit(15000) || child.ExitCode != 0) return 1;
                NextendoStore.Reload();
                if (NextendoStore.Current.Enabled || NextendoStore.Current.Username != $"round-{count - 1}")
                {
                    Console.Error.WriteLine("Nextendo transaction lost a concurrent write");
                    return 1;
                }
                return 0;
            }
            finally { dir.Delete(true); }
        }

        // 不启动 Host，不需要账号。移动端开关只能在可合并的配置上写入。
        [SoloTest("--nextendo-settings")]
        private static int NextendoSettingsWrites()
        {
            var dir = Directory.CreateTempSubdirectory("nextendo-settings-");
            try
            {
                string file = Path.Combine(dir.FullName, "nextendo.json");
                Environment.SetEnvironmentVariable("NEXTENDO_CONFIG", file);
                Environment.SetEnvironmentVariable("NEXTENDO_ENABLED", null);
                Environment.SetEnvironmentVariable("NEXTENDO_SERVER_HOST", null);
                delegate* unmanaged<int, int> setEnabled = &NextendoExports.SetEnabled;
                int failures = 0;
                void Expect(bool value, string label)
                {
                    Console.WriteLine($"{(value ? "✓" : "✗")} {label}");
                    if (!value) failures++;
                }

                Expect(setEnabled(1) == 1 && File.Exists(file), "首次启用创建配置");
                NextendoStore.Reload();
                Expect(NextendoStore.Current.Enabled, "重新读取开关");
                foreach (string damaged in new[] { "{", "[]", """{"generation":"bad"}""",
                    """{"generation":9223372036854775808}""", """{"pid":-1}""" })
                {
                    File.WriteAllText(file, damaged);
                    NextendoStore.Reload();
                    Expect(setEnabled(1) == 0 && File.ReadAllText(file) == damaged, $"保留不可合并的原文件 {damaged}");
                }
                File.WriteAllText(file, """{"Enabled":true,"Generation":"7","Pid":"0","serverHost":"example.invalid"}""");
                NextendoStore.Reload();
                Expect(setEnabled(0) == 1, "恢复有效配置后可再次保存");
                NextendoStore.Reload();
                var saved = NextendoStore.Current;
                Expect(!saved.Enabled && saved.Generation == 7 && saved.ServerHost == "example.invalid",
                    "保留旧格式的版本号和其他设置");
                return failures == 0 ? 0 : 1;
            }
            finally { dir.Delete(true); }
        }

        // iOS 和鸿蒙打开设置时尚未 Host.Boot。通过同一组 C ABI 读写沙箱里的配置。
        [SoloTest("--nextendo-mobile")]
        private static int NextendoMobile()
        {
            var dir = Directory.CreateTempSubdirectory("nextendo-mobile-");
            try
            {
                string file = Path.Combine(dir.FullName, "nextendo.json");
                Environment.SetEnvironmentVariable("NEXTENDO_CONFIG", file);
                Environment.SetEnvironmentVariable("NEXTENDO_ENABLED", null);
                Environment.SetEnvironmentVariable("NEXTENDO_API", "http://127.0.0.1:0");
                delegate* unmanaged<int> status = &NextendoExports.Status;
                delegate* unmanaged<byte*> account = &NextendoExports.AccountJson;
                void Expect(bool value, string description)
                {
                    if (!value) throw new InvalidOperationException(description);
                    Console.WriteLine($"✓ {description}");
                }

                Expect(status() == 0 && !File.Exists(file), "首次打开未启用，不创建空账号");
                File.WriteAllText(file, """{"enabled":true,"pid":42,"generation":2,"nexToken":"synthetic"}""");
                NextendoStore.Reload();
                Expect(status() == 3 && account() != null, "启动游戏前能读回已登录身份");
                delegate* unmanaged<int, int> enable = &NextendoExports.SetEnabled;
                delegate* unmanaged<int> signOut = &NextendoExports.SignOut;
                delegate* unmanaged<int> signIn = &NextendoExports.SignInStartHeadless;
                delegate* unmanaged<void> cancel = &NextendoExports.CancelSignIn;
                Expect(enable(0) == 1 && status() == 0 && account() == null, "关闭后不向游戏提供登录身份");
                NextendoStore.Reload();
                Expect(!NextendoStore.Current.Enabled && NextendoStore.Current.Pid == 42, "关闭后保留身份");
                Expect(enable(1) == 1 && status() == 3, "重新启用恢复身份");
                signOut();
                Expect(SpinWait.SpinUntil(() => NextendoSession.SettingsState == NextendoSignInState.SignedOut, 3000),
                    "异步退出完成");
                NextendoStore.Reload();
                Expect(NextendoStore.Current.Generation == 3 && account() == null, "退出后磁盘身份已清除");
                for (int i = 0; i < 2; i++)
                {
                    Expect(signIn() == 1 && signIn() == 0, "一次只有一个回环监听");
                    Expect(SpinWait.SpinUntil(() => NextendoSession.SignInUrl.Length > 0, 3000), "授权地址就绪");
                    cancel();
                    Expect(SpinWait.SpinUntil(() => NextendoSession.SettingsState == NextendoSignInState.SignedOut &&
                        NextendoSession.SignInUrl.Length == 0, 3000), "取消授权释放回环监听，允许重试");
                }
                // 用真实回环监听和合成服务走完授权、身份、游戏令牌三次请求。不会打开浏览器。
                using var server = new TcpListener(IPAddress.Loopback, 0);
                server.Start();
                int port = ((IPEndPoint)server.LocalEndpoint).Port;
                Environment.SetEnvironmentVariable("NEXTENDO_API", $"http://127.0.0.1:{port}");
                NextendoStore.Reload();
                Expect(signIn() == 1 && SpinWait.SpinUntil(() => NextendoSession.SignInUrl.Length > 0, 3000),
                    "重新发起登录");
                var uri = new Uri(NextendoSession.SignInUrl);
                string Param(string key) => Uri.UnescapeDataString(
                    Array.Find(uri.Query[1..].Split('&'), item => item.StartsWith(key + "=", StringComparison.Ordinal))![(key.Length + 1)..]);
                using var http = new HttpClient(new HttpClientHandler { UseProxy = false }) { Timeout = TimeSpan.FromSeconds(5) };
                string page = http.GetStringAsync(Param("redirect_uri") + "?code=synthetic&state=" + Param("state")).GetAwaiter().GetResult();
                Expect(page.Contains("已收到授权") && status() == 2 && account() == null, "回调到达不等于已登录");

                void ReplyTo(string path, string body)
                {
                    using var client = server.AcceptTcpClientAsync().WaitAsync(TimeSpan.FromSeconds(5)).GetAwaiter().GetResult();
                    using var stream = client.GetStream();
                    stream.ReadTimeout = 3000;
                    using var reader = new StreamReader(stream, Encoding.ASCII);
                    Expect(reader.ReadLine()?.Contains(" " + path + " ") == true, path);
                    int length = 0;
                    while (reader.ReadLine() is { Length: > 0 } header)
                        if (header.StartsWith("Content-Length:", StringComparison.OrdinalIgnoreCase)) length = int.Parse(header[15..]);
                    if (length > 0) reader.ReadBlock(new char[length], 0, length);
                    stream.Write(Encoding.ASCII.GetBytes($"HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: {body.Length}\r\nConnection: close\r\n\r\n{body}"));
                }
                ReplyTo("/api/oauth/token", """{"access_token":"synthetic","refresh_token":"synthetic","expires_in":3600}""");
                ReplyTo("/api/me", """{"account":{"username":"fixture"}}""");
                ReplyTo("/api/nex-token", """{"pid":77,"nex_token":"synthetic","expires_in":7200}""");
                Expect(SpinWait.SpinUntil(() => NextendoSession.SettingsState == NextendoSignInState.SignedIn, 3000),
                    "交换完成才显示已登录");
                NextendoSession.StopHeartbeat();
                NextendoStore.Reload();
                Expect(NextendoStore.Current is { Enabled: true, Pid: 77, Generation: 4, Username: "fixture" },
                    "新账号已落盘且登录只提交一次");
                var summary = System.Runtime.InteropServices.Marshal.PtrToStringUTF8((IntPtr)account())!;
                Expect(summary.Contains("fixture") && !summary.Contains("synthetic"), "账号界面不返回令牌");
                return 0;
            }
            finally { dir.Delete(true); }
        }

        [SoloTest("--nextendo-stale", Booted = true)]
        private static void NextendoStaleResponse()
        {
            using var server = new TcpListener(System.Net.IPAddress.Loopback, 0);
            server.Start();
            int port = ((System.Net.IPEndPoint)server.LocalEndpoint).Port;
            WriteNextendoConfig("""{"enabled":true,"pid":42,"generation":3,"nexToken":"synthetic"}""");
            WithNextendoEnvironment(() =>
            {
                var pending = NextendoSession.CheckAccountStateAsync(NextendoStore.Current);
                // 账号状态查询在服务器端等待。此时玩家已退出并重新登录。
                void Answer(string body, bool replace)
                {
                    using var client = server.AcceptTcpClientAsync().WaitAsync(TimeSpan.FromSeconds(5)).GetAwaiter().GetResult();
                    var stream = client.GetStream();
                    stream.ReadTimeout = 3000;
                    using var reader = new StreamReader(stream);
                    string? request = reader.ReadLine();
                    while (!string.IsNullOrEmpty(reader.ReadLine())) { }
                    if (replace)
                    {
                        Check("收到账号状态查询", true, request?.StartsWith("GET /api/session-status ") == true);
                        WriteNextendoConfig("""{"enabled":true,"pid":77,"generation":5,"nexToken":"replacement"}""");
                        NextendoStore.Reload();
                    }
                    stream.Write(Encoding.ASCII.GetBytes($"HTTP/1.1 200 OK\r\nContent-Length: {body.Length}\r\nConnection: close\r\n\r\n{body}"));
                }
                Answer("""{"revoked":true}""", true);
                pending.WaitAsync(TimeSpan.FromSeconds(5)).GetAwaiter().GetResult();
                NextendoStore.Reload();
                Check("旧账号的撤销回复不能退出新账号", 77UL, NextendoStore.Current.Pid);
            }, ("NEXTENDO_API", $"http://127.0.0.1:{port}"));
        }

        private static void PrepareNextendoColdBoot(string data)
        {
            Directory.CreateDirectory(data);
            Environment.SetEnvironmentVariable("NEXTENDO_ENABLED", null);
            Environment.SetEnvironmentVariable("NEXTENDO_API", "http://127.0.0.1:0");
            string path = Path.Combine(data, "nextendo.json");
            Environment.SetEnvironmentVariable("NEXTENDO_CONFIG", path);
            File.WriteAllText(path, """{"enabled":true,"generation":2,"pid":42,"nexToken":"synthetic"}""");
        }

        private static void CheckNifm(uint sm, bool online)
        {
            uint nif = Call(sm, Msg.Cmif(1, Name8("nifm:u"))).Move[0];
            Msg create = Msg.Cmif(5, Bytes(0UL));
            create.SendPid = true;
            uint general = Call(nif, create).Move[0];
            uint request = Call(general, Msg.Cmif(4, Bytes(1u))).Move[0];
            Check("NIFM Submit", 0u, (uint)Call(request, Msg.Cmif(4)).Result);
            // IRequest 只看 HLE 权限。离线提交先 OnHold，再 Error；连接状态还需宿主有可用网卡。
            Check("NIFM 第一次请求状态", online ? 3 : 2, *(int*)Call(request, Msg.Cmif(0)).Data);
            Check("NIFM 第二次请求状态", online ? 3 : 1, *(int*)Call(request, Msg.Cmif(0)).Data);
            Check("NIFM GetResult", online ? 0u : 0xE06Eu, (uint)Call(request, Msg.Cmif(1)).Result);
            Reply status = Call(general, Msg.Cmif(18));
            bool connected = online && NetworkInterface.GetIsNetworkAvailable();
            Check($"NIFM 18 online={online}", connected ? 0u : (300u << 9) | 110u, (uint)status.Result);
            if (connected)
                Check("NIFM Wi-Fi / strength / connected", "010304", Convert.ToHexString(new ReadOnlySpan<byte>(status.Data, 3)));
        }

        [SoloTest("--nextendo-cold", Booted = true)]
        private static void NextendoColdBoot()
        {
            uint sm = SmSession();
            Check("冷启恢复已绑定账号", 42UL, S2AHooks.NextendoPid);
            CheckNifm(sm, true);
            File.WriteAllText(NextendoStore.FilePath, """{"enabled":false,"generation":2,"pid":42,"nexToken":"synthetic"}""");
            Check("另一进程关闭后游戏停止联网", true, SpinWait.SpinUntil(() => !S2AHooks.NextendoLinked, 3500));
            CheckNifm(sm, false);
        }

        [SoloTest("--nextendo-ipc", Booted = true)]
        private static void NextendoIpc()
        {
            uint sm = SmSession();
            uint dns = Call(sm, Msg.Cmif(1, Name8("sfdnsres"))).Move[0];
            uint bsd = Call(sm, Msg.Cmif(1, Name8("bsd:u"))).Move[0];
            Msg register = Msg.Cmif(0, new byte[0x30]);
            register.SendPid = true;
            register.Copy.Add(0xFFFF8001);
            Call(bsd, register);

            void SocketKind(bool online)
            {
                foreach (uint cmd in new uint[] { 2, 3 })
                {
                    Reply reply = Call(bsd, Msg.Cmif(cmd, Bytes(2, 2, 17)));
                    int fd = *(int*)reply.Data;
                    var socket = (ManagedSocket)BsdContext.GetContext(FakeNative.GamePid)!.RetrieveSocket(fd)!;
                    Check($"Nextendo BSD {cmd} online={online}", online ? typeof(DefaultSocket) : typeof(OfflineSocket), socket.Socket.GetType());
                    Call(bsd, Msg.Cmif(26, Bytes(fd)));
                }
            }

            void Resolve(string name, bool allowed, byte last = 1)
            {
                foreach (uint cmd in new uint[] { 2, 6, 10, 12 })
                {
                    byte[] input = Encoding.ASCII.GetBytes(name + "\0");
                    byte* buf = _game + 0x3000;
                    new Span<byte>(buf, 0x2000).Clear();
                    input.CopyTo(new Span<byte>(buf, input.Length));
                    Msg m = Msg.Cmif(cmd, new byte[0x18]);
                    m.SendPid = true;
                    m.A.Add(((ulong)buf, (ulong)input.Length));
                    if (cmd is 6 or 12)
                    {
                        m.A.Add(((ulong)(buf + 0x100), 1));
                        m.A.Add(((ulong)(buf + 0x200), 0x40));
                    }
                    if (cmd >= 10) m.A.Add(((ulong)(buf + 0x300), 0x10));
                    m.B.Add(((ulong)(buf + 0x1000), 0x1000));
                    Reply r = Call(dns, m);
                    int* data = (int*)r.Data;
                    int size = data[cmd >= 10 ? 0 : 2];
                    int netdb = data[cmd >= 10 ? 2 : 0];
                    Check($"Nextendo DNS {cmd} {name}", true, r.Result == 0 &&
                        (allowed ? netdb == 0 && data[1] == 0 && size > 0 : netdb != 0 && size == 0));
                    // hostent 的最后一个 IPv4，或 addrinfo 的 24 字节头与 sockaddr_in 前四字节之后。
                    if (allowed && size > 0)
                    {
                        int offset = cmd is 2 or 10 ? size - 4 : 28;
                        Check($"DNS {cmd} 返回 IPv4 {name}", true, offset >= 0 && offset + 4 <= size &&
                            new ReadOnlySpan<byte>(buf + 0x1000 + offset, 4).SequenceEqual(new byte[] { last, 2, 0, 192 }));
                    }
                }
            }

            // 在空账号上安装生产钩子，以变更通知模拟登录，避免启动真实心跳。
            const string nex = "g2b309e01-lp1.s.n.srv.nintendo.net";
            WriteNextendoConfig("{\"enabled\":true}");
            WithNextendoEnvironment(() =>
            {
                NextendoHooks.Install();
                CheckNifm(sm, false);
                SocketKind(false);
                Resolve(nex, false);
                void Publish(bool blocked = false, int validMs = 60000, bool enabled = true)
                {
                    string expiry = DateTime.UtcNow.AddMilliseconds(validMs).ToString("O");
                    WriteNextendoConfig($$"""{"enabled":{{(enabled ? "true" : "false")}},"pid":42,"nexToken":"synthetic","onlineBlocked":{{(blocked ? "true" : "false")}},"nexExpiry":"{{expiry}}"}""");
                    NextendoStore.Reload();
                    NextendoEvents.RaiseChanged();
                }
                Publish();
                Check("登录后可联网", true, Host.Device.Configuration.EnableInternetAccess);
                SocketKind(true);
                foreach (string name in new[] { "api.nintendo.com", nex, "g2df33d01-lp1.p.srv.nintendo.net", "sample-lp1.lp1.t.npln.srv.nintendo.net" })
                    Resolve(name, true, name.StartsWith("g2", StringComparison.Ordinal) ? (byte)2 : (byte)1);
                CheckNifm(sm, true);
                Check("非目标域名不被接管", true, NextendoDns.TryResolve("unrelated.invalid", 0, out _) == null);
                Check("数字地址不被接管", true, NextendoDns.TryResolve("127.0.0.1", 0, out _) == null);
                var table = BsdContext.GetContext(FakeNative.GamePid)!;
                int live = *(int*)Call(bsd, Msg.Cmif(2, Bytes(2, 2, 17))).Data;
                using var peer = new UdpClient(new System.Net.IPEndPoint(System.Net.IPAddress.Loopback, 0));
                var udp = ((DefaultSocket)((ManagedSocket)table.RetrieveSocket(live)!).Socket).BaseSocket;
                udp.Connect(peer.Client.LocalEndPoint!);
                udp.Send(new byte[] { 17 });
                peer.Client.ReceiveTimeout = 2000;
                Check("已连接 UDP 回环收发", 1, peer.Client.Receive(new byte[1]));
                var saved = S2AHooks.NextendoResolve;
                try
                {
                    S2AHooks.NextendoResolve = (_, _) => throw new SocketException((int)SocketError.HostNotFound);
                    Resolve(nex, false);
                    S2AHooks.NextendoResolve = null;
                    Resolve(nex, false);
                }
                finally { S2AHooks.NextendoResolve = saved; }
                Publish(blocked: true);
                Check("服务拒绝后离线", false, Host.Device.Configuration.EnableInternetAccess);
                CheckNifm(sm, false);
                Check("拒绝后释放旧账号已连接 socket", true, udp.SafeHandle.IsClosed);
                Publish(validMs: 250);
                Check("令牌过期前恢复联网", true, Host.Device.Configuration.EnableInternetAccess);
                Check("无需额外通知也能在令牌过期后离线", true, SpinWait.SpinUntil(() => !Host.Device.Configuration.EnableInternetAccess, 3500));
                Publish(enabled: false);
                Check("关闭后离线", false, Host.Device.Configuration.EnableInternetAccess);
                WriteNextendoConfig("""{"enabled":true}""");
                NextendoStore.Reload();
                NextendoEvents.RaiseChanged();
                SocketKind(false);
                Resolve(nex, false);
            }, ("NEXTENDO_SERVER_IP", "192.0.2.1"), ("NEXTENDO_NAT_IP", "192.0.2.2"));
        }
    }
}
