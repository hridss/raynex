using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;
using System.Text.Json;
using Ryujinx.Common.Configuration;

namespace S2A.Services.Online
{
    // Nextendo 在线联机配置：数据目录下的 nextendo.json（Unix 上 0600），环境变量优先。
    //
    // 地址不写死：缺省用公开 DNS 名 nex.nextendo.network / nat.nextendo.network，运行期解析并缓存 10 分钟；
    //   NEXTENDO_SERVER_IP / NEXTENDO_NAT_IP（自建或本地服务器）优先；NEXTENDO_API 改账号 API 根。
    // 令牌（access / refresh / nx2）只落本机数据目录，按密码对待：不进日志、不发往配置以外的地址。
    // 玩家侧入口：启动器「在线联机」页经 S2A_Nextendo* 导出（见 NextendoExports.cs）登录 / 退出 / 看账号。
    public sealed class NextendoConfig
    {
        public bool Enabled { get; set; }
        public string ClientId { get; set; }
        public string ApiBase { get; set; }
        public string ServerHost { get; set; }
        public string NatHost { get; set; }

        // 会话（OAuth 访问 / 刷新令牌 + 游戏令牌 nx2 + 账号身份）
        public string AccessToken { get; set; }
        public string RefreshToken { get; set; }
        public string AccessExpiry { get; set; }   // ISO 8601 UTC
        public string NexToken { get; set; }
        public string NexExpiry { get; set; }      // ISO 8601 UTC
        public ulong Pid { get; set; }
        public string Username { get; set; }
        public string FriendCode { get; set; }
        public string BaasUserId { get; set; }     // 动森要的 BAAS 用户 id（16 位十六进制）
        public bool OnlineBlocked { get; set; }
        public long Generation { get; set; }       // 身份每变一次 +1（id_token 缓存键）

        // S2Arm 在 Nextendo Developers 注册的公开应用（Public，无 secret；客户端 ID 本来就是公开的）。
        // 玩家不用自己注册；配置里给了 clientId 时以配置为准。应用后台必须勾上 game.matchmaking（游戏令牌的唯一来源）。
        public const string DefaultClientId = "nxc_j007IruuShJL";

        public const string DefaultApiBase = "https://nextendo.network";
        public const string DefaultServerHost = "nex.nextendo.network";
        public const string DefaultNatHost = "nat.nextendo.network";
    }

    public static class NextendoStore
    {
        private static readonly object _lock = new();
        private static NextendoConfig _config;

        // 配置路径：NEXTENDO_CONFIG 优先（安卓把启动器的登录快照放在应用私有目录，:game 进程按它读）；
        //   否则放数据目录（Host.Boot 的 StateDirectory）。令牌就在这份文件里，0600。
        public static string FilePath
        {
            get
            {
                string path = Environment.GetEnvironmentVariable("NEXTENDO_CONFIG");
                return string.IsNullOrEmpty(path) ? Path.Combine(AppDataManager.BaseDirPath, "nextendo.json") : path;
            }
        }

        public static string ConfigDirectory
        {
            get
            {
                string dir = Path.GetDirectoryName(FilePath);
                return string.IsNullOrEmpty(dir) ? AppDataManager.BaseDirPath : dir;
            }
        }

        public static NextendoConfig Current
        {
            get
            {
                lock (_lock)
                {
                    return _config ??= LoadFromDisk();
                }
            }
        }

        public static void Reload()
        {
            lock (_lock)
            {
                _config = LoadFromDisk();
            }
        }

        // Linux/Android arm64 的 struct flock。Java 局内设置与 NativeAOT 在同一进程，
        // 普通 POSIX 记录锁按进程合并。OFD 写锁按打开的文件描述区分，与 FileChannel 的记录锁互斥。
        [StructLayout(LayoutKind.Sequential)]
        private struct FileRange
        {
            public short Type;
            public short Whence;
            public long Start;
            public long Length;
            public int Pid;
        }

        [DllImport("libc", SetLastError = true)]
        private static extern int fcntl(int fd, int command, ref FileRange range);

        private static FileStream AcquireWriter()
        {
            for (int retry = 0; ; retry++)
            {
                FileStream stream = null;
                try
                {
                    // Darwin 的 flock 与 fcntl 互斥。独占打开本身就可能因另一个作业持锁而失败。
                    bool linux = OperatingSystem.IsLinux() || OperatingSystem.IsAndroid();
                    stream = new FileStream(FilePath + ".lock", FileMode.OpenOrCreate, FileAccess.ReadWrite,
                        linux ? FileShare.ReadWrite : FileShare.None);
                    if (linux)
                    {
                        const int OfdSetLock = 37;
                        var range = new FileRange { Type = 1, Length = 1 }; // F_WRLCK, SEEK_SET
                        if (fcntl(stream.SafeFileHandle.DangerousGetHandle().ToInt32(), OfdSetLock, ref range) != 0)
                            throw new IOException($"Nextendo lock failed ({Marshal.GetLastPInvokeError()})");
                    }
                    return stream;
                }
                catch (IOException) when (retry < 100)
                {
                    stream?.Dispose();
                    Thread.Sleep(10);
                }
                catch
                {
                    stream?.Dispose();
                    throw;
                }
            }
        }

