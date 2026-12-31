using System;
using System.Net;
using System.Net.Sockets;
using System.Threading.Tasks;

namespace S2A.Services.Online
{
    // Nextendo 两个服务器角色的地址：NEX 服务器（所有被重定向的任天堂主机名）与 NAT 检测应答器（nncs）。
    //
    // 公开源里不写死任何基础设施地址：缺省按公开 DNS 名解析（nex.nextendo.network / nat.nextendo.network），
    //   缓存 10 分钟，解析失败时保留上次的好地址（30 秒后重试），没有可用地址时报解析失败。
    // 自建 / 本地测试：NEXTENDO_SERVER_IP / NEXTENDO_NAT_IP 直接给地址；NEXTENDO_SERVER_HOST / NEXTENDO_NAT_HOST 改名字。
    public static class NextendoServerAddress
    {
        public const string ServerEnvVar = "NEXTENDO_SERVER_IP";
        public const string NatEnvVar = "NEXTENDO_NAT_IP";
        public const string ServerHostEnvVar = "NEXTENDO_SERVER_HOST";
        public const string NatHostEnvVar = "NEXTENDO_NAT_HOST";

        private static readonly TimeSpan _ttl = TimeSpan.FromMinutes(10);
        private static readonly TimeSpan _retryAfterFailure = TimeSpan.FromSeconds(30);
        private static readonly TimeSpan _lookupTimeout = TimeSpan.FromSeconds(3);

        private sealed class Entry
        {
            public IPAddress Address;
            public DateTime Expires;
            public bool FromDns;
        }

        private static readonly System.Collections.Concurrent.ConcurrentDictionary<string, Entry> _cache = new();

        public static IPAddress Server => Get(ServerEnvVar);
        public static IPAddress Nat => Get(NatEnvVar);

        // envVar 只用于区分两个角色；其它值按服务器角色处理。
        public static IPAddress Get(string envVar)
        {
            if (IPAddress.TryParse(Environment.GetEnvironmentVariable(envVar), out IPAddress fromEnv))
            {
                return fromEnv;
            }

            bool nat = envVar == NatEnvVar;
            string host = Environment.GetEnvironmentVariable(nat ? NatHostEnvVar : ServerHostEnvVar);

            if (string.IsNullOrWhiteSpace(host))
            {
                NextendoConfig config = NextendoStore.Current;
                host = nat ? config.NatHost : config.ServerHost;
            }

            if (string.IsNullOrWhiteSpace(host))
            {
                host = nat ? NextendoConfig.DefaultNatHost : NextendoConfig.DefaultServerHost;
            }

            _cache.TryGetValue(host, out Entry entry);

            if (entry != null && entry.Expires > DateTime.UtcNow)
            {
                return entry.Address ?? throw new SocketException((int)SocketError.HostNotFound);
            }

            IPAddress resolved = Lookup(host);

            if (resolved != null)
            {
                _cache[host] = new Entry { Address = resolved, Expires = DateTime.UtcNow + _ttl, FromDns = true };

                return resolved;
            }

            IPAddress kept = entry?.FromDns == true ? entry.Address : null;

            _cache[host] = new Entry
            {
                Address = kept,
                Expires = DateTime.UtcNow + _retryAfterFailure,
                FromDns = entry?.FromDns == true,
            };

            return kept ?? throw new SocketException((int)SocketError.HostNotFound);
        }

        private static IPAddress Lookup(string host)
        {
            try
            {
                // Dns.GetHostAddressesAsync 自带超时的只有名字解析本身；外层再兜一次，避免启动线程被拖住。
                Task<IPAddress[]> lookup = Dns.GetHostAddressesAsync(host, AddressFamily.InterNetwork);

                if (!lookup.Wait(_lookupTimeout) || lookup.Result == null)
                {
                    return null;
                }

                foreach (IPAddress address in lookup.Result)
                {
                    if (!IPAddress.IsLoopback(address))
                    {
                        return address;
                    }
                }

                return null;
            }
            catch (Exception)
            {
                return null;
            }
        }
    }
}
