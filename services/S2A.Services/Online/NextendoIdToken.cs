using System;
using System.Collections.Generic;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using Ryujinx.Common.Configuration;

namespace S2A.Services.Online
{
    // 游戏侧的 BAAS id_token：Switch 游戏用 JWT 证明账号身份，NEX 登录时把它放进 LoginEx 的 extraData。
    //
    // 模拟器自己签（不联系 BAAS 主机）：RS256，3 小时有效；服务端只信里面 nnex 声明的 nx2 令牌，
    //   裸 PID、OAuth 访问令牌或空的 nnex 都会被拒（wiki integration#ig-baas / developers#sec-auth）。
    // 签名密钥：NEXTENDO_BAAS_SIGNING_KEY（PEM）或数据目录 nextendo_baas.pem。
    //   官方模拟器用 Nextendo 下发的 BAAS 私钥——斯普拉遁 2 本地会拉 jku 的 JWKS 验签，没有这把钥匙就进不了在线大厅；
    //   第三方构建拿不到私钥时退到本机生成的一次性密钥，NEX 登录照样能用，只有斯普拉遁 2 的在线会员判定不过。
    // 缓存：按（程序号、版本、身份代数、在线阻断、nx2）缓存 3 小时；任一变化就重签。
    public static class NextendoIdToken
    {
        private const string Issuer = "https://e0d67c509fb203858ebcb2fe3f88c2aa.baas.nintendo.com";
        private const string Audience = "ed9e2f05d286f7b8";
        private const string JwksUrl = "https://e0d67c509fb203858ebcb2fe3f88c2aa.baas.nintendo.com/1.0.0/certificates";
        private const string KeyId = "nextendo-baas-key-1";

        private static readonly object _lock = new();
        private static readonly TimeSpan _lifetime = TimeSpan.FromHours(3);

        private static RSA _key;
        private static byte[] _cached;
        private static string _cacheKey;
        private static DateTime _cacheExpiry;

        // NSO 经典款：共用一个端点，靠 app_id 路由；另外两款与别家共用 NPLN 租户，也需要自己的 app_id。
        private static bool NeedsApplicationId(ulong programId) => programId is
            0x0100D870045B6000 or // NES
            0x01008D300C50C000 or // SNES
            0x0100C62011050000 or // Game Boy
            0x010012F017576000 or // Game Boy Advance
            0x0100C9A00ECE6000 or // Nintendo 64
            0x0100B3C014BDA000 or // Mega Drive / Genesis
            0x0100A3D008C5C000 or // Pokémon Violet
            0x0100559011740000;   // Monster Hunter Rise (JP/HK)

        // 签名钥匙 / 缓存重置（换 NEXTENDO_BAAS_SIGNING_KEY 或单测用）。
        public static void Reset()
        {
            lock (_lock)
            {
                _key = null;
                _cached = null;
                _cacheKey = null;
            }
        }

        // 返回 null 表示没有登录 Nextendo（离线行为不变）。
        public static byte[] Get(ulong programId, string installedVersion)
        {
            if (!NextendoHooks.CanUseInternet)
            {
                return null;
            }

            NextendoIdentity identity = NextendoSession.Identity;
            string key = $"{programId:X16}|{installedVersion}|{identity.Generation}|{identity.OnlineBlocked}|{identity.NexToken}";

            lock (_lock)
            {
                if (_cached != null && _cacheKey == key && DateTime.UtcNow < _cacheExpiry)
                {
                    return _cached;
                }

                _cached = Encoding.ASCII.GetBytes(Create(programId, installedVersion, identity));
                _cacheKey = key;
                _cacheExpiry = DateTime.UtcNow + _lifetime;

                return _cached;
            }
        }

        private static string Create(ulong programId, string installedVersion, NextendoIdentity identity)
        {
            long now = DateTimeOffset.UtcNow.ToUnixTimeSeconds();

            using MemoryStream payloadStream = new();
            using (Utf8JsonWriter writer = new(payloadStream))
            {
                writer.WriteStartObject();
                writer.WriteString("jku", JwksUrl);
                writer.WriteString("jti", Guid.NewGuid().ToString());
                writer.WriteString("di", RandomHex16());
                writer.WriteString("sn", "XAW10000000000");
                writer.WriteString("bs:did", RandomHex16());
                writer.WriteBoolean("hm", !identity.OnlineBlocked);

                if (NeedsApplicationId(programId))
                {
                    writer.WriteString("app_id", programId.ToString("X16"));
                }

                if (!string.IsNullOrEmpty(identity.NexToken))
                {
                    writer.WriteString("nnex", identity.NexToken);
                }

                if (!string.IsNullOrEmpty(installedVersion))
                {
                    writer.WriteString("tv", installedVersion);
                }

                writer.WriteString("sub", RandomHex16());
                writer.WriteString("aud", Audience);
                writer.WriteString("iss", Issuer);
                writer.WriteString("typ", "id_token");
                writer.WriteNumber("iat", now);
                writer.WriteNumber("exp", now + (long)_lifetime.TotalSeconds);
                writer.WriteEndObject();
            }

            // 头是固定三段：手写（NativeAOT 下不用反射式序列化）。
            byte[] header = Encoding.ASCII.GetBytes("{\"alg\":\"RS256\",\"typ\":\"id_token\",\"kid\":\"" + KeyId + "\"}");

            string signingInput = Base64Url(header) + "." + Base64Url(payloadStream.ToArray());
            byte[] signature = GetKey().SignData(Encoding.ASCII.GetBytes(signingInput), HashAlgorithmName.SHA256, RSASignaturePadding.Pkcs1);

            return signingInput + "." + Base64Url(signature);
        }

        private static string RandomHex16() => Convert.ToHexString(RandomNumberGenerator.GetBytes(16)).ToLowerInvariant();

        private static string Base64Url(ReadOnlySpan<byte> data) =>
            Convert.ToBase64String(data).TrimEnd('=').Replace('+', '-').Replace('/', '_');

        private static RSA GetKey()
        {
            if (_key != null)
            {
                return _key;
            }

            RSA rsa = RSA.Create(2048);
            string pem = Environment.GetEnvironmentVariable("NEXTENDO_BAAS_SIGNING_KEY");
            string path = Path.Combine(NextendoStore.ConfigDirectory, "nextendo_baas.pem");

            if (string.IsNullOrWhiteSpace(pem))
            {
                try
                {
                    if (File.Exists(path))
                    {
                        pem = File.ReadAllText(path);
                    }
                }
                catch (Exception)
                {
                    pem = null;
                }
            }

            if (!string.IsNullOrWhiteSpace(pem) && pem.Contains("BEGIN", StringComparison.Ordinal))
            {
                try
                {
                    rsa.ImportFromPem(pem);
                    _key = rsa;

                    return rsa;
                }
                catch (Exception)
                {
                    // 坏钥匙退到本机生成，不让登录流程崩。
                }
            }

            // 本机生成的一次性钥匙：NEX 登录可用；斯普拉遁 2 的在线会员校验需要官方下发的 BAAS 钥匙。
            try
            {
                Directory.CreateDirectory(NextendoStore.ConfigDirectory);
                File.WriteAllText(path, rsa.ExportPkcs8PrivateKeyPem());

                if (!OperatingSystem.IsWindows())
                {
                    File.SetUnixFileMode(path, UnixFileMode.UserRead | UnixFileMode.UserWrite);
                }
            }
            catch (Exception)
            {
                // 写不了就只放在内存里，本次运行仍然可用。
            }

            _key = rsa;

            return rsa;
        }
    }
}
