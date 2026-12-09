using Ryujinx.Graphics.Shader.Decoders;
using Ryujinx.Graphics.Shader.IntermediateRepresentation;
using Ryujinx.Graphics.Shader.Translation;

using static Ryujinx.Graphics.Shader.Instructions.InstEmitHelper;
using static Ryujinx.Graphics.Shader.IntermediateRepresentation.OperandHelper;

namespace Ryujinx.Graphics.Shader.Instructions
{
    static partial class InstEmit
    {
        public static void BfeR(EmitterContext context)
        {
            InstBfeR op = context.GetOp<InstBfeR>();

            Operand srcA = GetSrcReg(context, op.SrcA);
            Operand srcB = GetSrcReg(context, op.SrcB);

            EmitBfe(context, srcA, srcB, op.Dest, op.Brev, op.Signed);
        }

        public static void BfeI(EmitterContext context)
        {
            InstBfeI op = context.GetOp<InstBfeI>();

            Operand srcA = GetSrcReg(context, op.SrcA);
            Operand srcB = GetSrcImm(context, Imm20ToSInt(op.Imm20));

            EmitBfe(context, srcA, srcB, op.Dest, op.Brev, op.Signed);
        }

        public static void BfeC(EmitterContext context)
        {
            InstBfeC op = context.GetOp<InstBfeC>();

            Operand srcA = GetSrcReg(context, op.SrcA);
            Operand srcB = GetSrcCbuf(context, op.CbufSlot, op.CbufOffset);

            EmitBfe(context, srcA, srcB, op.Dest, op.Brev, op.Signed);
        }

        public static void BfiR(EmitterContext context)
        {
            InstBfiR op = context.GetOp<InstBfiR>();

            Operand srcA = GetSrcReg(context, op.SrcA);
            Operand srcB = GetSrcReg(context, op.SrcB);
            Operand srcC = GetSrcReg(context, op.SrcC);

            EmitBfi(context, srcA, srcB, srcC, op.Dest);
        }

        public static void BfiI(EmitterContext context)
        {
            InstBfiI op = context.GetOp<InstBfiI>();

            Operand srcA = GetSrcReg(context, op.SrcA);
            Operand srcB = GetSrcImm(context, Imm20ToSInt(op.Imm20));
            Operand srcC = GetSrcReg(context, op.SrcC);

            EmitBfi(context, srcA, srcB, srcC, op.Dest);
        }

        public static void BfiC(EmitterContext context)
        {
            InstBfiC op = context.GetOp<InstBfiC>();

            Operand srcA = GetSrcReg(context, op.SrcA);
            Operand srcB = GetSrcCbuf(context, op.CbufSlot, op.CbufOffset);
            Operand srcC = GetSrcReg(context, op.SrcC);

            EmitBfi(context, srcA, srcB, srcC, op.Dest);
        }

        public static void BfiRc(EmitterContext context)
        {
            InstBfiRc op = context.GetOp<InstBfiRc>();

            Operand srcA = GetSrcReg(context, op.SrcA);
            Operand srcB = GetSrcReg(context, op.SrcC);
            Operand srcC = GetSrcCbuf(context, op.CbufSlot, op.CbufOffset);

            EmitBfi(context, srcA, srcB, srcC, op.Dest);
        }

        public static void FloR(EmitterContext context)
        {
            InstFloR op = context.GetOp<InstFloR>();

            EmitFlo(context, GetSrcReg(context, op.SrcB), op.Dest, op.NegB, op.Sh, op.Signed);
        }

        public static void FloI(EmitterContext context)
        {
            InstFloI op = context.GetOp<InstFloI>();

            EmitFlo(context, GetSrcImm(context, Imm20ToSInt(op.Imm20)), op.Dest, op.NegB, op.Sh, op.Signed);
        }

        public static void FloC(EmitterContext context)
        {
            InstFloC op = context.GetOp<InstFloC>();

            EmitFlo(context, GetSrcCbuf(context, op.CbufSlot, op.CbufOffset), op.Dest, op.NegB, op.Sh, op.Signed);
        }

