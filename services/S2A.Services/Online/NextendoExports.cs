using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json;
using System.Threading.Tasks;

namespace S2A.Services.Online
{
    // 启动器（Mac / Windows / Linux / 安卓 / iOS / 鸿蒙）用的 C 接口：在线联机页读状态、发起登录、退出。
    //
    // 返回约定：状态 0 未启用 / 1 未登录 / 2 登录中 / 3 已登录 / 4 出错；SignIn 1 = 已开始、0 = 没开始（已在登录 / 已登录 / 没配应用 ID）。
    // 字符串（账号 JSON、最后错误）是 UTF-8 的静态缓冲区，调用方只读、不要释放；下次调用会被覆盖。
    // 登录在后台线程跑（打开系统浏览器 + 127.0.0.1 回环），界面轮询 Status / LastError，不要在主线程等。
    public static unsafe class NextendoExports
    {
        private static IntPtr _accountJson;
        private static IntPtr _lastError;
        private static IntPtr _signInUrl;

        [UnmanagedCallersOnly(EntryPoint = "S2A_NextendoStatus")]
        public static int Status() => (int)NextendoSession.SettingsState;

        // 1 表示读回的开关已持久化，0 表示操作没有完成。
        [UnmanagedCallersOnly(EntryPoint = "S2A_NextendoSetEnabled")]
        public static int SetEnabled(int enabled) => NextendoSession.SetEnabled(enabled != 0) ? 1 : 0;

        [UnmanagedCallersOnly(EntryPoint = "S2A_NextendoCancelSignIn")]
        public static void CancelSignIn() => NextendoSession.CancelSignIn();

        [UnmanagedCallersOnly(EntryPoint = "S2A_NextendoSignInStart")]
        public static int SignInStart() => NextendoSession.StartSignIn() ? 1 : 0;

        // 移动端：只起本地回调监听、不自己开浏览器；启动器拿 SignInUrl 用系统浏览器控件打开。
        [UnmanagedCallersOnly(EntryPoint = "S2A_NextendoSignInStartHeadless")]
        public static int SignInStartHeadless() => NextendoSession.StartSignIn(openBrowser: false) ? 1 : 0;

        // 正在登录的授权地址（UTF-8，静态缓冲区）；没在登录时为空串。
        [UnmanagedCallersOnly(EntryPoint = "S2A_NextendoSignInUrl")]
        public static byte* SignInUrl() => Utf8(ref _signInUrl, NextendoSession.SignInUrl);

        [UnmanagedCallersOnly(EntryPoint = "S2A_NextendoSignOut")]
        public static int SignOut()
        {
            NextendoSession.BeginSignOut();

            return 0;
        }

        [UnmanagedCallersOnly(EntryPoint = "S2A_NextendoRefresh")]
        public static int Refresh()
        {
            _ = Task.Run(NextendoSession.RefreshAsync);

            return 0;
        }

        // 已登录账号：{"pid":...,"username":"...","friendCode":"SW-....","onlineBlocked":false}；未登录返回 null。
        [UnmanagedCallersOnly(EntryPoint = "S2A_NextendoAccountJson")]
        public static byte* AccountJson()
        {
            if (!NextendoSession.IsLinked)
            {
                return null;
            }

            NextendoIdentity identity = NextendoSession.Identity;

            // 玩家包是 NativeAOT：手写 JSON，不用反射式序列化。
            using MemoryStream stream = new();
            using (Utf8JsonWriter writer = new(stream))
            {
                writer.WriteStartObject();
                writer.WriteNumber("pid", identity.Pid);
                writer.WriteString("username", identity.Username ?? "");
                writer.WriteString("friendCode", identity.FriendCode ?? "");
                writer.WriteBoolean("onlineBlocked", identity.OnlineBlocked);
                writer.WriteEndObject();
            }

            return Utf8(ref _accountJson, Encoding.UTF8.GetString(stream.ToArray()));
        }

        // 最后一次失败的人话原因（没有错误返回空串）。
        [UnmanagedCallersOnly(EntryPoint = "S2A_NextendoLastError")]
        public static byte* LastError() => Utf8(ref _lastError, NextendoSession.LastError ?? "");

        private static byte* Utf8(ref IntPtr buffer, string text)
        {
            byte[] bytes = Encoding.UTF8.GetBytes(text + "\0");

            if (buffer != IntPtr.Zero)
            {
                Marshal.FreeHGlobal(buffer);
            }

            buffer = Marshal.AllocHGlobal(bytes.Length);
            Marshal.Copy(bytes, 0, buffer, bytes.Length);

            return (byte*)buffer;
        }
    }
}
