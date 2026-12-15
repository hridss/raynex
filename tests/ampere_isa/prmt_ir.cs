// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
// Maxwell PRMT（字节重排）四个发射入口 R / I / C / RC 的实际 IR 严格解释；期望按 PTX ISA prmt 表独立算，不调翻译器。
using System;
using System.Collections.Generic;
using Ryujinx.Graphics.Shader.Decoders;
using Ryujinx.Graphics.Shader.Instructions;
using Ryujinx.Graphics.Shader.IntermediateRepresentation;
using Ryujinx.Graphics.Shader.Translation;

static class Probe
{
    static uint Run(int form, int mode, uint sel, uint a, uint c, out bool constSel)
    {
        // form 0 = R（选择子在 R6），1 = I（立即数），2 = C（常量段 c1[5]），3 = RC（选择子在 RC 的寄存器、高字在常量段）
        ulong baseOp = form switch { 0 => 0x5bc0000000000000UL, 1 => 0x36c0000000000000UL, 2 => 0x4bc0000000000000UL, _ => 0x53c0000000000000UL };
        ulong raw = baseOp | (ulong)mode << 48 | 7UL << 16 | 4UL << 8 | 0UL;
        raw |= form switch
        {
            0 => 6UL << 20 | 5UL << 39,
            1 => ((ulong)sel & 0x7ffff) << 20 | (((ulong)sel >> 19) & 1) << 56 | 5UL << 39,
            2 => 1UL << 34 | 5UL << 20 | 5UL << 39,
            _ => 1UL << 34 | 5UL << 20 | 6UL << 39,
        };
        InstEmitter emit = form switch { 0 => InstEmit.PrmtR, 1 => InstEmit.PrmtI, 2 => InstEmit.PrmtC, _ => InstEmit.PrmtRc };
        var ctx = new EmitterContext();
        ctx.CurrOp = new InstOp(0, raw, default, emit, default);
        emit(ctx);
        constSel = form == 1;
        int G(int r) => ((int)RegisterType.Gpr << 24) | r;
        // 不该被读的寄存器放垃圾值：C 形的 R6、RC 形的 R5（高字该从常量段来）
        var registers = new Dictionary<int, uint> { [G(4)] = a, [G(5)] = form == 3 ? 0x0badf00du : c, [G(6)] = form == 2 ? 0x0badf00du : sel };
        uint cb = form == 2 ? sel : c;   // C 形：常量段 = 选择子；RC 形：常量段 = 高字
        var values = new Dictionary<Operand, uint>();
        uint Read(Operand x) => x.Type switch
        {
            OperandType.Constant => (uint)x.Value,
            OperandType.Register => registers[x.Value],
            OperandType.LocalVariable => values[x],
            OperandType.ConstantBuffer => cb,
            _ => throw new Exception("unsupported operand " + x.Type)
        };
        uint Shift(Instruction inst, uint x, uint n)
        {
            if (n >= 32) throw new Exception("emitted " + inst + " by " + n);
            return inst == Instruction.ShiftLeft ? x << (int)n : inst == Instruction.ShiftRightS32 ? (uint)((int)x >> (int)n) : x >> (int)n;
        }
        foreach (var op in ctx.GetOperations())
        {
            uint x = op.SourcesCount > 0 ? Read(op.GetSource(0)) : 0;
            uint y = op.SourcesCount > 1 ? Read(op.GetSource(1)) : 0;
            uint value = op.Inst switch
            {
                Instruction.Copy => x,
                Instruction.BitwiseAnd => x & y,
                Instruction.BitwiseOr => x | y,
                Instruction.ShiftLeft or Instruction.ShiftRightU32 or Instruction.ShiftRightS32 => Shift(op.Inst, x, y),
                Instruction.CompareEqual => x == y ? uint.MaxValue : 0,
                Instruction.CompareNotEqual => x != y ? uint.MaxValue : 0,
                Instruction.ConditionalSelect => x != 0 ? y : Read(op.GetSource(2)),
                Instruction.BitfieldExtractU32 => BfeU(x, y, Read(op.GetSource(2))),
                _ => throw new Exception("unsupported instruction " + op.Inst)
            };
            if (op.Dest.Type == OperandType.Register) registers[op.Dest.Value] = value;
            else values[op.Dest] = value;
        }
        return registers[G(0)];
    }

