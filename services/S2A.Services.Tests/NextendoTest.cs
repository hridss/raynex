using System;
using System.IO;
using System.Net;
using System.Net.Security;
using System.Reflection;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using System.Text;
using System.Text.Json;
using S2A.Services.Online;

namespace S2A.Services.Tests
{
    // 在线联机（Nextendo）：DNS 重定向规则、BAAS id_token 声明与签名、TLS 根证书校验、配置环境变量。
    //   期望全部按 wiki 的集成指南手写（integration#ig-network / #ig-baas、developers#sec-auth），不来自被测实现：
    //   规则表、声明表、只锁根不锁叶、通配符只覆盖一个标签。
    public static partial class Program
    {
        // Program 的静态初始化早于 Host.Boot 设置数据目录。只在进入用例后取路径。
        private static string _nextendoConfigPath => Path.Combine(Ryujinx.Common.Configuration.AppDataManager.BaseDirPath, "nextendo.json");

        private static void WithNextendoEnvironment(Action body, params (string Name, string Value)[] environment)
        {
            string[] names = new string[environment.Length + 4];
            string[] previous = new string[names.Length];

            names[0] = "NEXTENDO_ENABLED";
            names[1] = "NEXTENDO_SERVER_IP";
            names[2] = "NEXTENDO_NAT_IP";
            names[3] = "NEXTENDO_BAAS_SIGNING_KEY";

            for (int i = 0; i < environment.Length; i++)
            {
                names[i + 4] = environment[i].Name;
            }

            for (int i = 0; i < names.Length; i++)
            {
                previous[i] = Environment.GetEnvironmentVariable(names[i]);
            }

            string backup = File.Exists(_nextendoConfigPath) ? File.ReadAllText(_nextendoConfigPath) : null;

            try
            {
                foreach ((string name, string value) in environment)
                {
                    Environment.SetEnvironmentVariable(name, value);
                }

                NextendoStore.Reload();

                body();
            }
            finally
            {
                for (int i = 0; i < names.Length; i++)
                {
                    Environment.SetEnvironmentVariable(names[i], previous[i]);
                }

                if (backup == null)
                {
                    File.Delete(_nextendoConfigPath);
                }
                else
                {
                    File.WriteAllText(_nextendoConfigPath, backup);
                }

                NextendoStore.Reload();
            }
        }

        private static void WriteNextendoConfig(string json) => File.WriteAllText(_nextendoConfigPath, json);

        [SvcCase]
        private static void NextendoDnsRedirectRules()
        {
            WriteNextendoConfig("{\"enabled\":true,\"pid\":42,\"nexToken\":\"nx2.test\"}");

            WithNextendoEnvironment(() =>
            {
                Check("在线联机 DNS：马 8 的 NEX 与 NAT 应答器同机", "10.4.5.6", NextendoDns.TryResolve("g2b309e01-lp1.s.n.srv.nintendo.net", 0, out _)?.ToString());
                Check("在线联机 DNS：nncs2 的 NAT 检测", "10.4.5.6", NextendoDns.TryResolve("nncs2-abc.n.n.srv.nintendo.net", 0, out _)?.ToString());
                Check("在线联机 DNS：nncs1 走服务器地址（两个地址必须不同）", "10.1.2.3", NextendoDns.TryResolve("nncs1.n.n.srv.nintendo.net", 0, out _)?.ToString());
                Check("在线联机 DNS：任天堂命名空间走服务器", "10.1.2.3", NextendoDns.TryResolve("api.nintendo.com", 0, out _)?.ToString());
                Check("在线联机 DNS：第三方主机名（Ubisoft）", "10.1.2.3", NextendoDns.TryResolve("public-ubiservices.ubi.com", 0, out _)?.ToString());
                Check("在线联机 DNS：不认识的域名不重定向", "null", NextendoDns.TryResolve("example.com", 0, out _)?.ToString());
                Check("在线联机 DNS：重定向判定（TLS 用）", "True / False", $"{NextendoDns.IsRedirected("a.nintendo.net")} / {NextendoDns.IsRedirected("example.com")}");
                File.WriteAllText(_nextendoConfigPath, "{\"enabled\":true}");
                NextendoStore.Reload();
                Check("在线联机 DNS：只勾启用没登录不重定向（离线行为不变）", "False", NextendoDns.IsRedirected("a.nintendo.net").ToString());
                File.WriteAllText(_nextendoConfigPath, "{\"enabled\":true,\"pid\":42,\"nexToken\":\"nx2.test\"}");
                NextendoStore.Reload();
            },
            ("NEXTENDO_ENABLED", "1"),
            ("NEXTENDO_SERVER_IP", "10.1.2.3"),
            ("NEXTENDO_NAT_IP", "10.4.5.6"));
        }

