using System;

namespace S2A.Services.Online
{
    // 把 Nextendo 接到 Ryujinx 的 HLE 上（S2AHooks 字段；为空时 HLE 保持上游行为）。
    //
    // 只有 nextendo.json 里 enabled 打开时安装：离线玩家不碰网络、DNS 解析与 TLS 校验收到的仍是上游那份。
    // 服务器地址 / 证书 / 令牌全部由 S2A.Services.Online 提供，HLE 只负责在正确的时机调用。
    public static class NextendoHooks
    {
        private static bool _installed;

        public static void Install()
        {
            // 先恢复会话状态：未启用时导出给启动器的是「未启用」（0），不是「未登录」。
            NextendoSession.Initialize();

            NextendoConfig config = NextendoStore.Current;

            if (!config.Enabled)
            {
                return;
            }

            if (_installed)
            {
                return;
            }

            _installed = true;

            Ryujinx.HLE.S2AHooks.NextendoLinked = NextendoSession.IsLinked;
            Ryujinx.HLE.S2AHooks.NextendoPid = NextendoSession.Identity.Pid;
            Ryujinx.HLE.S2AHooks.NextendoResolve = static (host, programId) => NextendoDns.TryResolve(host, programId, out _);
            Ryujinx.HLE.S2AHooks.NextendoValidateCertificate = NextendoCertificates.Validate;
            Ryujinx.HLE.S2AHooks.NextendoIdToken = NextendoIdToken.Get;
            Ryujinx.HLE.S2AHooks.NextendoEnvironmentIdentifier = "lp1";

            NextendoEvents.Changed += static () =>
            {
                Ryujinx.HLE.S2AHooks.NextendoLinked = NextendoSession.IsLinked;
                Ryujinx.HLE.S2AHooks.NextendoPid = NextendoSession.Identity.Pid;
            };
        }
    }
}