        internal static bool SameAccount(NextendoConfig a, NextendoConfig b) =>
            a.Generation == b.Generation && a.Pid == b.Pid;

        // 游戏只跟随启动时的账号。退出、换号后断开，下一局才接受新身份。
        internal static void ObserveAccount()
        {
            lock (_lock)
            {
                if (_config == null || _config.Pid == 0) return;
                var latest = LoadFromDisk();
                _config = SameAccount(_config, latest) ? latest : new NextendoConfig();
            }
        }

        internal static NextendoConfig Update(NextendoConfig expected, Action<NextendoConfig> mutate)
        {
            lock (_lock)
            {
                Directory.CreateDirectory(ConfigDirectory);
                using var mutex = AcquireWriter();
                // 只用盘上的值合并。环境变量只在读取后生效，不写回用户的开关和端点。
                var latest = File.Exists(FilePath) ? Parse(File.ReadAllText(FilePath)) : new NextendoConfig();
                if (!SameAccount(latest, expected))
                {
                    if (_config != null && SameAccount(_config, expected)) _config = new NextendoConfig();
                    throw new IOException("Nextendo account changed");
                }
                mutate(latest);
                SaveToDisk(latest);
                ApplyEnvironment(latest);
                return _config = latest;
            }
        }

        private static NextendoConfig LoadFromDisk()
        {
            NextendoConfig config = null;

            try
            {
                if (File.Exists(FilePath))
                {
                    // 玩家包是 NativeAOT（反射式 System.Text.Json 关闭），这里用 JsonDocument 手读，不用泛型反序列化。
                    config = Parse(File.ReadAllText(FilePath));
                }
            }
            catch (Exception)
            {
                // 配置损坏时按未启用处理，不把异常带到游戏线程；下次保存会重写。
                config = null;
            }

            config ??= new NextendoConfig();
            ApplyEnvironment(config);

            return config;
        }

        // 环境变量优先于文件（开发 / 本地服务器 / 自动化测试用）。
        private static void ApplyEnvironment(NextendoConfig config)
        {
            string enabled = Environment.GetEnvironmentVariable("NEXTENDO_ENABLED");
            if (!string.IsNullOrEmpty(enabled))
            {
                config.Enabled = enabled == "1" || string.Equals(enabled, "true", StringComparison.OrdinalIgnoreCase);
            }

            config.ClientId = NonEmpty(Environment.GetEnvironmentVariable("NEXTENDO_CLIENT_ID"), config.ClientId);

            if (string.IsNullOrWhiteSpace(config.ClientId))
            {
                config.ClientId = NextendoConfig.DefaultClientId;
            }
            config.ApiBase = NonEmpty(Environment.GetEnvironmentVariable("NEXTENDO_API"), config.ApiBase);
            config.ServerHost = NonEmpty(Environment.GetEnvironmentVariable("NEXTENDO_SERVER_HOST"), config.ServerHost);
            config.NatHost = NonEmpty(Environment.GetEnvironmentVariable("NEXTENDO_NAT_HOST"), config.NatHost);

            config.ApiBase = string.IsNullOrEmpty(config.ApiBase) ? NextendoConfig.DefaultApiBase : config.ApiBase.TrimEnd('/');
            config.ServerHost = string.IsNullOrEmpty(config.ServerHost) ? NextendoConfig.DefaultServerHost : config.ServerHost;
            config.NatHost = string.IsNullOrEmpty(config.NatHost) ? NextendoConfig.DefaultNatHost : config.NatHost;
        }

        private static string NonEmpty(string value, string fallback) => string.IsNullOrEmpty(value) ? fallback : value;

        private static void Write(Utf8JsonWriter writer, string name, string value)
        {
            if (value == null)
            {
                writer.WriteNull(name);
            }
            else
            {
                writer.WriteString(name, value);
            }
        }

