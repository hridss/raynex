using System;
using System.IO.Enumeration;
using System.Net;

namespace S2A.Services.Online
{
    // Nextendo 内置重定向规则：被模拟系统里的任天堂（及少数第三方）主机名指向 Nextendo 服务器，玩家不用改 hosts。
    //
    // 解析顺序（与 Nextendo 官方模拟器一致，见 wiki integration#ig-network）：
    //   ① 字面 IP 原样返回（在调用方 HLE 的解析器里做，不经过这里）；② hosts 文件精确项；③ 这里的规则；
    //   ④ hosts 文件通配项（最具体的优先）；⑤ 真实 DNS。
    // 规则按「最具体在前」排列：nncs2 的 NAT 检测主机与两台游戏服务器在通配规则之前，否则被 *.nintendo.net 吞掉。
    // 服务器地址不写死：NEXTENDO_SERVER_IP / NEXTENDO_NAT_IP 优先，否则运行期解析公开 DNS 名（见 NextendoServerAddress）。
    public static class NextendoDns
    {
        private static readonly (string Pattern, bool Nat)[] _builtin =
        {
            // NAT 检测（Pia 往两个不同公网地址的 10025/10125 发探测；两个地址必须不同，否则检测静默失败）
            ("nncs2-*.n.n.srv.nintendo.net", true),
            // 与 NAT 应答器同机的两台服务器：马 8 的 NEX、斯普拉遁 2 的 Pia 会合点
            ("g2b309e01-lp1.s.n.srv.nintendo.net", true),
            ("g2df33d01-lp1.p.srv.nintendo.net", true),

            // 任天堂命名空间：整个指到 NEX 服务器（TLS 由 SNI 分流）
            ("*.nintendo.net", false),
            ("*.nintendo.com", false),
            ("*.nintendowifi.net", false),
            ("*.nintendo.co.jp", false),

            // 第三方（支持的商业游戏自己的后端）
            ("demonware.net", false),
            ("*.demonware.net", false),
            ("nswitch.f13.illfonic.com", false),
            ("spring18.gosredirector.ea.com", false),
            ("pvzgw3prodapp-*.ea.com", false),
            ("public-ubiservices.ubi.com", false),
            ("public-ws-ubiservices.ubi.com", false),
            ("jd.ubisoft.com", false),
            ("phonescoring.jd.ubisoft.com", false),
            ("v2.phonescoring.jd.ubisoft.com", false),
            ("api.braincloudservers.com", false),
            ("na.ultimatechickenhorseserver.com", false),
            ("eu.ultimatechickenhorseserver.com", false),
            ("ap.ultimatechickenhorseserver.com", false),
        };

        // 登录了才重定向：只勾「启用」没登录时，游戏仍走上游的离线 DNS（否则会被指到 Nextendo 却没有 id_token，在线登录必失败）。
        public static bool IsEnabled => NextendoStore.Current.Enabled && NextendoSession.IsLinked;

        // 主机名是否被内置规则重定向（TLS 校验按它决定用 Nextendo 根证书还是系统根）。
        public static bool IsRedirected(string host)
        {
            if (!IsEnabled || string.IsNullOrEmpty(host) || IPAddress.TryParse(host, out _))
            {
                return false;
            }

            return MatchBuiltin(host.ToLowerInvariant(), out _);
        }

        // 内置规则解析：命中返回地址并给出规则；未命中返回 null（调用方继续走 hosts 通配 / 真实 DNS）。
        public static IPAddress TryResolve(string host, ulong programId, out string pattern)
        {
            pattern = null;

            if (!IsEnabled || string.IsNullOrEmpty(host))
            {
                return null;
            }

            string lower = host.ToLowerInvariant();

            if (!MatchBuiltin(lower, out pattern))
            {
                return null;
            }

            bool nat = pattern != null && IsNatPattern(pattern);

            return nat ? NextendoServerAddress.Nat : NextendoServerAddress.Server;
        }

        // 规则表里带「NAT」标记的项（nncs / 马 8 / 斯普拉遁 2 Pia）走第二个地址。
        private static bool IsNatPattern(string pattern)
        {
            return pattern.StartsWith("nncs", StringComparison.Ordinal) ||
                   pattern.StartsWith("g2b309e01", StringComparison.Ordinal) ||
                   pattern.StartsWith("g2df33d01", StringComparison.Ordinal);
        }

        private static bool MatchBuiltin(string lowerHost, out string pattern)
        {
            foreach ((string candidate, _) in _builtin)
            {
                if (FileSystemName.MatchesSimpleExpression(candidate, lowerHost))
                {
                    pattern = candidate;

                    return true;
                }
            }

            pattern = null;

            return false;
        }
    }
}
