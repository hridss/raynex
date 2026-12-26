// DMA launch 语义单测（上游 3ab1e5 合入后 DmaClass 的行为）。真 GpuContext / MemoryManager / BufferCache / 物理内存，渲染器是桩。
// 期望（不跑被测实现就能定）：
//   ① DataTransferType.None（LaunchDma 低两位 = 0）这次 launch 只要同步、不拷贝：同名参数下渲染器建缓冲 0 次、目标字节不变；
//      正对照 同参数 DataTransferType=Pipelined（arg 0x181）→ 进拷贝路径（建缓冲 ≥ 1 次）。合入前不看这两位 → ① 红
//   ② remap 目标两个分量都是 ConstA：目标区按分量宽度填 ConstA（上游 3ab1e5 才支持多分量常量）；
//      正对照 目标 Y 取自源（DstY=SrcY）→ 不填充、目标字节不变。合入前只认单分量 4 字节 → ② 红
// 用法：bash tests/gpu_dma_launch_test.sh。退出码 0 = 全过
using Ryujinx.Common.Configuration;
using Ryujinx.Graphics.Device;
using Ryujinx.Graphics.GAL;
using Ryujinx.Graphics.Gpu;
using Ryujinx.Graphics.Gpu.Memory;
using Ryujinx.Memory;
using System;
using System.Collections.Generic;
using System.Reflection;
using System.Runtime.InteropServices;
using Ryujinx.Memory.Tracking;

public static class P
{
    const BindingFlags Any = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;

    /// <summary>IPipeline 的录音桩：记下每个被调的方法名，返回默认值</summary>
    class Recorder : DispatchProxy
    {
        public readonly List<string> Calls = new();

        protected override object Invoke(MethodInfo m, object[] a)
        {
            Calls.Add(m.Name);
            Type t = m.ReturnType;
            if (t == typeof(void)) return null;
            if (t.IsInterface) return Create(t, typeof(Recorder));
            return t.IsValueType ? Activator.CreateInstance(t) : null;
        }
    }

    sealed class StubRenderer : IRenderer
    {
        ulong _next = 1;
        public int BufferCreates;
        public IPipeline Pipeline { get; } = DispatchProxy.Create<IPipeline, Recorder>();
        public Recorder Pipe => (Recorder)(object)Pipeline;   // 生成类型的基类就是 Recorder，运行时转得回来

        BufferHandle NewBuf() { ulong v = _next++; return System.Runtime.CompilerServices.Unsafe.As<ulong, BufferHandle>(ref v); }
        static T Stub<T>() where T : class => (T)(object)DispatchProxy.Create<T, Recorder>();
        public event EventHandler<ScreenCaptureImageInfo> ScreenCaptured { add { } remove { } }
        public bool PreferThreading => false;
        public IWindow Window { get; } = Stub<IWindow>();
        public uint ProgramCount => 0;
        public void BackgroundContextAction(Action action, bool alwaysBackground = false) => action();
        public BufferHandle CreateBuffer(int size, BufferAccess access = BufferAccess.Default) { BufferCreates++; return NewBuf(); }
        public BufferHandle CreateBuffer(nint pointer, int size) { BufferCreates++; return NewBuf(); }
        public BufferHandle CreateBufferSparse(ReadOnlySpan<BufferRange> storageBuffers) { BufferCreates++; return NewBuf(); }
        public IImageArray CreateImageArray(int size, bool isBuffer) => Stub<IImageArray>();
        public IProgram CreateProgram(ShaderSource[] shaders, ShaderInfo info) => Stub<IProgram>();
        public ISampler CreateSampler(SamplerCreateInfo info) => Stub<ISampler>();
        public ITexture CreateTexture(TextureCreateInfo info) => Stub<ITexture>();
        public ITextureArray CreateTextureArray(int size, bool isBuffer) => Stub<ITextureArray>();
        public bool PrepareHostMapping(nint address, ulong size) => false;
        public void CreateSync(ulong id, bool strict) { }
        public void DeleteBuffer(BufferHandle buffer) { }
        public PinnedSpan<byte> GetBufferData(BufferHandle buffer, int offset, int size) => default;
        public Capabilities GetCapabilities() => default;
        public ulong GetCurrentSync() => 0;
        public HardwareInfo GetHardwareInfo() => default;
        public IProgram LoadProgramBinary(byte[] programBinary, bool hasFragmentShader, ShaderInfo info) => Stub<IProgram>();
        public void SetBufferData(BufferHandle buffer, int offset, ReadOnlySpan<byte> data) { }
        public void UpdateCounters() { }
        public void PreFrame() { }
        public ICounterEvent ReportCounter(CounterType type, EventHandler<ulong> resultHandler, float divisor, bool hostReserved) => Stub<ICounterEvent>();
        public void ResetCounter(CounterType type) { }
        public void RunLoop(System.Threading.ThreadStart gpuLoop) => gpuLoop();
        public void WaitSync(ulong id) { }
        public void Initialize(GraphicsDebugLevel logLevel) { }
        public void SetInterruptAction(Action<Action> interruptAction) { }
        public void Screenshot() { }
        public void Dispose() { }
    }