        private static NextendoConfig Parse(string json)
        {
            using JsonDocument document = JsonDocument.Parse(json, new JsonDocumentOptions { MaxDepth = 8 });

            JsonElement root = document.RootElement;

            return new NextendoConfig
            {
                Enabled = Bool(root, "enabled"),
                ClientId = Str(root, "clientId"),
                ApiBase = Str(root, "apiBase"),
                ServerHost = Str(root, "serverHost"),
                NatHost = Str(root, "natHost"),
                AccessToken = Str(root, "accessToken"),
                RefreshToken = Str(root, "refreshToken"),
                AccessExpiry = Str(root, "accessExpiry"),
                NexToken = Str(root, "nexToken"),
                NexExpiry = Str(root, "nexExpiry"),
                Pid = UInt64(root, "pid"),
                Username = Str(root, "username"),
                FriendCode = Str(root, "friendCode"),
                BaasUserId = Str(root, "baasUserId"),
                OnlineBlocked = Bool(root, "onlineBlocked"),
                Generation = (long)UInt64(root, "generation"),
            };
        }

        // 手读 JSON：大小写都认（老配置文件 / 人工编辑）。
        private static JsonElement? Find(JsonElement root, string name)
        {
            if (root.ValueKind != JsonValueKind.Object)
            {
                return null;
            }

            if (root.TryGetProperty(name, out JsonElement value))
            {
                return value;
            }

            string pascal = char.ToUpperInvariant(name[0]) + name[1..];

            return root.TryGetProperty(pascal, out value) ? value : null;
        }

        private static string Str(JsonElement root, string name)
        {
            JsonElement? value = Find(root, name);

            return value is { ValueKind: JsonValueKind.String } ? value.Value.GetString() : null;
        }

        private static bool Bool(JsonElement root, string name)
        {
            JsonElement? value = Find(root, name);

            return value is { ValueKind: JsonValueKind.True };
        }

        private static ulong UInt64(JsonElement root, string name)
        {
            JsonElement? value = Find(root, name);

            if (value is { ValueKind: JsonValueKind.Number } && value.Value.TryGetUInt64(out ulong number))
            {
                return number;
            }

            if (value is { ValueKind: JsonValueKind.String } && ulong.TryParse(value.Value.GetString(), out number))
            {
                return number;
            }

            return 0;
        }

        private static void SaveToDisk(NextendoConfig config)
        {
            string temp = FilePath + "." + Guid.NewGuid().ToString("N") + ".tmp";
            try
            {
                using MemoryStream stream = new();

                // NativeAOT：手写 JSON（Utf8JsonWriter 不依赖反射）。
                using (Utf8JsonWriter writer = new(stream, new JsonWriterOptions { Indented = true }))
                {
                    writer.WriteStartObject();
                    writer.WriteBoolean("enabled", config.Enabled);
                    Write(writer, "clientId", config.ClientId);
                    Write(writer, "apiBase", config.ApiBase);
                    Write(writer, "serverHost", config.ServerHost);
                    Write(writer, "natHost", config.NatHost);
                    Write(writer, "accessToken", config.AccessToken);
                    Write(writer, "refreshToken", config.RefreshToken);
                    Write(writer, "accessExpiry", config.AccessExpiry);
                    Write(writer, "nexToken", config.NexToken);
                    Write(writer, "nexExpiry", config.NexExpiry);
                    writer.WriteNumber("pid", config.Pid);
                    Write(writer, "username", config.Username);
                    Write(writer, "friendCode", config.FriendCode);
                    Write(writer, "baasUserId", config.BaasUserId);
                    writer.WriteBoolean("onlineBlocked", config.OnlineBlocked);
                    writer.WriteNumber("generation", config.Generation);
                    writer.WriteEndObject();
                }

                using (FileStream file = new(temp, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                {
                    RestrictPermissions(temp);
                    stream.Position = 0;
                    stream.CopyTo(file);
                    file.Flush(flushToDisk: true);
                }
                File.Move(temp, FilePath, overwrite: true);
                RestrictPermissions(FilePath);
            }
            finally
            {
                File.Delete(temp);
            }
        }

        private static void RestrictPermissions(string path)
        {
            if (OperatingSystem.IsWindows())
            {
                return;
            }

            try
            {
                File.SetUnixFileMode(path, UnixFileMode.UserRead | UnixFileMode.UserWrite);
            }
            catch (Exception)
            {
                // 文件系统不支持时保持系统缺省（由玩家目录权限兜底）。
            }
        }
    }

    // 会话变更（登录 / 退出 / 身份刷新）通知：HLE 钩子与启动器都靠它同步状态。
    public static class NextendoEvents
    {
        private static readonly object _lock = new();
        private static Action _changed;

        public static event Action Changed
        {
            add { lock (_lock) { _changed += value; } }
            remove { lock (_lock) { _changed -= value; } }
        }

        public static void RaiseChanged()
        {
            Action handlers;
            lock (_lock) { handlers = _changed; }
            handlers?.Invoke();
        }
    }
}