        [SvcCase]
        private static void NextendoIdTokenClaims()
        {
            using RSA key = RSA.Create(2048);
            string pem = key.ExportPkcs8PrivateKeyPem();

            WriteNextendoConfig(JsonSerializer.Serialize(new
            {
                enabled = true,
                pid = 123456789UL,
                username = "Player",
                friendCode = "SW-1234-5678-9012",
                nexToken = "nx2.test.token.value",
                generation = 1,
            }));

            WithNextendoEnvironment(() =>
            {
                NextendoIdToken.Reset();

                byte[] token = NextendoIdToken.Get(0x0100D870045B6000, "9.1.0");   // NES 经典款：带 app_id
                string text = Encoding.ASCII.GetString(token ?? Array.Empty<byte>());
                string[] parts = text.Split('.');

                Check("在线联机 id_token：三段 JWT", "3", parts.Length.ToString());

                if (parts.Length == 3)
                {
                    using RSA publicKey = RSA.Create();
                    publicKey.ImportFromPem(key.ExportSubjectPublicKeyInfoPem());
                    bool signatureOk = publicKey.VerifyData(Encoding.ASCII.GetBytes(parts[0] + "." + parts[1]),
                        Base64UrlDecode(parts[2]), HashAlgorithmName.SHA256, RSASignaturePadding.Pkcs1);

                    Check("在线联机 id_token：RS256 签名可被公钥验证", "True", signatureOk.ToString());

                    using JsonDocument header = JsonDocument.Parse(Base64UrlDecode(parts[0]));
                    using JsonDocument payload = JsonDocument.Parse(Base64UrlDecode(parts[1]));
                    JsonElement h = header.RootElement;
                    JsonElement p = payload.RootElement;

                    Check("在线联机 id_token：头（alg / typ / kid）", "RS256 / id_token / nextendo-baas-key-1",
                        $"{Str(h, "alg")} / {Str(h, "typ")} / {Str(h, "kid")}");
                    Check("在线联机 id_token：iss / aud / typ", "https://e0d67c509fb203858ebcb2fe3f88c2aa.baas.nintendo.com / ed9e2f05d286f7b8 / id_token",
                        $"{Str(p, "iss")} / {Str(p, "aud")} / {Str(p, "typ")}");
                    Check("在线联机 id_token：nnex 带 nx2、tv 带版本、hm 在线", "nx2.test.token.value / 9.1.0 / True",
                        $"{Str(p, "nnex")} / {Str(p, "tv")} / {p.GetProperty("hm").GetBoolean()}");
                    Check("在线联机 id_token：NSO 经典款带 app_id", "0100D870045B6000", Str(p, "app_id"));
                    Check("在线联机 id_token：有效期 3 小时", "10800", (p.GetProperty("exp").GetInt64() - p.GetProperty("iat").GetInt64()).ToString());
                }
            },
            ("NEXTENDO_ENABLED", "1"),
            ("NEXTENDO_BAAS_SIGNING_KEY", pem));
        }