        public static void PopcR(EmitterContext context)
        {
            InstPopcR op = context.GetOp<InstPopcR>();

            EmitPopc(context, GetSrcReg(context, op.SrcB), op.Dest, op.NegB);
        }

        public static void PopcI(EmitterContext context)
        {
            InstPopcI op = context.GetOp<InstPopcI>();

            EmitPopc(context, GetSrcImm(context, Imm20ToSInt(op.Imm20)), op.Dest, op.NegB);
        }

        public static void PopcC(EmitterContext context)
        {
            InstPopcC op = context.GetOp<InstPopcC>();

            EmitPopc(context, GetSrcCbuf(context, op.CbufSlot, op.CbufOffset), op.Dest, op.NegB);
        }

        public static void PrmtR(EmitterContext context)
        {
            InstPrmtR op = context.GetOp<InstPrmtR>();

            EmitPrmt(context, GetSrcReg(context, op.SrcA), GetSrcReg(context, op.SrcB), GetSrcReg(context, op.SrcC), op.Dest, op.PMode);
        }

        public static void PrmtI(EmitterContext context)
        {
            InstPrmtI op = context.GetOp<InstPrmtI>();

            EmitPrmt(context, GetSrcReg(context, op.SrcA), GetSrcImm(context, Imm20ToSInt(op.Imm20)), GetSrcReg(context, op.SrcC), op.Dest, op.PMode);
        }

        public static void PrmtC(EmitterContext context)
        {
            InstPrmtC op = context.GetOp<InstPrmtC>();

            EmitPrmt(context, GetSrcReg(context, op.SrcA), GetSrcCbuf(context, op.CbufSlot, op.CbufOffset), GetSrcReg(context, op.SrcC), op.Dest, op.PMode);
        }

        public static void PrmtRc(EmitterContext context)
        {
            InstPrmtRc op = context.GetOp<InstPrmtRc>();

            // RC form: the selector comes from register C, the high source word from the constant buffer.
            EmitPrmt(context, GetSrcReg(context, op.SrcA), GetSrcReg(context, op.SrcC), GetSrcCbuf(context, op.CbufSlot, op.CbufOffset), op.Dest, op.PMode);
        }

        private static void EmitBfe(
            EmitterContext context,
            Operand srcA,
            Operand srcB,
            int rd,
            bool bitReverse,
            bool isSigned)
        {
            if (bitReverse)
            {
                srcA = context.BitfieldReverse(srcA);
            }

            Operand position = context.BitwiseAnd(srcB, Const(0xff));

            Operand size = context.BitfieldExtractU32(srcB, Const(8), Const(8));

            Operand res = isSigned
                ? context.BitfieldExtractS32(srcA, position, size)
                : context.BitfieldExtractU32(srcA, position, size);

            context.Copy(GetDest(rd), res);

            // TODO: CC, X, corner cases.
        }

        private static void EmitBfi(EmitterContext context, Operand srcA, Operand srcB, Operand srcC, int rd)
        {
            Operand position = context.BitwiseAnd(srcB, Const(0xff));

            Operand size = context.BitfieldExtractU32(srcB, Const(8), Const(8));

            Operand res = context.BitfieldInsert(srcC, srcA, position, size);

            context.Copy(GetDest(rd), res);
        }

        private static void EmitFlo(EmitterContext context, Operand src, int rd, bool invert, bool sh, bool isSigned)
        {
            Operand srcB = context.BitwiseNot(src, invert);

            Operand res;

            if (sh)
            {
                res = context.FindLSB(context.BitfieldReverse(srcB));
            }
            else
            {
                res = isSigned
                    ? context.FindMSBS32(srcB)
                    : context.FindMSBU32(srcB);
            }

            context.Copy(GetDest(rd), res);
        }

