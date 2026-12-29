// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

namespace S2A.Services.Tests
{
    // overlay 的 ResourceSizeTable 补表（S2A.Services/RstbOverlay.cs）：新文件补条目、替换变大的抬条目、
    // SARC 内文件补条目、原版 RSTB 名字表保留；负对照：覆盖层没有文件改动 → 不生成新表。
    public static partial class Program
    {
        [SoloTest("--rstb-overlay")]
        public static int RstbOverlayTest()
        {
            string root = Path.Combine(Path.GetTempPath(), $"s2a_rstb_overlay_{Environment.ProcessId}");
            Directory.CreateDirectory(root);
            int failures = 0;
            void Check(string name, string expected, string actual)
            {
                bool ok = expected == actual;
                if (!ok) failures++;
                Console.WriteLine($"{name}：期望 {expected} → 实 {actual} {(ok ? "✓" : "✗")}");
            }
            static void PutU32(byte[] b, int off, uint v) { b[off] = (byte)v; b[off + 1] = (byte)(v >> 8); b[off + 2] = (byte)(v >> 16); b[off + 3] = (byte)(v >> 24); }
            static uint GetU32(byte[] b, int off) => (uint)(b[off] | b[off + 1] << 8 | b[off + 2] << 16 | b[off + 3] << 24);
            try
            {
                // 原版 RSTB：2 条 CRC + 1 条名字表
                uint crcInfo = RstbOverlay.Crc32("Actor/ActorInfo.product.byml");
                uint crcArmor = RstbOverlay.Crc32("Model/Armor_001.bfres");
                var crcs = new List<(uint, uint)> { (crcInfo, 100), (crcArmor, 5000) };
                crcs.Sort((a, b) => a.Item1.CompareTo(b.Item1));
                byte[] raw = new byte[12 + 2 * 8 + 132];
                raw[0] = (byte)'R'; raw[1] = (byte)'S'; raw[2] = (byte)'T'; raw[3] = (byte)'B';
                PutU32(raw, 4, 2); PutU32(raw, 8, 1);
                for (int i = 0; i < 2; i++) { PutU32(raw, 12 + i * 8, crcs[i].Item1); PutU32(raw, 16 + i * 8, crcs[i].Item2); }
                byte[] nm = Encoding.ASCII.GetBytes("Actor/Physics/SwitchStepL.bphysics");
                Array.Copy(nm, 0, raw, 12 + 16, nm.Length); PutU32(raw, 12 + 16 + 128, 14800);
                byte[] baseFile = RstbOverlay.CompressYaz0Stored(raw);

                // 覆盖层：ActorInfo（Yaz0 解压长度 200000）、变大的 Armor_001（8000 字节）、新 actor 包（SARC + 1 个内部文件）
                string info = Path.Combine(root, "ActorInfo.product.sbyml");
                byte[] infoHdr = new byte[16];
                infoHdr[0] = (byte)'Y'; infoHdr[1] = (byte)'a'; infoHdr[2] = (byte)'z'; infoHdr[3] = (byte)'0';
                infoHdr[4] = unchecked((byte)(200000 >> 24)); infoHdr[5] = unchecked((byte)(200000 >> 16)); infoHdr[6] = unchecked((byte)(200000 >> 8)); infoHdr[7] = unchecked((byte)200000);
                File.WriteAllBytes(info, infoHdr);
                string armor = Path.Combine(root, "Armor_001.sbfres");
                File.WriteAllBytes(armor, new byte[8000]);
                string pack = Path.Combine(root, "NewActor.sbactorpack");
                string inner = "Actor/AS/CoopWait.bas";
                int names = 0x38, dataOff = (names + inner.Length + 1 + 3) & ~3, total = dataOff + 4;
                byte[] sarc = new byte[total];
                sarc[0] = (byte)'S'; sarc[1] = (byte)'A'; sarc[2] = (byte)'R'; sarc[3] = (byte)'C';
                sarc[4] = 0x14; sarc[6] = 0xFF; sarc[7] = 0xFE;
                PutU32(sarc, 0x0C, (uint)dataOff); sarc[0x10] = 0; sarc[0x11] = 1;
                sarc[0x14] = (byte)'S'; sarc[0x15] = (byte)'F'; sarc[0x16] = (byte)'A'; sarc[0x17] = (byte)'T';
                sarc[0x18] = 0x0C; sarc[0x1A] = 1;
                PutU32(sarc, 0x20 + 4, 0x01000000u);   // 名字偏移 0（attr 高 8 位非 0）
                PutU32(sarc, 0x20 + 8, 0); PutU32(sarc, 0x20 + 12, 4);
                sarc[0x30] = (byte)'S'; sarc[0x31] = (byte)'F'; sarc[0x32] = (byte)'N'; sarc[0x33] = (byte)'T';
                sarc[0x34] = 0x08;
                Encoding.ASCII.GetBytes(inner, 0, inner.Length, sarc, names);
                sarc[dataOff] = 1; sarc[dataOff + 3] = 2;
                File.WriteAllBytes(pack, sarc);
                var overlay = new Dictionary<string, string>
                {
                    ["Actor/ActorInfo.product.sbyml"] = info,
                    ["Model/Armor_001.sbfres"] = armor,
                    ["Actor/Pack/NewActor.sbactorpack"] = pack,
                };
                var baseFiles = new HashSet<string>(StringComparer.Ordinal) { "Actor/ActorInfo.product.sbyml", "Model/Armor_001.sbfres" };
                byte[]? built = RstbOverlay.Build(baseFile, overlay, baseFiles);
                Check("有改动时生成新表", "True", (built != null).ToString());
                byte[] d = RstbOverlay.DecompressYaz0(built!)!;
                uint ncrc = GetU32(d, 4), nname = GetU32(d, 8);
                Check("名字表保留", "1", nname.ToString());
                var table = new Dictionary<uint, uint>();
                for (int i = 0; i < ncrc; i++) table[GetU32(d, 12 + i * 8)] = GetU32(d, 16 + i * 8);
                Check("ActorInfo 条目抬高", (((200000 + 31) & ~31) + 65536L).ToString(), table.TryGetValue(crcInfo, out uint vi) ? vi.ToString() : "缺");
                Check("Armor_001 条目抬高", (((8000 + 31) & ~31) + 65536L).ToString(), table.TryGetValue(crcArmor, out uint va) ? va.ToString() : "缺");
                uint crcPack = RstbOverlay.Crc32("Actor/Pack/NewActor.bactorpack");
                Check("新 actor 包补条目", (((total + 31) & ~31) + 65536L).ToString(), table.TryGetValue(crcPack, out uint vp) ? vp.ToString() : "缺");
                Check("SARC 内文件名去掉 s（.bas 不变）", "CoopWait.bas", RstbOverlay.RstbName(inner).Substring(RstbOverlay.RstbName(inner).LastIndexOf('/') + 1));
                Check("SARC 内文件补条目", "4096", table.TryGetValue(RstbOverlay.Crc32(inner), out uint vn) ? vn.ToString() : "缺");
                byte[] empty = RstbOverlay.Build(baseFile, new Dictionary<string, string>(), baseFiles)!;
                Check("负对照：没有改动 → 不生成", "null", empty == null ? "null" : "生成了");
                Check("Yaz0 存回长度（16 + 数据 + 每 8 字节一个标志）", (16 + d.Length + (d.Length + 7) / 8).ToString(), built!.Length.ToString());
            }
            finally { Directory.Delete(root, true); }
            return failures == 0 ? 0 : 1;
        }
    }
}
