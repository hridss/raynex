using System;
using System.Collections.Generic;
using System.IO;
using System.Net.Security;
using System.Reflection;
using System.Security.Cryptography.X509Certificates;
using Ryujinx.Common.Configuration;

namespace S2A.Services.Online
{
    // 被重定向的任天堂主机名用 Nextendo 根证书校验（公开 CA 签不了这些名字）。
    //
    // 根证书随包内嵌（services/S2A.Services/Online/certs/*.txt，PEM 文本；2026-12-08 从 wiki 下载并核对过 SHA-256 指纹），
    //   运行时也可用数据目录 nextendo/certs/*.pem 追加（自建服务器 / 本地测试的根）。
    // 只锁根、不锁叶：叶子证书会续期，锁叶子的客户端在下一次续期时全挂。
    // 非重定向主机仍按系统信任链校验（errors == None），不因为接了 Nextendo 而放宽任何其它连接。
    public static class NextendoCertificates
    {
        private const string ResourcePrefix = "S2A.Services.Online.certs.";

        private static readonly object _lock = new();
        private static X509Certificate2Collection _roots;

        public static X509Certificate2Collection Roots
        {
            get
            {
                lock (_lock)
                {
                    return _roots ??= LoadRoots();
                }
            }
        }

        // 根证书目录变化后重新加载（单测 / 玩家自备根）。
        public static void Reload()
        {
            lock (_lock)
            {
                _roots = null;
            }
        }

        private static X509Certificate2Collection LoadRoots()
        {
            X509Certificate2Collection roots = new();

            Assembly assembly = typeof(NextendoCertificates).Assembly;

            foreach (string name in assembly.GetManifestResourceNames())
            {
                if (!name.StartsWith(ResourcePrefix, StringComparison.Ordinal) || !name.EndsWith(".txt", StringComparison.OrdinalIgnoreCase))
                {
                    continue;
                }

                using Stream stream = assembly.GetManifestResourceStream(name);
                using StreamReader reader = new(stream);

                AddPem(roots, reader.ReadToEnd());
            }

            // 数据目录里玩家自备的根（自建服务器）。
            try
            {
                string dir = Path.Combine(NextendoStore.ConfigDirectory, "nextendo", "certs");

                if (Directory.Exists(dir))
                {
                    foreach (string path in Directory.EnumerateFiles(dir, "*.pem"))
                    {
                        AddPem(roots, File.ReadAllText(path));
                    }
                }
            }
            catch (Exception)
            {
                // 自备目录不可读时只用内嵌根。
            }

            return roots;
        }

        private static void AddPem(X509Certificate2Collection roots, string pem)
        {
            try
            {
                X509Certificate2Collection parsed = new();
                parsed.ImportFromPem(pem);

                foreach (X509Certificate2 certificate in parsed)
                {
                    roots.Add(certificate);
                }
            }
            catch (Exception)
            {
                // 坏 PEM 跳过：不让一个坏文件让整条 TLS 链失效。
            }
        }

        // SslStream 的证书校验回调：重定向主机用 Nextendo 根 + 主机名校验；其它主机保持系统校验结果。
        public static bool Validate(string host, X509Certificate certificate, X509Chain chain, SslPolicyErrors errors)
        {
            if (!NextendoDns.IsRedirected(host))
            {
                return errors == SslPolicyErrors.None;
            }

            // 本地自建服务器常用自签证书；只在玩家显式打开时放宽，缺省仍按 Nextendo 根校验。
            if (string.Equals(Environment.GetEnvironmentVariable("NEXTENDO_INSECURE_TLS"), "1", StringComparison.Ordinal))
            {
                return true;
            }

            if (certificate == null)
            {
                return false;
            }

            // 公开 CA 签的证书本来就能过系统校验（第三方重定向主机可能走这条）。
            if (errors == SslPolicyErrors.None)
            {
                return true;
            }

            using X509Certificate2 leaf = new(certificate);
            using X509Chain custom = new();

            custom.ChainPolicy.TrustMode = X509ChainTrustMode.CustomRootTrust;
            custom.ChainPolicy.CustomTrustStore.AddRange(Roots);
            custom.ChainPolicy.RevocationMode = X509RevocationMode.NoCheck;
            custom.ChainPolicy.VerificationFlags = X509VerificationFlags.NoFlag;

            // 平台已经建好的链里可能带中间证书；补进 ExtraStore，客户端只拿到叶子时也能建到根。
            if (chain != null)
            {
                foreach (X509ChainElement element in chain.ChainElements)
                {
                    if (!element.Certificate.Subject.Equals(element.Certificate.Issuer, StringComparison.OrdinalIgnoreCase))
                    {
                        custom.ChainPolicy.ExtraStore.Add(element.Certificate);
                    }
                }
            }

            if (!custom.Build(leaf))
            {
                return false;
            }

            foreach (X509ChainStatus status in custom.ChainStatus)
            {
                if (status.Status != X509ChainStatusFlags.NoError)
                {
                    return false;
                }
            }

            return MatchesHostname(leaf, host);
        }

        // RFC 6125：有 SAN 只看 SAN；没有才看 CN。通配符只覆盖一个标签（*.nintendo.net 匹配 a.nintendo.net，不匹配 a.b）。
        public static bool MatchesHostname(X509Certificate2 certificate, string host)
        {
            if (certificate == null || string.IsNullOrEmpty(host))
            {
                return false;
            }

            string wanted = host.TrimEnd('.').ToLowerInvariant();
            bool anySan = false;

            foreach (X509Extension extension in certificate.Extensions)
            {
                // 2.5.29.17 = subjectAltName；平台给的扩展对象不一定是强类型，按原始数据重新解析。
                if (extension.Oid?.Value == "2.5.29.17")
                {
                    X509SubjectAlternativeNameExtension san = extension as X509SubjectAlternativeNameExtension ??
                                                              new X509SubjectAlternativeNameExtension(extension.RawData);

                    foreach (string name in san.EnumerateDnsNames())
                    {
                        anySan = true;

                        if (Match(name, wanted))
                        {
                            return true;
                        }
                    }
                }
            }

            if (anySan)
            {
                return false;
            }

            // 没有 SAN 的证书（少见）：退回 CN。
            string cn = certificate.GetNameInfo(X509NameType.SimpleName, false);

            return !string.IsNullOrEmpty(cn) && Match(cn, wanted);
        }

        private static bool Match(string pattern, string host)
        {
            pattern = pattern.TrimEnd('.').ToLowerInvariant();

            if (pattern.StartsWith("*.", StringComparison.Ordinal))
            {
                string suffix = pattern[1..];

                if (!host.EndsWith(suffix, StringComparison.Ordinal))
                {
                    return false;
                }

                string label = host[..^suffix.Length];

                return label.Length > 0 && !label.Contains('.');
            }

            return string.Equals(pattern, host, StringComparison.Ordinal);
        }
    }
}
