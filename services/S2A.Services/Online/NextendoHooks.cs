using System;
using System.Globalization;
using System.Threading;
using Ryujinx.HLE;
using Ryujinx.HLE.HOS.Services.Sockets.Bsd;

namespace S2A.Services.Online
{
    // 把 Nextendo 接到 Ryujinx 的 HLE 上（S2AHooks 字段；为空时 HLE 保持上游行为）。
    //
    // 只有 nextendo.json 里 enabled 打开时安装：离线玩家不碰网络、DNS 解析与 TLS 校验收到的仍是上游那份。
    // 服务器地址 / 证书 / 令牌全部由 S2A.Services.Online 提供，HLE 只负责在正确的时机调用。
    public static class NextendoHooks
    {
        private static readonly object _sync = new();
        private static Timer _monitor;
        private static long _generation;

        internal static bool CanUseInternet => IsOnline(NextendoStore.Current);

        private static bool IsOnline(NextendoConfig config) =>
            config.Enabled && config.Pid != 0 && !string.IsNullOrEmpty(config.NexToken) && !config.OnlineBlocked &&
            (string.IsNullOrEmpty(config.NexExpiry) ||
             (DateTimeOffset.TryParse(config.NexExpiry, CultureInfo.InvariantCulture,
                 DateTimeStyles.AssumeUniversal, out var expiry) && expiry > DateTimeOffset.UtcNow));

        internal static void Sync()
        {
            lock (_sync)
            {
                var config = NextendoStore.Current;
                bool online = IsOnline(config);
                var device = Host.Device;
                if (S2AHooks.NextendoNetwork is object old &&
                    (!online || config.Pid != S2AHooks.NextendoPid || config.Generation != _generation))
                {
                    if (device != null) device.Configuration.EnableInternetAccess = false;
                    S2AHooks.NextendoNetwork = null;
                    BsdContext.EndNextendoNetwork(old);
                }

                _generation = config.Generation;
                S2AHooks.NextendoPid = online ? config.Pid : 0;
                if (online) S2AHooks.NextendoNetwork ??= new object();
                if (device != null) device.Configuration.EnableInternetAccess = online;
            }
        }

        public static void Install()
        {
            NextendoSession.Initialize();
            if (NextendoStore.Current.Enabled)
            {
                S2AHooks.NextendoResolve = static (host, programId) => NextendoDns.TryResolve(host, programId, out _);
                S2AHooks.NextendoValidateCertificate = NextendoCertificates.Validate;
                S2AHooks.NextendoIdToken = NextendoIdToken.Get;
                S2AHooks.NextendoEnvironmentIdentifier = "lp1";
                NextendoEvents.Changed -= Sync;
                NextendoEvents.Changed += Sync;
                // 心跳相隔 90 秒。前台关开关和令牌自然过期均不产生本进程的 Changed 通知。
                _monitor ??= new Timer(static _ =>
                {
                    lock (_sync)
                    {
                        if (_monitor == null) return;
                        NextendoStore.ObserveAccount();
                        Sync();
                    }
                }, null, 1000, 1000);
            }
            Sync();
        }

        internal static void Stop()
        {
            NextendoSession.StopHeartbeat();
            lock (_sync)
            {
                _monitor?.Dispose();
                _monitor = null;
                NextendoEvents.Changed -= Sync;
                S2AHooks.NextendoNetwork = null;
                S2AHooks.NextendoPid = 0;
                S2AHooks.NextendoResolve = null;
                S2AHooks.NextendoValidateCertificate = null;
                S2AHooks.NextendoIdToken = null;
            }
        }
    }
}
