// Game volume end to end (tests/android_game_volume_test.sh): the production AAudio session feeds the
// production ring; only Android's AAudio API is fake. Modes (one process each: game_volume.c reads
// S2A_AUDIO_VOLUME once per process, as at game start):
//   unset - S2A_AUDIO_VOLUME not set: what the device gets is byte-identical to what the game queued;
//   half  - S2A_AUDIO_VOLUME=50: every sample is half (int16 truncates toward zero, as the ring does);
//   live  - not set at start, then S2A_AudioSetVolume (the in-game menu) 25 / 0 / 100 between buffers.
using System;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using Ryujinx.Audio.Common;
using S2A.Audio.AAudio;

static unsafe class Program
{
    [DllImport("raynex_android")] private static extern int test_pull(void* audio, int frames);
    [DllImport("raynex_android")] private static extern void S2A_AudioSetVolume(int percent);

    static readonly short[] I16 = { 1000, -1000, 2000, -2000, 32767, -32768, 7, -7 };
    static readonly float[] F32 = { 0.5f, -0.5f, 1f, -1f, 0.25f, -0.25f, 0.1f, -0.1f };
    static ulong _pointer = 100;

    static byte[] Bytes<T>(T[] samples) where T : unmanaged => MemoryMarshal.AsBytes(samples.AsSpan()).ToArray();

    // Queue one buffer and pull exactly its frames from the sink's callback.
    static byte[] Play(AAudioHardwareDeviceSession session, byte[] data, int frames)
    {
        session.QueueBuffer(new AudioBuffer { DataPointer = _pointer++, DataSize = (ulong)data.Length, Data = data });
        byte[] output = new byte[data.Length];
        fixed (byte* p = output)
        {
            if (test_pull(p, frames) != 0) throw new Exception("no AAudio callback registered");
        }
        return output;
    }

    static byte[] Scaled(SampleFormat format, float volume)
    {
        if (format == SampleFormat.PcmInt16)
        {
            var s = new short[I16.Length];
            for (int i = 0; i < s.Length; i++) s[i] = (short)(I16[i] * volume);
            return Bytes(s);
        }
        var f = new float[F32.Length];
        for (int i = 0; i < f.Length; i++) f[i] = F32[i] * volume;
        return Bytes(f);
    }

    static int _checks;
    static void Same(byte[] got, byte[] want, string what)
    {
        _checks++;
        if (!got.AsSpan().SequenceEqual(want)) throw new Exception($"{what}: got {Convert.ToHexString(got)} want {Convert.ToHexString(want)}");
    }

    static int Main(string[] args)
    {
        string path = args[0], mode = args[1];
        IntPtr Resolve(string name, Assembly _, DllImportSearchPath? __) => name == "raynex_android" ? NativeLibrary.Load(path) : IntPtr.Zero;
        NativeLibrary.SetDllImportResolver(typeof(AAudioSink).Assembly, Resolve);
        NativeLibrary.SetDllImportResolver(typeof(Program).Assembly, Resolve);
        foreach (SampleFormat format in new[] { SampleFormat.PcmInt16, SampleFormat.PcmFloat })
        {
            byte[] input = format == SampleFormat.PcmInt16 ? Bytes(I16) : Bytes(F32);
            int frames = I16.Length / 2;
            using var driver = new AAudioHardwareDeviceDriver();
            using var session = new AAudioHardwareDeviceSession(driver, null, format, 48000, 2);
            session.Start();
            switch (mode)
            {
                case "unset":
                    Same(Play(session, input, frames), input, $"{format} unset: unchanged");
                    break;
                case "half":
                    Same(Play(session, input, frames), Scaled(format, 0.5f), $"{format} S2A_AUDIO_VOLUME=50: half");
                    if (format == SampleFormat.PcmInt16)
                    {
                        // The even samples are exactly half of the original values.
                        var even = new short[] { 500, -500, 1000, -1000 };
                        Same(Play(session, input, frames).AsSpan(0, 8).ToArray(), Bytes(even), "int16 half of 1000 / 2000");
                    }
                    break;
                case "live":
                    Same(Play(session, input, frames), input, $"{format} live: unchanged before the menu");
                    S2A_AudioSetVolume(25);
                    Same(Play(session, input, frames), Scaled(format, 0.25f), $"{format} live 25: next buffer is a quarter");
                    S2A_AudioSetVolume(0);
                    byte[] muted = Play(session, input, frames);
                    Same(muted, Scaled(format, 0f), $"{format} live mute: every sample times 0");
                    _checks++;
                    bool silent = format == SampleFormat.PcmInt16
                        ? MemoryMarshal.Cast<byte, short>(muted).IndexOfAnyExcept((short)0) < 0
                        : MemoryMarshal.Cast<byte, float>(muted).ToArray().All(v => v == 0f);   // -0.0 is silence too
                    if (!silent) throw new Exception($"{format} live mute: not silent: {Convert.ToHexString(muted)}");
                    S2A_AudioSetVolume(100);
                    Same(Play(session, input, frames), input, $"{format} live back to 100: unchanged");
                    break;
                default:
                    throw new ArgumentException(mode);
            }
        }
        Console.WriteLine($"Game volume {mode}: {_checks} checks PASS (production AAudio session + ring + game_volume.c)");
        return 0;
    }
}
