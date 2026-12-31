using Ryujinx.Common.Logging;
using Ryujinx.HLE.HOS.Services.Sockets.Nsd;
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.IO;
using System.IO.Enumeration;
using System.Net;

namespace Ryujinx.HLE.HOS.Services.Sockets.Sfdnsres.Proxy
{
    class DnsMitmResolver
    {
        private const string HostsFilePath = "/atmosphere/hosts/default.txt";

        private static DnsMitmResolver _instance;
        public static DnsMitmResolver Instance => _instance ??= new DnsMitmResolver();

        // [Nextendo] 反向表：IP -> 最近一次重定向到它的主机名。游戏按 IP 开 TLS（没有设主机名）时，用它把原始主机名补成 SNI，
        //   SNI 路由器才能把连接分到正确的后端（wiki integration#ig-network）。
        public static readonly ConcurrentDictionary<string, string> LastHostForIp = new();

        private readonly Dictionary<string, IPAddress> _mitmHostEntries = new(StringComparer.OrdinalIgnoreCase);

        public void ReloadEntries(ServiceCtx context)
        {
            string sdPath = FileSystem.VirtualFileSystem.GetSdCardPath();
            string filePath = FileSystem.VirtualFileSystem.GetFullPath(sdPath, HostsFilePath);

            _mitmHostEntries.Clear();

            if (File.Exists(filePath))
            {
                using FileStream fileStream = File.Open(filePath, FileMode.Open, FileAccess.Read);
                using StreamReader reader = new(fileStream);

                while (!reader.EndOfStream)
                {
                    string line = reader.ReadLine();

                    if (line == null)
                    {
                        break;
                    }

                    // Ignore comments and empty lines
                    if (line.StartsWith('#') || line.Trim().Length == 0)
                    {
                        continue;
                    }

                    string[] entry = line.Split([' ', '\t'], StringSplitOptions.TrimEntries | StringSplitOptions.RemoveEmptyEntries);

                    // Hosts file example entry:
                    // 127.0.0.1  localhost loopback

                    // 0. Check the size of the array
                    if (entry.Length < 2)
                    {
                        Logger.Warning?.PrintMsg(LogClass.ServiceBsd, $"Invalid entry in hosts file: {line}");

                        continue;
                    }

                    // 1. Parse the address
                    if (!IPAddress.TryParse(entry[0], out IPAddress address))
                    {
                        Logger.Warning?.PrintMsg(LogClass.ServiceBsd, $"Failed to parse IP address in hosts file: {entry[0]}");

                        continue;
                    }

                    // 2. Check for AMS hosts file extension: "%"（Nextendo 下环境标识是 lp1）
                    for (int i = 1; i < entry.Length; i++)
                    {
                        entry[i] = entry[i].Replace("%", S2AHooks.NextendoLinked ? S2AHooks.NextendoEnvironmentIdentifier : IManager.NsdSettings.Environment);
                    }

                    // 3. Add hostname to entry dictionary (updating duplicate entries)
                    foreach (string hostname in entry[1..])
                    {
                        _mitmHostEntries[hostname] = address;
                    }
                }
            }
        }

        // 屏蔽域名只允许已接管的解析结果，不能回落到 hosts 或系统 DNS。
        public static IPHostEntry ResolveNextendo(string host, ulong programId)
        {
            IPAddress address = S2AHooks.NextendoResolve?.Invoke(host, programId);
            if (address == null) return null;
            LastHostForIp[address.ToString()] = host;
            return Redirected(host, address, "内置规则");
        }

        // 解析顺序（Nextendo 官方模拟器同一套）：字面 IP → hosts 精确项 → 内置规则 → hosts 通配项（最具体优先）→ 真实 DNS。
        public IPHostEntry ResolveAddress(string host, ulong programId = 0)
        {
            // 字面 IP 原样返回，且不写反向表（IP 不带来任何主机名）。
            if (IPAddress.TryParse(host, out IPAddress literal))
            {
                return new IPHostEntry
                {
                    AddressList = [literal],
                    HostName = host,
                    Aliases = [],
                };
            }

            // hosts 精确项优先于内置规则：私有测试服务器加一行就能改道，不用动内置规则。
            if (_mitmHostEntries.TryGetValue(host, out IPAddress exactAddress))
            {
                LastHostForIp[exactAddress.ToString()] = host;

                return Redirected(host, exactAddress, "hosts 精确项");
            }

            IPHostEntry redirected = ResolveNextendo(host, programId);
            if (redirected != null) return redirected;

            // hosts 通配项：取最具体的匹配，而不是字典枚举到的第一个（枚举顺序不保证）。
            string bestPattern = null;
            IPAddress bestAddress = null;

            foreach (KeyValuePair<string, IPAddress> hostEntry in _mitmHostEntries)
            {
                // Atmosphère hosts 扩展：* 与 ?（MatchesSimpleExpression）
                if (FileSystemName.MatchesSimpleExpression(hostEntry.Key.ToLowerInvariant(), host.ToLowerInvariant()))
                {
                    if (bestPattern == null || IsMoreSpecific(hostEntry.Key, bestPattern))
                    {
                        bestPattern = hostEntry.Key;
                        bestAddress = hostEntry.Value;
                    }
                }
            }

            if (bestPattern != null)
            {
                LastHostForIp[bestAddress.ToString()] = host;

                return Redirected(host, bestAddress, $"hosts 通配项 {bestPattern}");
            }

            // No match has been found, resolve the host using regular dns
            return Dns.GetHostEntry(host);
        }

        private static IPHostEntry Redirected(string host, IPAddress address, string how)
        {
            Logger.Info?.PrintMsg(LogClass.ServiceBsd, $"Redirecting '{host}' to: {address} ({how})");

            return new IPHostEntry
            {
                AddressList = [address],
                HostName = host,
                Aliases = [],
            };
        }

        private static int CountWildcards(string pattern)
        {
            int count = 0;

            foreach (char c in pattern)
            {
                if (c == '*' || c == '?')
                {
                    count++;
                }
            }

            return count;
        }

        private static bool IsMoreSpecific(string candidate, string current)
        {
            int candidateWildcards = CountWildcards(candidate);
            int currentWildcards = CountWildcards(current);

            if (candidateWildcards != currentWildcards)
            {
                return candidateWildcards < currentWildcards;
            }

            return candidate.Length > current.Length;
        }
    }
}