    const ulong CpuMemSize = 0x400000;
    const ulong SrcPa = 0x100000, DstPa = 0x200000;
    const ulong SrcVa = 0x600000, DstVa = 0x700000;
    const int Size = 0x400;

    // LaunchDma 参数位：DataTransferType 低 2 位（0 None / 1 Pipelined），bit7 源线性，bit8 目标线性，bit10 remap
    const uint LinearBoth = (1u << 7) | (1u << 8);
    const uint None = 0, Pipelined = 1;
    const uint Remap = 1u << 10;

    // 不跟踪读提供者：填充分量时 GetWritableRegion 走它取旧字节（不给就退借页直读并打一行【红】）。
    // 这里地址不恒等（客体内存是单独的 MemoryBlock），按 CPU 内存管理器的视图取。
    static Ryujinx.Cpu.Jit.MemoryManager CpuMem;
    static unsafe void ReadUntracked(ulong va, byte* dst, int n) => CpuMem.GetSpan(va, n).CopyTo(new Span<byte>(dst, n));

    static unsafe int Main()
    {
        int fail = 0, n = 0;
        void Check(string name, string want, string got)
        {
            bool ok = want == got; n++; fail += ok ? 0 : 1;
            Console.WriteLine($"{name}：期望 {want} → 真结果 {got} {(ok ? "✓" : "✗")}");
        }

        MemoryTracking.S2AReadUntracked = &ReadUntracked;

        var renderer = new StubRenderer();
        var ctx = new GpuContext(renderer, null);
        ctx.SetGpuThread();

        using var backing = new MemoryBlock(CpuMemSize);
        var cpuMem = new Ryujinx.Cpu.Jit.MemoryManager(backing, CpuMemSize);
        cpuMem.Map(0x100000, 0x0, 0x200000, MemoryMapFlags.None);
        CpuMem = cpuMem;

        var phys = new PhysicalMemory(ctx, cpuMem);
        var gmm = new MemoryManager(phys, CpuMemSize);
        gmm.Map(SrcPa, SrcVa, Size, PteKind.Pitch);   // Map(pa, va, …)
        gmm.Map(DstPa, DstVa, Size, PteKind.Pitch);

        // 真 GpuChannel → GPFifoProcessor → DmaClass（都是 internal，按字段取）
        var channel = (GpuChannel)Activator.CreateInstance(typeof(GpuChannel), Any, null, [ctx], null);
        channel.BindMemory(gmm);
        object processor = typeof(GpuChannel).GetField("_processor", Any).GetValue(channel);
        object dma = processor.GetType().GetField("_dmaClass", Any).GetValue(processor);
        var dev = (IDeviceState)dma;

        Type state = typeof(GpuContext).Assembly.GetType("Ryujinx.Graphics.Gpu.Engine.Dma.DmaClassState", true);
        int Off(string f) => (int)Marshal.OffsetOf(state, f);
        void W(string f, uint v) => dev.Write(Off(f), unchecked((int)v));

        ReadOnlySpan<byte> SrcBytes() => cpuMem.GetSpan(SrcPa, Size);
        ReadOnlySpan<byte> DstBytes() => cpuMem.GetSpan(DstPa, Size);

        // 一次线性 → 线性的 launch：先摆好寄存器，最后写 LaunchDma 触发
        void Launch(uint arg, uint lineLength = Size, uint remapComponents = 0, uint constA = 0)
        {
            byte[] src = new byte[Size], dst = new byte[Size];
            src.AsSpan().Fill(0xAB);
            dst.AsSpan().Fill(0xCD);
            cpuMem.Write(SrcPa, src);
            cpuMem.Write(DstPa, dst);
            renderer.BufferCreates = 0;
            renderer.Pipe.Calls.Clear();
            W("SetRemapComponents", remapComponents);
            W("SetRemapConstA", constA);
            W("PitchIn", (uint)Size);
            W("PitchOut", (uint)Size);
            W("LineLengthIn", lineLength);
            W("LineCount", 1);
            W("OffsetInUpper", (uint)(SrcVa >> 32));
            W("OffsetInLower", (uint)SrcVa);
            W("OffsetOutUpper", (uint)(DstVa >> 32));
            W("OffsetOutLower", (uint)DstVa);
            W("LaunchDma", arg);
        }

        // 渲染器收到的拷贝 / 填充调用次数（BufferCache 复用缓冲时 CreateBuffer 不涨，所以按 IPipeline 的调用核）
        int Copies() => renderer.Pipe.Calls.FindAll(c => c == "CopyBuffer" || c == "ClearBuffer").Count;

        static bool AllEqual(ReadOnlySpan<byte> span, byte want)
        {
            foreach (byte b in span) if (b != want) return false;
            return true;
        }

        static bool AllUInt(ReadOnlySpan<byte> span, uint want)
        {
            foreach (uint v in MemoryMarshal.Cast<byte, uint>(span)) if (v != want) return false;
            return true;
        }

        // —— ① DataTransferType.None：只同步不拷贝 ——
        {
            Launch(LinearBoth | None);
            Check("① 线性→线性 DataTransferType.None：渲染器收到拷贝类调用次数 / 目标区仍是原值 / 目标区等于源（不该拷进去）", "0 / True / False",
                $"{Copies()} / {AllEqual(DstBytes(), 0xCD)} / {DstBytes().SequenceEqual(SrcBytes())}");
        }

        // —— ① 正对照：同参数 Pipelined，确实进拷贝路径（桩渲染器不回写客内存，所以只核建缓冲次数） ——
        {
            Launch(LinearBoth | Pipelined);
            Check("① 正对照 线性→线性 DataTransferType.Pipelined：渲染器收到拷贝类调用次数 > 0", "True", $"{Copies() > 0}");
        }

        // —— ② remap 目标两分量都是 ConstA：按分量宽度 4 填 ConstA ——
        {
            const uint ConstA = 0x11223344;
            // DstX=ConstA(4)、DstY=ConstA(4)<<4、ComponentSize=Four(3)<<16、NumSrc=One(0)<<20、NumDst=Two(1)<<24
            const uint Components = 4 | (4 << 4) | (3 << 16) | (1 << 24);
            Launch(LinearBoth | Remap | Pipelined, lineLength: 0x40, remapComponents: Components, constA: ConstA);
            bool filled = AllUInt(DstBytes()[..0x100], ConstA);
            bool tail = AllEqual(DstBytes()[0x100..], 0xCD);
            Check("② reset 目标两分量 ConstA：前 0x100 字节全为 ConstA / 之后不动 / 渲染器 ClearBuffer 被调",
                "True / True / True", $"{filled} / {tail} / {renderer.Pipe.Calls.Contains("ClearBuffer")}");
        }

        // —— ② 正对照：目标 Y 取自源，不是全常量 → 不走填充，目标字节不变 ——
        {
            // DstX=ConstA(4)、DstY=SrcY(1)<<4、ComponentSize=Four(3)<<16、NumSrc=One<<20、NumDst=Two<<24
            const uint Components = 4 | (1 << 4) | (3 << 16) | (1 << 24);
            Launch(LinearBoth | Remap | Pipelined, lineLength: 0x40, remapComponents: Components, constA: 0x11223344);
            Check("② 正对照 目标分量非全常量：走拷贝（目标被改写，不再是原值）/ 渲染器 ClearBuffer 没被调",
                "False / False", $"{AllEqual(DstBytes(), 0xCD)} / {renderer.Pipe.Calls.Contains("ClearBuffer")}");
        }

        MemoryTracking.S2AReadUntracked = null;
        Console.WriteLine($"gpu_dma_launch：{n} 项，失败 {fail}");
        Console.Out.Flush();
        return fail == 0 ? 0 : 1;
    }
}
