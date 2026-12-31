using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Net;
using System.Net.Http;
using System.Net.Http.Headers;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace S2A.Services.Online
{
    public enum NextendoSignInState
    {
        Disabled = 0,
        SignedOut = 1,
        SigningIn = 2,
        SignedIn = 3,
        Error = 4,
    }

    public sealed class NextendoIdentity
    {
        public ulong Pid;
        public string Username;
        public string FriendCode;
        public string NexToken;
        public string BaasUserId;
        public bool OnlineBlocked;
        public long Generation;
    }

    // Nextendo 账号会话：OAuth 2.0 PKCE（公开客户端，无 secret）+ nx2 游戏令牌 + 心跳。
    //
    // 流程（wiki integration#ig-oauth / #ig-nex）：
    //   ① 生成本地 code_verifier / code_challenge（S256）与 state，在 127.0.0.1 的临时端口上等回调；
    //   ② 浏览器打开 /api/oauth/authorize（scope 至少 game.matchmaking），玩家在 nextendo.network 登录并同意；
    //   ③ 回调带一次性 code，换 access_token（1 小时）+ refresh_token（30 天）；
    //   ④ /api/nex-token 换 nx2 游戏令牌（24 小时），把 nx2 放进 BAAS id_token 的 nnex 声明（见 NextendoIdToken）。
    // 令牌只存本机数据目录（NextendoStore，0600）；日志里只出现状态码，不出现令牌、code、state。
    public static class NextendoSession
    {
        private static readonly object _lock = new();
        private static readonly HttpClient _http = new(new HttpClientHandler { AllowAutoRedirect = false })
        {
            Timeout = TimeSpan.FromSeconds(15),
        };

        private static NextendoSignInState _state = NextendoSignInState.SignedOut;
        private static string _lastError = "";
        private static string _signInUrl = "";
        private static CancellationTokenSource _pendingCallback;
        private static Timer _heartbeat;
        private static int _heartbeatBusy;
        private static DateTime _nextSessionCheck = DateTime.UtcNow;

        public static NextendoSignInState State { get { lock (_lock) { return _state; } } }
        public static string LastError { get { lock (_lock) { return _lastError; } } }

        // 正在进行的登录的授权地址（移动端启动器用自己的浏览器控件打开；桌面端内部已打开）。
        public static string SignInUrl { get { lock (_lock) { return _signInUrl; } } }

        public static bool IsLinked
        {
            get
            {
                NextendoConfig config = NextendoStore.Current;

                return config.Enabled && config.Pid != 0 && !string.IsNullOrEmpty(config.NexToken);
            }
        }

        public static NextendoIdentity Identity
        {
            get
            {
                NextendoConfig config = NextendoStore.Current;

                return new NextendoIdentity
                {
                    Pid = config.Pid,
                    Username = config.Username ?? "",
                    FriendCode = config.FriendCode ?? "",
                    NexToken = config.NexToken ?? "",
                    BaasUserId = config.BaasUserId ?? "",
                    OnlineBlocked = config.OnlineBlocked,
                    Generation = config.Generation,
                };
            }
        }

        // 启动时调用（Host.BootCore）：恢复会话状态；已登录就开始心跳。
        public static void Initialize()
        {
            NextendoConfig config = NextendoStore.Current;

            lock (_lock)
            {
                if (!config.Enabled)
                {
                    _state = NextendoSignInState.Disabled;
                    _lastError = "";
                }
                else if (config.Pid != 0 && !string.IsNullOrEmpty(config.NexToken))
                {
                    _state = NextendoSignInState.SignedIn;
                    _lastError = "";
                }
                else
                {
                    _state = NextendoSignInState.SignedOut;
                }
            }

            if (IsLinked)
            {
                StartHeartbeat();
            }
        }

        // 移动端的游戏库早于 Host.Boot，查看设置只读本地快照，不启动心跳。
        internal static NextendoSignInState SettingsState
        {
            get
            {
                lock (_lock)
                {
                    if (_state is NextendoSignInState.SigningIn or NextendoSignInState.Error) return _state;
                    if (!NextendoStore.Current.Enabled) return NextendoSignInState.Disabled;
                    return IsLinked ? NextendoSignInState.SignedIn : NextendoSignInState.SignedOut;
                }
            }
        }

        internal static bool SetEnabled(bool enabled)
        {
            try
            {
                lock (_lock)
                {
                    if (_state == NextendoSignInState.SigningIn) return false;
                    NextendoStore.Update(NextendoStore.Current, latest => latest.Enabled = enabled);
                    _state = !enabled ? NextendoSignInState.Disabled :
                        IsLinked ? NextendoSignInState.SignedIn : NextendoSignInState.SignedOut;
                    _lastError = "";
                }
                if (!enabled) StopHeartbeat();
                NextendoEvents.RaiseChanged();
                return true;
            }
            catch (Exception)
            {
                SetError("无法保存 Nextendo 设置，请检查可用空间后重试。");
                return false;
            }
        }

        // 浏览器关闭只取消尚未收到授权的等待，已在换令牌时由服务端回复决定最终结果。
        internal static void CancelSignIn()
        {
            lock (_lock) _pendingCallback?.Cancel();
        }

        // 启动登录：后台跑完整流程，界面轮询 State / LastError。返回是否真的开始（没配 client id / 已在登录 / 已登录都返回 false）。
        //   openBrowser = false 时只起本地回调监听并给出 SignInUrl，由平台启动器（自定义标签页 / 浏览器控件）打开。
        public static bool StartSignIn(bool openBrowser = true)
        {
            NextendoConfig config = NextendoStore.Current;

            if (!config.Enabled)
            {
                // 未启用不是「出错」：状态保持 Disabled，只给人话原因，启动器按状态显示开关。
                lock (_lock)
                {
                    _lastError = "Nextendo 未启用：nextendo.json 里 enabled 设为 true，或设 NEXTENDO_ENABLED=1";
                }

                return false;
            }

            if (string.IsNullOrWhiteSpace(config.ClientId))
            {
                SetError("未配置 Nextendo 应用 ID（clientId）：去 nextendo.network/developers 注册公开应用，把 nxc_ 开头的 ID 填进 nextendo.json");
                return false;
            }

            lock (_lock)
            {
                if (_state == NextendoSignInState.SigningIn || IsLinked)
                {
                    return false;
                }

                _signInUrl = "";
                _pendingCallback = new CancellationTokenSource();
                _state = NextendoSignInState.SigningIn;
                _lastError = "";
            }

            var pending = _pendingCallback;
            _ = Task.Run(() => SignInAsync(config, openBrowser, pending));

            return true;
        }

        private static async Task SignInAsync(NextendoConfig original, bool openBrowser, CancellationTokenSource pending)
        {
            TcpListener listener = null;

            try
            {
                string verifier = CreateCodeVerifier();
                string challenge = Base64Url(SHA256.HashData(Encoding.ASCII.GetBytes(verifier)));
                string state = Base64Url(RandomNumberGenerator.GetBytes(24));

                listener = new TcpListener(IPAddress.Loopback, 0);
                listener.Start();

                int port = ((IPEndPoint)listener.LocalEndpoint).Port;
                string redirectUri = $"http://127.0.0.1:{port}/callback";

                // 回调、账号资料与游戏令牌使用同一份临时会话。只在全部成功后一次提交。
                var config = new NextendoConfig
                {
                    ApiBase = original.ApiBase, ClientId = original.ClientId, Generation = original.Generation,
                };
                string url = $"{config.ApiBase}/api/oauth/authorize" +
                             $"?response_type=code&client_id={Uri.EscapeDataString(config.ClientId)}" +
                             $"&redirect_uri={Uri.EscapeDataString(redirectUri)}" +
                             "&scope=game.matchmaking%20identity" +
                             $"&state={Uri.EscapeDataString(state)}" +
                             $"&code_challenge={challenge}&code_challenge_method=S256";

                lock (_lock)
                {
                    _signInUrl = url;
                }

                if (openBrowser && !OpenBrowser(url))
                {
                    SetError("打不开浏览器：请让启动器打开登录地址（NextendoSignInUrl）");
                    return;
                }

                (string code, string error) = await ReceiveCallbackAsync(listener, state, pending.Token).ConfigureAwait(false);
                lock (_lock)
                {
                    if (_pendingCallback != pending) return;
                    _signInUrl = "";
                    _pendingCallback = null;
                }

                if (code == null)
                {
                    SetError(string.IsNullOrEmpty(error) ? "登录超时或没有拿到授权码" : $"登录被拒绝：{error}");
                    return;
                }

                if (!await ExchangeCodeAsync(config, code, verifier, redirectUri).ConfigureAwait(false))
                {
                    return;
                }

                await FetchIdentityAsync(config).ConfigureAwait(false);

                if (!await FetchNexTokenAsync(config, signingIn: true).ConfigureAwait(false))
                {
                    return;
                }

                lock (_lock)
                {
                    _state = NextendoSignInState.SignedIn;
                    _lastError = "";
                }

                StartHeartbeat();
                NextendoEvents.RaiseChanged();
            }
            catch (OperationCanceledException) when (pending.IsCancellationRequested)
            {
                lock (_lock)
                {
                    _state = NextendoSignInState.SignedOut;
                    _lastError = "";
                }
            }
            catch (Exception exception)
            {
                SetError($"登录失败：{exception.GetType().Name}");
            }
            finally
            {
                lock (_lock)
                {
                    if (_pendingCallback == pending)
                    {
                        _pendingCallback = null;
                        _signInUrl = "";
                    }
                }
                pending.Dispose();
                try { listener?.Stop(); } catch (Exception) { }
            }
        }

        // 一次性 code：本地只接受 loopback 回调，state 必须与发起时一致。
        private static async Task<(string Code, string Error)> ReceiveCallbackAsync(TcpListener listener, string expectedState, CancellationToken cancelled)
        {
            using var cts = CancellationTokenSource.CreateLinkedTokenSource(cancelled);
            cts.CancelAfter(TimeSpan.FromMinutes(10));

            TcpClient client;

            try
            {
                client = await listener.AcceptTcpClientAsync(cts.Token).ConfigureAwait(false);
            }
            catch (OperationCanceledException) when (!cancelled.IsCancellationRequested)
            {
                return (null, "登录超时（浏览器里没有完成授权）");
            }

            using TcpClient accepted = client;
            using NetworkStream stream = client.GetStream();
            using StreamReader reader = new(stream, Encoding.ASCII);

            string requestLine = await reader.ReadLineAsync(cts.Token).ConfigureAwait(false) ?? "";
            string header;

            do
            {
                header = await reader.ReadLineAsync(cts.Token).ConfigureAwait(false);
            }
            while (!string.IsNullOrEmpty(header));

            string code = null;
            string error = null;
            bool stateOk = false;

            int queryIndex = requestLine.IndexOf('?');

            if (queryIndex >= 0)
            {
                int spaceIndex = requestLine.IndexOf(' ', queryIndex);
                string query = spaceIndex > queryIndex ? requestLine[(queryIndex + 1)..spaceIndex] : requestLine[(queryIndex + 1)..];

                foreach (string pair in query.Split('&', StringSplitOptions.RemoveEmptyEntries))
                {
                    int eq = pair.IndexOf('=');
                    string key = eq < 0 ? pair : pair[..eq];
                    string value = eq < 0 ? "" : Uri.UnescapeDataString(pair[(eq + 1)..]);

                    switch (key)
                    {
                        case "code": code = value; break;
                        case "error": error = "未获授权"; break;
                        case "state": stateOk = value == expectedState; break;
                    }
                }
            }

            if (!stateOk || !requestLine.StartsWith("GET /callback?", StringComparison.Ordinal) || string.IsNullOrWhiteSpace(code))
            {
                error = "state 缺失或不匹配";
            }

            byte[] body = Encoding.UTF8.GetBytes(
                code != null && error == null
                    ? "<!doctype html><meta charset=utf-8><title>Nextendo</title><p>已收到授权，请回到 Raynex 查看登录结果。"
                    : "<!doctype html><meta charset=utf-8><title>Nextendo</title><p>登录没有完成，请回到 Raynex 重试。");

            byte[] head = Encoding.ASCII.GetBytes(
                "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n" +
                $"Content-Length: {body.Length}\r\nConnection: close\r\n\r\n");

            await stream.WriteAsync(head, cts.Token).ConfigureAwait(false);
            await stream.WriteAsync(body, cts.Token).ConfigureAwait(false);

            return (error == null ? code : null, error);
        }

        private static async Task<bool> ExchangeCodeAsync(NextendoConfig config, string code, string verifier, string redirectUri)
        {

            using HttpRequestMessage request = new(HttpMethod.Post, config.ApiBase + "/api/oauth/token");
            request.Headers.Add("X-Nextendo-Client-Id", config.ClientId);
            request.Content = new FormUrlEncodedContent(new Dictionary<string, string>
            {
                ["grant_type"] = "authorization_code",
                ["code"] = code,
                ["redirect_uri"] = redirectUri,
                ["client_id"] = config.ClientId,
                ["code_verifier"] = verifier,
            });

            using HttpResponseMessage response = await _http.SendAsync(request).ConfigureAwait(false);

            if (!response.IsSuccessStatusCode)
            {
                SetError($"换取访问令牌失败：HTTP {(int)response.StatusCode}");
                return false;
            }

            using JsonDocument document = JsonDocument.Parse(await response.Content.ReadAsStringAsync().ConfigureAwait(false));
            JsonElement root = document.RootElement;

            string access = GetString(root, "access_token");
            string refresh = GetString(root, "refresh_token");

            if (string.IsNullOrEmpty(access) || string.IsNullOrEmpty(refresh))
            {
                SetError("令牌交换的应答里没有 access_token / refresh_token");
                return false;
            }

            config.AccessToken = access;
            config.RefreshToken = refresh;
            config.AccessExpiry = Expiry(root, 3600);
            return true;
        }

        // 刷新访问令牌（1 小时）并顺带换新的 nx2（24 小时）。每个 refresh_token 只能用一次：新的一定要存下来。
        public static async Task<bool> RefreshAsync()
        {
            NextendoConfig config = NextendoStore.Current;

            if (string.IsNullOrWhiteSpace(config.RefreshToken) || string.IsNullOrWhiteSpace(config.ClientId))
            {
                SetError("没有可用的刷新令牌，请重新登录");
                return false;
            }

            try
            {
                using HttpRequestMessage request = new(HttpMethod.Post, config.ApiBase + "/api/oauth/token");
                request.Headers.Add("X-Nextendo-Client-Id", config.ClientId);
                request.Content = new FormUrlEncodedContent(new Dictionary<string, string>
                {
                    ["grant_type"] = "refresh_token",
                    ["refresh_token"] = config.RefreshToken,
                    ["client_id"] = config.ClientId,
                });

                using HttpResponseMessage response = await _http.SendAsync(request).ConfigureAwait(false);

                if (!response.IsSuccessStatusCode)
                {
                    SetError($"刷新登录失败：HTTP {(int)response.StatusCode}");
                    return false;
                }

                using JsonDocument document = JsonDocument.Parse(await response.Content.ReadAsStringAsync().ConfigureAwait(false));
                JsonElement root = document.RootElement;

                string access = GetString(root, "access_token");
                string refresh = GetString(root, "refresh_token");

                if (string.IsNullOrEmpty(access) || string.IsNullOrEmpty(refresh))
                {
                    SetError("刷新应答里没有新令牌");
                    return false;
                }

                var refreshed = SaveSession(config, latest =>
                {
                    if (latest.RefreshToken != config.RefreshToken) throw new IOException("Superseded refresh");
                    latest.AccessToken = access;
                    latest.RefreshToken = refresh;
                    latest.AccessExpiry = Expiry(root, 3600);
                });

                return await FetchNexTokenAsync(refreshed).ConfigureAwait(false);
            }
            catch (Exception exception)
            {
                SetError($"刷新登录失败：{exception.GetType().Name}");
                return false;
            }
        }

        // GET /api/nex-token：nx2 是游戏登录的唯一凭证，24 小时有效。
        public static Task<bool> FetchNexTokenAsync() => FetchNexTokenAsync(NextendoStore.Current);

        private static async Task<bool> FetchNexTokenAsync(NextendoConfig config, bool signingIn = false)
        {

            try
            {
                using HttpRequestMessage request = new(HttpMethod.Get, config.ApiBase + "/api/nex-token");
                request.Headers.Authorization = new AuthenticationHeaderValue("Bearer", config.AccessToken);
                request.Headers.Add("X-Nextendo-Client-Id", config.ClientId);

                using HttpResponseMessage response = await _http.SendAsync(request).ConfigureAwait(false);

                if (!response.IsSuccessStatusCode)
                {
                    SetError($"获取游戏令牌失败：HTTP {(int)response.StatusCode}");
                    return false;
                }

                using JsonDocument document = JsonDocument.Parse(await response.Content.ReadAsStringAsync().ConfigureAwait(false));
                JsonElement root = document.RootElement;

                string nexToken = GetString(root, "nex_token");
                ulong pid = GetUInt64(root, "pid");

                if (string.IsNullOrEmpty(nexToken) || pid == 0)
                {
                    SetError("游戏令牌应答里没有 nex_token / pid");
                    return false;
                }

                SaveSession(config, latest =>
                {
                    if (signingIn)
                    {
                        latest.Generation++;
                        latest.OnlineBlocked = false;
                        latest.AccessToken = config.AccessToken;
                        latest.RefreshToken = config.RefreshToken;
                        latest.AccessExpiry = config.AccessExpiry;
                        latest.BaasUserId = config.BaasUserId;
                        latest.Username = config.Username;
                        latest.FriendCode = config.FriendCode;
                    }
                    else if (latest.Pid != pid || latest.AccessToken != config.AccessToken || latest.NexToken != config.NexToken)
                    {
                        throw new IOException("Superseded game session");
                    }
                    latest.NexToken = nexToken;
                    latest.NexExpiry = Expiry(root, 86400);
                    latest.Pid = pid;
                    latest.Username = GetString(root, "username") ?? latest.Username;
                    latest.FriendCode = GetString(root, "friend_code") ?? latest.FriendCode;
                });

                lock (_lock)
                {
                    _state = NextendoSignInState.SignedIn;
                }
                NextendoEvents.RaiseChanged();

                return true;
            }
            catch (Exception exception)
            {
                SetError($"获取游戏令牌失败：{exception.GetType().Name}");
                return false;
            }
        }

        // GET /api/me：账号身份（pid / 用户名 / 好友码 / 动森要的 BAAS 用户 id）。
        private static async Task FetchIdentityAsync(NextendoConfig config)
        {

            try
            {
                using HttpRequestMessage request = new(HttpMethod.Get, config.ApiBase + "/api/me");
                request.Headers.Authorization = new AuthenticationHeaderValue("Bearer", config.AccessToken);

                using HttpResponseMessage response = await _http.SendAsync(request).ConfigureAwait(false);

                if (!response.IsSuccessStatusCode)
                {
                    return;
                }

                using JsonDocument document = JsonDocument.Parse(await response.Content.ReadAsStringAsync().ConfigureAwait(false));
                JsonElement root = document.RootElement;

                if (!root.TryGetProperty("account", out JsonElement account))
                {
                    return;
                }

                config.Username = GetString(account, "username");
                config.FriendCode = GetString(account, "friend_code");
                config.BaasUserId = GetString(account, "nsa") ?? GetString(root, "nsa");
            }
            catch (Exception)
            {
                // 身份接口失败不挡住登录：nx2 拿到就能进游戏，好友码 / 用户名下次再补。
            }
        }

        // 先按发起请求时的账号清除本机会话，撤销使用锁内读到的最新刷新令牌。
        public static Task SignOutAsync() => SignOutAsync(NextendoStore.Current);

        internal static void BeginSignOut()
        {
            var config = NextendoStore.Current;
            _ = Task.Run(async () =>
            {
                try { await SignOutAsync(config).ConfigureAwait(false); }
                catch (Exception) { SetError("无法保存退出状态，请检查可用空间后重试。"); }
            });
        }

        private static async Task SignOutAsync(NextendoConfig config)
        {
            string refresh = null;
            SaveSession(config, latest =>
            {
                refresh = latest.RefreshToken;
                latest.AccessToken = null;
                latest.RefreshToken = null;
                latest.AccessExpiry = null;
                latest.NexToken = null;
                latest.NexExpiry = null;
                latest.Pid = 0;
                latest.Username = null;
                latest.FriendCode = null;
                latest.BaasUserId = null;
                latest.OnlineBlocked = false;
                latest.Generation++;
            });

            StopHeartbeat();
            lock (_lock)
            {
                _state = NextendoSignInState.SignedOut;
                _lastError = "";
            }

            NextendoEvents.RaiseChanged();

            if (!string.IsNullOrEmpty(refresh) && !string.IsNullOrEmpty(config.ApiBase))
            {
                try
                {
                    using HttpRequestMessage request = new(HttpMethod.Post, config.ApiBase + "/api/oauth/revoke");
                    request.Headers.Add("X-Nextendo-Client-Id", config.ClientId);
                    request.Content = new FormUrlEncodedContent(new Dictionary<string, string>
                    {
                        ["token"] = refresh,
                    });

                    using HttpResponseMessage response = await _http.SendAsync(request).ConfigureAwait(false);
                }
                catch (Exception)
                {
                    // 网络不可用时也必须清本机会话。
                }
            }
        }

        // 90 秒心跳：把模拟器标成在线；令牌快过期时先刷新；每 10 分钟问一次账号状态（撤销 / 在线是否被拒）。
        private static void StartHeartbeat()
        {
            lock (_lock)
            {
                _heartbeat ??= new Timer(static _ => _ = HeartbeatAsync(), null, TimeSpan.Zero, TimeSpan.FromSeconds(90));
            }
        }

        internal static void StopHeartbeat()
        {
            lock (_lock)
            {
                _heartbeat?.Dispose();
                _heartbeat = null;
            }
        }

        private static async Task HeartbeatAsync()
        {
            if (Interlocked.Exchange(ref _heartbeatBusy, 1) != 0)
            {
                return;
            }

            try
            {
                NextendoConfig config = NextendoStore.Current;

                if (!config.Enabled || config.Pid == 0)
                {
                    return;
                }

                // 访问令牌剩不到 5 分钟就刷新（顺带换 nx2）。
                if (DateTime.TryParse(config.AccessExpiry, CultureInfo.InvariantCulture, DateTimeStyles.RoundtripKind, out DateTime accessExpiry) &&
                    DateTime.UtcNow > accessExpiry - TimeSpan.FromMinutes(5))
                {
                    if (!await RefreshAsync().ConfigureAwait(false))
                    {
                        return;
                    }

                    config = NextendoStore.Current;
                }

                if (string.IsNullOrEmpty(config.NexToken))
                {
                    return;
                }

                using (HttpRequestMessage session = new(HttpMethod.Post, config.ApiBase + "/api/nex-session"))
                {
                    session.Headers.Authorization = new AuthenticationHeaderValue("Bearer", config.NexToken);
                    using HttpResponseMessage response = await _http.SendAsync(session).ConfigureAwait(false);

                    if (response.StatusCode == HttpStatusCode.Unauthorized)
                    {
                        // nx2 失效：重新换一次；还不行就要求重新登录。
                        if (!await FetchNexTokenAsync(config).ConfigureAwait(false))
                        {
                            SaveSession(config, latest =>
                            {
                                if (latest.NexToken == config.NexToken) latest.NexExpiry = DateTime.UnixEpoch.ToString("O");
                            });
                            SetError("游戏令牌已失效，请重新登录");
                            return;
                        }
                    }
                }

                if (DateTime.UtcNow >= _nextSessionCheck)
                {
                    _nextSessionCheck = DateTime.UtcNow + TimeSpan.FromMinutes(10);
                    await CheckAccountStateAsync(config).ConfigureAwait(false);
                }
            }
            catch (Exception)
            {
                // 心跳失败不打断游戏；下一轮再试。
            }
            finally
            {
                Interlocked.Exchange(ref _heartbeatBusy, 0);
                NextendoHooks.Sync();
            }
        }

        // /api/session-status 与 /api/online-status：玩家从网站撤销会话 / 账号状态变化时同步到本机。
        internal static async Task CheckAccountStateAsync(NextendoConfig config)
        {

            using HttpRequestMessage session = new(HttpMethod.Get, config.ApiBase + "/api/session-status");
            session.Headers.Authorization = new AuthenticationHeaderValue("Bearer", config.NexToken);
            using HttpResponseMessage sessionResponse = await _http.SendAsync(session).ConfigureAwait(false);

            if (sessionResponse.IsSuccessStatusCode)
            {
                using JsonDocument document = JsonDocument.Parse(await sessionResponse.Content.ReadAsStringAsync().ConfigureAwait(false));
                JsonElement root = document.RootElement;

                if (root.TryGetProperty("revoked", out JsonElement revoked) && revoked.ValueKind == JsonValueKind.True)
                {
                    if (NextendoStore.SameAccount(NextendoStore.Current, config) &&
                        NextendoStore.Current.NexToken == config.NexToken)
                        await SignOutAsync(config).ConfigureAwait(false);
                    return;
                }
            }

            using HttpRequestMessage online = new(HttpMethod.Get, config.ApiBase + "/api/online-status");
            online.Headers.Authorization = new AuthenticationHeaderValue("Bearer", config.NexToken);
            using HttpResponseMessage onlineResponse = await _http.SendAsync(online).ConfigureAwait(false);

            if (!onlineResponse.IsSuccessStatusCode)
            {
                return;
            }

            using JsonDocument onlineDocument = JsonDocument.Parse(await onlineResponse.Content.ReadAsStringAsync().ConfigureAwait(false));
            JsonElement onlineRoot = onlineDocument.RootElement;

            bool allow = !onlineRoot.TryGetProperty("allow", out JsonElement allowElement) || allowElement.ValueKind != JsonValueKind.False;
            string reason = GetString(onlineRoot, "reason") ?? "";

            bool changed = config.OnlineBlocked == allow;

            SaveSession(config, latest =>
            {
                if (latest.NexToken == config.NexToken) latest.OnlineBlocked = !allow;
            });

            if (changed)
            {
                NextendoEvents.RaiseChanged();
            }

            if (!allow)
            {
                SetError(ReasonText(reason));
            }
        }

        private static string ReasonText(string reason) => reason switch
        {
            "unknown" => "账号不存在",
            "disabled" => "账号已停用",
            "suspended" => "账号被封禁",
            "unverified" => "邮箱未验证",
            "discord_unlinked" => "未绑定 Discord",
            "elsewhere" => "账号在别处在线",
            _ => "在线联机被拒绝",
        };

        private static bool OpenBrowser(string url)
        {
            try
            {
                if (OperatingSystem.IsWindows() || OperatingSystem.IsMacOS() || OperatingSystem.IsLinux())
                {
                    Process.Start(new ProcessStartInfo(url) { UseShellExecute = true });

                    return true;
                }
            }
            catch (Exception)
            {
                // 交给调用方报错。
            }

            return false;
        }

        private static string CreateCodeVerifier() => Base64Url(RandomNumberGenerator.GetBytes(48));

        private static string Base64Url(ReadOnlySpan<byte> data) =>
            Convert.ToBase64String(data).TrimEnd('=').Replace('+', '-').Replace('/', '_');

        private static string Expiry(JsonElement root, int defaultSeconds)
        {
            int seconds = defaultSeconds;

            if (root.TryGetProperty("expires_in", out JsonElement element))
            {
                if (element.ValueKind == JsonValueKind.Number && element.TryGetInt32(out int value))
                {
                    seconds = value;
                }
                else if (element.ValueKind == JsonValueKind.String && int.TryParse(element.GetString(), out int parsed))
                {
                    seconds = parsed;
                }
            }

            return DateTime.UtcNow.AddSeconds(seconds).ToString("O", CultureInfo.InvariantCulture);
        }

        private static string GetString(JsonElement element, string name)
        {
            if (element.ValueKind != JsonValueKind.Object || !element.TryGetProperty(name, out JsonElement value))
            {
                return null;
            }

            return value.ValueKind switch
            {
                JsonValueKind.String => value.GetString(),
                JsonValueKind.Number => value.GetRawText(),
                _ => null,
            };
        }

        private static ulong GetUInt64(JsonElement element, string name)
        {
            string text = GetString(element, name);

            return text != null && ulong.TryParse(text, NumberStyles.None, CultureInfo.InvariantCulture, out ulong value) ? value : 0;
        }

        // 所有会话写盘都经由这里：同一把锁里读改写，保存后让 HLE 钩子看到最新状态。
        private static NextendoConfig SaveSession(NextendoConfig expected, Action<NextendoConfig> mutate)
        {
            try
            {
                lock (_lock) return NextendoStore.Update(expected, mutate);
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException)
            {
                SetError("未能保存在线账号，请重新打开设置检查登录状态");
                NextendoEvents.RaiseChanged();
                throw;
            }
        }

        private static void SetError(string message)
        {
            lock (_lock)
            {
                _lastError = message ?? "";
                _state = NextendoSignInState.Error;
            }
        }
    }
}