        // Byte indices (nibble i = source byte for result byte i) of the fixed PRMT modes, indexed by selector bits 1:0
        // (PTX ISA "prmt": f4e, b4e, rc8, ecl, ecr, rc16).
        private static readonly int[][] _prmtModeTables =
        {
            null,
            new[] { 0x3210, 0x4321, 0x5432, 0x6543 }, // F4e
            new[] { 0x5670, 0x6701, 0x7012, 0x0123 }, // B4e
            new[] { 0x0000, 0x1111, 0x2222, 0x3333 }, // Rc8
            new[] { 0x3210, 0x3211, 0x3222, 0x3333 }, // Ecl
            new[] { 0x0000, 0x1110, 0x2210, 0x3210 }, // Ecr
            new[] { 0x1010, 0x3232, 0x1010, 0x3232 }, // Rc16
        };

        // PRMT Rd, a, sel, c: result byte i is byte s & 7 of the pair {c:a} (a = bytes 0-3, c = bytes 4-7).
        // Default (index) mode: s = nibble i of sel, and s & 8 replicates the picked byte's sign bit instead.
        // Fixed modes: the four byte indices come from the mode's table row picked by sel & 3, without sign replication.
        private static void EmitPrmt(EmitterContext context, Operand srcA, Operand sel, Operand srcC, int rd, PMode mode)
        {
            bool index = mode == 0;

            if (!index && ((int)mode >= _prmtModeTables.Length))
            {
                context.TranslatorContext.GpuAccessor.Log($"Invalid PRMT mode {(int)mode}.");
                return;
            }

            if (!index)
            {
                int[] table = _prmtModeTables[(int)mode];

                if (sel.Type == OperandType.Constant)
                {
                    sel = Const(table[sel.Value & 3]);
                }
                else
                {
                    Operand row = context.BitwiseAnd(sel, Const(3));
                    sel = context.ConditionalSelect(context.ICompareEqual(row, Const(0)), Const(table[0]),
                          context.ConditionalSelect(context.ICompareEqual(row, Const(1)), Const(table[1]),
                          context.ConditionalSelect(context.ICompareEqual(row, Const(2)), Const(table[2]), Const(table[3]))));
                }
            }

            Operand res = Const(0);

            for (int i = 0; i < 4; i++)
            {
                Operand byteValue;

                if (sel.Type == OperandType.Constant)
                {
                    int s = (sel.Value >> (i * 4)) & 0xf;
                    Operand src = (s & 4) != 0 ? srcC : srcA;
                    byteValue = context.BitfieldExtractU32(src, Const((s & 3) * 8), Const(8));

                    if (index && (s & 8) != 0)
                    {
                        byteValue = context.ShiftRightS32(context.ShiftLeft(byteValue, Const(24)), Const(31));
                    }
                }
                else
                {
                    Operand s = context.BitfieldExtractU32(sel, Const(i * 4), Const(4));
                    Operand src = context.ConditionalSelect(context.ICompareNotEqual(context.BitwiseAnd(s, Const(4)), Const(0)), srcC, srcA);
                    byteValue = context.BitfieldExtractU32(src, context.ShiftLeft(context.BitwiseAnd(s, Const(3)), Const(3)), Const(8));

                    if (index)
                    {
                        Operand sign = context.ShiftRightS32(context.ShiftLeft(byteValue, Const(24)), Const(31));
                        byteValue = context.ConditionalSelect(context.ICompareNotEqual(context.BitwiseAnd(s, Const(8)), Const(0)), sign, byteValue);
                    }
                }

                res = context.BitwiseOr(res, context.ShiftLeft(context.BitwiseAnd(byteValue, Const(0xff)), Const(i * 8)));
            }

            context.Copy(GetDest(rd), res);
        }

        private static void EmitPopc(EmitterContext context, Operand src, int rd, bool invert)
        {
            Operand srcB = context.BitwiseNot(src, invert);

            Operand res = context.BitCount(srcB);

            context.Copy(GetDest(rd), res);
        }
    }
}