        [SvcCase]
        private static void NextendoCertificateValidation()
        {
            string certDir = Path.Combine(Ryujinx.Common.Configuration.AppDataManager.BaseDirPath, "nextendo", "certs");
            Directory.CreateDirectory(certDir);
            string rootPath = Path.Combine(certDir, "test-ca.pem");

            using RSA rootKey = RSA.Create(2048);
            CertificateRequest rootRequest = new("CN=S2Arm Test Root", rootKey, HashAlgorithmName.SHA256, RSASignaturePadding.Pkcs1);
            rootRequest.CertificateExtensions.Add(new X509BasicConstraintsExtension(true, false, 0, true));
            rootRequest.CertificateExtensions.Add(new X509KeyUsageExtension(X509KeyUsageFlags.KeyCertSign | X509KeyUsageFlags.CrlSign, true));
            // 两次取时之间生成密钥可能跨秒，子证书不能晚于签发者到期。
            var now = DateTimeOffset.UtcNow;
            using X509Certificate2 root = rootRequest.CreateSelfSigned(now.AddDays(-1), now.AddYears(1));

            using RSA leafKey = RSA.Create(2048);
            CertificateRequest leafRequest = new("CN=*.nintendo.net", leafKey, HashAlgorithmName.SHA256, RSASignaturePadding.Pkcs1);
            SubjectAlternativeNameBuilder san = new();
            san.AddDnsName("*.nintendo.net");
            leafRequest.CertificateExtensions.Add(san.Build());
            using X509Certificate2 leaf = leafRequest.Create(root, now.AddDays(-1), now.AddYears(1), [1, 2, 3, 4]);

            File.WriteAllText(rootPath, root.ExportCertificatePem());

            WriteNextendoConfig("{\"enabled\":true,\"pid\":42,\"nexToken\":\"nx2.test\"}");

            try
            {
                WithNextendoEnvironment(() =>
                {
                    NextendoCertificates.Reload();

                    Check("在线联机 TLS：根证书目录里的根被加载（内嵌 5 张 + 测试根）", "6", NextendoCertificates.Roots.Count.ToString());
                    Check("在线联机 TLS：重定向主机 + 自签根 + 主机名匹配", "True",
                        NextendoCertificates.Validate("a.nintendo.net", leaf, null, SslPolicyErrors.RemoteCertificateChainErrors).ToString());
                    Check("在线联机 TLS：通配符只覆盖一个标签", "False",
                        NextendoCertificates.Validate("b.a.nintendo.net", leaf, null, SslPolicyErrors.RemoteCertificateChainErrors).ToString());
                    Check("在线联机 TLS：非重定向主机仍按系统校验结果", "True / False",
                        $"{NextendoCertificates.Validate("example.com", leaf, null, SslPolicyErrors.None)} / {NextendoCertificates.Validate("example.com", leaf, null, SslPolicyErrors.RemoteCertificateChainErrors)}");
                },
                ("NEXTENDO_ENABLED", "1"));
            }
            finally
            {
                File.Delete(rootPath);
                NextendoCertificates.Reload();
            }
        }

        [SvcCase]
        private static void NextendoConfigEnvironment()
        {
            WriteNextendoConfig("{\"enabled\":false,\"clientId\":\"file_id\"}");

            WithNextendoEnvironment(() =>
            {
                NextendoConfig config = NextendoStore.Current;

                Check("在线联机配置：环境变量优先于文件", "True / nxc_env / https://api.example",
                    $"{config.Enabled} / {config.ClientId} / {config.ApiBase}");
                Check("在线联机配置：服务器名可改（自建）", "nex.example / nat.example", $"{config.ServerHost} / {config.NatHost}");
            },
            ("NEXTENDO_ENABLED", "1"),
            ("NEXTENDO_CLIENT_ID", "nxc_env"),
            ("NEXTENDO_API", "https://api.example/"),
            ("NEXTENDO_SERVER_HOST", "nex.example"),
            ("NEXTENDO_NAT_HOST", "nat.example"));
        }

        [SvcCase]
        private static void NextendoSignInDisabledDoesNotStart()
        {
            WriteNextendoConfig("{\"enabled\":false}");

            WithNextendoEnvironment(() =>
            {
                NextendoSession.Initialize();
                bool started = NextendoSession.StartSignIn();

                Check("在线联机登录：未启用时不开始、不打开浏览器", "False / 提到未启用",
                    $"{started} / {(NextendoSession.LastError.Contains("未启用", StringComparison.Ordinal) ? "提到未启用" : NextendoSession.LastError)}");
                Check("在线联机登录：状态是未启用", "Disabled", NextendoSession.State.ToString());
            });
        }

        private static string Str(JsonElement element, string name) =>
            element.TryGetProperty(name, out JsonElement value) ? value.ToString() : "";

        private static byte[] Base64UrlDecode(string text)
        {
            string padded = text.Replace('-', '+').Replace('_', '/');
            padded += new string('=', (4 - padded.Length % 4) % 4);

            return Convert.FromBase64String(padded);
        }
    }
}
