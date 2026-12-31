// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
using System.IO;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using S2A.Services.Online;

namespace S2A.Android.Aot;

internal static class AndroidNextendo
{
    // Android arm64 的 struct flock。局内 Java 和 NativeAOT 同进程，普通 POSIX 记录锁
    // 按进程合并。OFD 锁按打开的文件描述区分，与 FileChannel 的首字节写锁互斥。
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

    [ModuleInitializer]
    internal static void Register() => NextendoStore.OpenWriterLock = Open;

    private static FileStream Open(string path)
    {
        var stream = new FileStream(path, FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.ReadWrite);
        try
        {
            const int OfdSetLock = 37;
            var range = new FileRange { Type = 1, Length = 1 }; // F_WRLCK, SEEK_SET
            if (fcntl(stream.SafeFileHandle.DangerousGetHandle().ToInt32(), OfdSetLock, ref range) != 0)
                throw new IOException($"Nextendo lock failed ({Marshal.GetLastPInvokeError()})");
            return stream;
        }
        catch
        {
            stream.Dispose();
            throw;
        }
    }
}
