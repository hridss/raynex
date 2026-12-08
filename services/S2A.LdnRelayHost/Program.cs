// 独立中继宿主：公网 / VPS 上的 RyuLDN 中继（S2A.Services.LdnRelay 原样复用），不启动模拟器、不读游戏。
//
// 用法：
//   S2A.LdnRelayHost [--listen 地址] [--port 端口]
//     --listen 监听地址，缺省 0.0.0.0（公网上别的玩家要连得进来）
//     --port   端口，缺省 30456（= Ryujinx LanPlayPort，客户端 RyuLDN 客户端据 S2A_LDN_SERVER 连这个端口）
//   环境变量（命令行优先）：S2A_LDN_LISTEN 监听地址、S2A_LDN_PORT 端口
//
// 玩家侧：所有玩家把 S2A_LDN_SERVER（安卓「本地无线 (LDN)」手动客户端）设成这台服务器的公网 IPv4，端口固定 30456。
// 只转发游戏 socket 数据、按虚拟 IP 在房间内隔离（协议与 LdnRelay 相同），服务器不解析、不存盘游戏数据。
using System;
using System.Globalization;
using System.Net;
using System.Net.Sockets;
using System.Runtime.InteropServices;
using System.Threading;

namespace S2A.LdnRelayHost
{
    public static class Program
    {
        private const int DefaultPort = 30456;

        public static int Main(string[] args)
        {
            string listen = Environment.GetEnvironmentVariable("S2A_LDN_LISTEN");
            int port = DefaultPort;
            string portEnv = Environment.GetEnvironmentVariable("S2A_LDN_PORT");
            if (!string.IsNullOrEmpty(portEnv) && !int.TryParse(portEnv, NumberStyles.None, CultureInfo.InvariantCulture, out port))
            {
                Console.Error.WriteLine($"[中继宿主] S2A_LDN_PORT 不是整数：{portEnv}");
                return 2;
            }

            for (int i = 0; i < args.Length; i++)
            {
                string key = args[i];
                string value = i + 1 < args.Length ? args[i + 1] : null;
                switch (key)
                {
                    case "--listen":
                        if (value == null) return Usage("--listen 缺地址");
                        listen = value;
                        i++;
                        break;
                    case "--port":
                        if (value == null || !int.TryParse(value, NumberStyles.None, CultureInfo.InvariantCulture, out port)) return Usage($"--port 不是整数：{value}");
                        i++;
                        break;
                    default:
                        return Usage($"不认识的参数：{key}");
                }
            }

            if (port < 1 || port > ushort.MaxValue) return Usage($"端口越界：{port}（1–65535）");

            listen ??= "0.0.0.0";
            if (!IPAddress.TryParse(listen, out IPAddress address) || address.AddressFamily != AddressFamily.InterNetwork)
            {
                return Usage($"--listen 不是 IPv4 地址：{listen}");
            }

            S2A.Services.LdnRelay relay = S2A.Services.LdnRelay.TryHost(address, port);
            if (relay == null)
            {
                Console.Error.WriteLine($"[中继宿主] {address}:{port} 托管失败：端口已被别的进程占用");
                return 1;
            }

            Console.Error.WriteLine($"[中继宿主] 中继在 {address}:{port} 运行（玩家 S2A_LDN_SERVER 设成本机公网 IPv4，端口 {port}）");

            using ManualResetEventSlim stop = new(false);
            Console.CancelKeyPress += (_, e) => { e.Cancel = true; stop.Set(); };
            using PosixSignalRegistration sigterm = PosixSignalRegistration.Create(PosixSignal.SIGTERM, _ => stop.Set());
            try
            {
                stop.Wait();
            }
            finally
            {
                Console.Error.WriteLine("[中继宿主] 收到停止信号，断开全部连接");
                relay.Dispose();
            }
            return 0;
        }

        private static int Usage(string why)
        {
            Console.Error.WriteLine($"[中继宿主] {why}");
            Console.Error.WriteLine("用法：S2A.LdnRelayHost [--listen 0.0.0.0] [--port 30456]");
            return 2;
        }
    }
}