    static uint BfeU(uint x, uint off, uint bits)
    {
        if (off >= 32 || bits > 32) throw new Exception($"bfe off={off} bits={bits}");
        return (uint)((x >> (int)off) & (bits == 32 ? uint.MaxValue : (1u << (int)bits) - 1));
    }

    // PTX ISA prmt 表：每行是 sel[1:0] = 0..3 时的 (d.b3, d.b2, d.b1, d.b0)
    static readonly int[,,] Ptx =
    {
        { { 3, 2, 1, 0 }, { 4, 3, 2, 1 }, { 5, 4, 3, 2 }, { 6, 5, 4, 3 } }, // f4e
        { { 5, 6, 7, 0 }, { 6, 7, 0, 1 }, { 7, 0, 1, 2 }, { 0, 1, 2, 3 } }, // b4e
        { { 0, 0, 0, 0 }, { 1, 1, 1, 1 }, { 2, 2, 2, 2 }, { 3, 3, 3, 3 } }, // rc8
        { { 3, 2, 1, 0 }, { 3, 2, 1, 1 }, { 3, 2, 2, 2 }, { 3, 3, 3, 3 } }, // ecl
        { { 0, 0, 0, 0 }, { 1, 1, 1, 0 }, { 2, 2, 1, 0 }, { 3, 2, 1, 0 } }, // ecr
        { { 1, 0, 1, 0 }, { 3, 2, 3, 2 }, { 1, 0, 1, 0 }, { 3, 2, 3, 2 } }, // rc16
    };

    static uint Expected(int mode, uint sel, uint a, uint c)
    {
        byte[] b = new byte[8];
        for (int k = 0; k < 4; k++) { b[k] = (byte)(a >> (k * 8)); b[k + 4] = (byte)(c >> (k * 8)); }
        uint r = 0;
        for (int i = 0; i < 4; i++)
        {
            uint v;
            if (mode == 0)
            {
                uint s = (sel >> (i * 4)) & 0xf;
                v = b[s & 7];
                if ((s & 8) != 0) v = (v & 0x80) != 0 ? 0xffu : 0u;
            }
            else v = b[Ptx[mode - 1, sel & 3, 3 - i]];
            r |= v << (i * 8);
        }
        return r;
    }

    static int Main()
    {
        var rng = new Random(20261208);
        var sels = new List<uint> { 0x3210, 0x7654, 0x0000, 0x4444, 0x8888, 0xfedc, 0x5140, 0xb3a2, 0x1, 0x2, 0x3, 0x7771 };
        for (int k = 0; k < 20; k++) sels.Add((uint)rng.Next(0, 0x10000));
        var pairs = new (uint a, uint c)[] { (0x03020100, 0x07060504), (0x80ff7f01, 0xfe8081c3), (0x12345678, 0x9abcdef0) };
        int total = 0, bad = 0;
        for (int form = 0; form < 4; form++)
        for (int mode = 0; mode <= 6; mode++)
        foreach (uint sel in sels)
        foreach (var p in pairs)
        {
            total++;
            try
            {
                uint got = Run(form, mode, sel, p.a, p.c, out _);
                uint want = Expected(mode, sel, p.a, p.c);
                if (got != want) throw new Exception($"expected {want:x8}, got {got:x8}");
            }
            catch (Exception e) { bad++; if (bad < 12) Console.WriteLine($"FAIL form={form} mode={mode} sel={sel:x4} a={p.a:x8} c={p.c:x8}: {e.Message}"); }
        }
        Console.WriteLine($"PRMT strict emitted IR: {total - bad}/{total}; failures={bad}; CPU only, no GPU execution");
        return bad == 0 ? 0 : 1;
    }
}
