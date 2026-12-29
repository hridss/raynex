// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// RomFS overlay 的 ResourceSizeTable 补表（参考 SavageWind-Coop runtime/services/fs.c rstb_overlay / overlay_sizes_walk）：
//   - 覆盖层新加的文件（Actor/Pack/Dm_*.sbactorpack、Model/*.sbfres 等）在原版表里没有条目：按"文件（Yaz0 用头里的解压长度）
//     向上取 32 字节对齐 + 64 KB"补一条；
//   - 覆盖层替换且变大的文件（Actor/ActorInfo.product.sbyml）把原条目抬到需要的尺寸；
//   - .pack / .sbactorpack / .bactorpack 里的条目（SARC）再按"10 倍大小、至少 4 KB"补缺失的条目，已有条目不动。
// 表本体保持原版 RSTB 布局（magic + 排序 CRC 表 + 名字表），再按 Yaz0 存回（不压缩，字面量分组，合法 Yaz0）。
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using LibHac;

namespace S2A.Services
{
    internal static class RstbOverlay
    {
        public const string Path = "System/Resource/ResourceSizeTable.product.srsizetable";

        public static bool IsYaz0(ReadOnlySpan<byte> b) => b.Length >= 16 && b[0] == (byte)'Y' && b[1] == (byte)'a' && b[2] == (byte)'z' && b[3] == (byte)'0';

        public static byte[]? DecompressYaz0(byte[] d)
        {
            if (!IsYaz0(d)) return null;
            long size = (long)d[4] << 24 | (long)d[5] << 16 | (long)d[6] << 8 | d[7];
            if (size <= 0 || size > 512L * 1024 * 1024) return null;
            byte[] o = new byte[size];
            long s = 16, w = 0;
            while (w < size && s < d.Length)
            {
                byte code = d[s++];
                for (int b = 0; b < 8 && w < size && s < d.Length; b++)
                {
                    if ((code & (0x80 >> b)) != 0) { o[w++] = d[s++]; continue; }
                    if (s + 1 >= d.Length) break;
                    long dist = ((long)(d[s] & 0xF) << 8 | d[s + 1]) + 1;
                    long cnt = d[s] >> 4;
                    s += 2;
                    if (cnt == 0) cnt = s < d.Length ? (long)d[s++] + 0x12 : 0;
                    else cnt += 2;
                    if (dist > w) return null;
                    for (long i = 0; i < cnt && w < size; i++, w++) o[w] = o[w - dist];
                }
            }
            return w == size ? o : null;
        }

        // 合法的 Yaz0（只用字面量组，体积大 ~1/8，RSTB 只有几百 KB）
        public static byte[] CompressYaz0Stored(byte[] raw)
        {
            byte[] o = new byte[16 + raw.Length + (raw.Length + 7) / 8];
            o[0] = (byte)'Y'; o[1] = (byte)'a'; o[2] = (byte)'z'; o[3] = (byte)'0';
            int n = raw.Length;
            o[4] = (byte)(n >> 24); o[5] = (byte)(n >> 16); o[6] = (byte)(n >> 8); o[7] = (byte)n;
            long w = 16;
            for (int p = 0; p < raw.Length; p += 8)
            {
                o[w++] = 0xFF;
                int k = Math.Min(8, raw.Length - p);
                raw.AsSpan(p, k).CopyTo(o.AsSpan((int)w));
                w += k;
            }
            return o.AsSpan(0, (int)w).ToArray();
        }

        public static string RstbName(string path)
        {
            int dot = path.LastIndexOf('.');
            if (dot < 0 || dot + 1 >= path.Length || path[dot + 1] != 's') return path;
            if (path.Substring(dot) == ".sarc" || path.IndexOf('/', dot) >= 0) return path;
            return path.Substring(0, dot + 1) + path.Substring(dot + 2);
        }

        public static uint Crc32(string s)
        {
            uint crc = 0xFFFFFFFF;
            foreach (byte b in Encoding.UTF8.GetBytes(s))
            {
                crc ^= b;
                for (int i = 0; i < 8; i++) crc = (crc & 1) != 0 ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
            }
            return ~crc;
        }

        sealed class SizeEntry
        {
            public string Name = "";
            public uint Need;
            public bool Replaces, AddOnly;
        }

        static void AddArchive(byte[] raw, List<SizeEntry> list)
        {
            byte[] arc = IsYaz0(raw) ? DecompressYaz0(raw) ?? Array.Empty<byte>() : raw;
            if (arc.Length < 0x20 || arc[0] != 'S' || arc[1] != 'A' || arc[2] != 'R' || arc[3] != 'C') return;
            if (arc[6] != 0xFF || arc[7] != 0xFE || arc[0x14] != 'S' || arc[0x15] != 'F' || arc[0x16] != 'A' || arc[0x17] != 'T') return;
            int cnt = arc[0x1A] | arc[0x1B] << 8;
            long doff = BitConverter.ToUInt32(arc, 0xC);
            long names = 0x20L + (long)cnt * 16 + 8;
            if (names > arc.Length || doff > arc.Length) return;
            for (int i = 0; i < cnt; i++)
            {
                int node = 0x20 + i * 16;
                uint attr = BitConverter.ToUInt32(arc, node + 4);
                uint s = BitConverter.ToUInt32(arc, node + 8), e = BitConverter.ToUInt32(arc, node + 12);
                if ((attr >> 24) == 0) continue;
                long at = names + (long)(attr & 0xFFFFFF) * 4;
                if (at >= arc.Length) continue;
                int end = Array.IndexOf(arc, (byte)0, (int)at);
                if (end < 0) continue;
                string name = Encoding.UTF8.GetString(arc, (int)at, end - (int)at);
                if (name.StartsWith('/')) name = name.Substring(1);
                if (name.Length == 0 || s > e || doff + e > arc.Length) continue;
                long size = e - s;
                uint need = size * 10 < 0x1000 ? 0x1000u : (uint)(size * 10);
                list.Add(new SizeEntry { Name = name, Need = need, Replaces = false, AddOnly = true });
            }
        }

        static bool IsJunk(string rel) => rel == ".DS_Store" || rel.EndsWith("/.DS_Store", StringComparison.Ordinal) || System.IO.Path.GetFileName(rel).StartsWith("._", StringComparison.Ordinal);

        // baseFile：原版 RSTB 文件（可 Yaz0）；overlay：相对路径 → 宿主文件；baseFiles：原版 RomFS 的文件集合（判 replaces）。
        // 没有任何要改的条目 → null。
        public static byte[]? Build(byte[] baseFile, IReadOnlyDictionary<string, string> overlay, IReadOnlySet<string> baseFiles)
        {
            byte[]? raw = IsYaz0(baseFile) ? DecompressYaz0(baseFile) : (byte[])baseFile.Clone();
            if (raw == null || raw.Length < 12 || raw[0] != 'R' || raw[1] != 'S' || raw[2] != 'T' || raw[3] != 'B') return null;
            uint ncrc = BitConverter.ToUInt32(raw, 4), nname = BitConverter.ToUInt32(raw, 8);
            long needLen = 12L + (long)ncrc * 8 + (long)nname * 132;
            if (needLen > raw.Length) return null;
            var crcSizes = new SortedDictionary<uint, uint>();
            for (int i = 0; i < ncrc; i++) crcSizes[BitConverter.ToUInt32(raw, 12 + i * 8)] = BitConverter.ToUInt32(raw, 16 + i * 8);
            var nameSizes = new List<(string name, uint size)>();
            for (int i = 0; i < nname; i++)
            {
                int off = (int)(12 + (long)ncrc * 8 + (long)i * 132);
                int z = Array.IndexOf(raw, (byte)0, off, 128);
                string nm = Encoding.UTF8.GetString(raw, off, (z < 0 ? off + 128 : z) - off);
                nameSizes.Add((nm, BitConverter.ToUInt32(raw, off + 128)));
            }
            var list = new List<SizeEntry>();
            var keys = new List<string>(overlay.Keys);
            keys.Sort(StringComparer.Ordinal);
            foreach (string rel in keys)
            {
                if (rel == Path || IsJunk(rel)) continue;
                string host = overlay[rel];
                long size;
                byte[]? head = null;
                try
                {
                    using (var f = File.OpenRead(host))
                    {
                        head = new byte[8];
                        int h = f.Read(head, 0, 8);
                        if (h == 8 && head[0] == (byte)'Y' && head[1] == (byte)'a' && head[2] == (byte)'z' && head[3] == (byte)'0')
                            size = (long)head[4] << 24 | (long)head[5] << 16 | (long)head[6] << 8 | head[7];
                        else size = f.Length;
                    }
                }
                catch (IOException) { continue; }
                uint need = (uint)(((size + 31) & ~31L) + 0x10000L);
                bool replaces = baseFiles.Contains(rel);
                string rname = RstbName(rel);
                list.Add(new SizeEntry { Name = rname, Need = need, Replaces = replaces, AddOnly = false });
                string ext = System.IO.Path.GetExtension(rel);
                if (ext is ".pack" or ".sbactorpack" or ".bactorpack")
                {
                    try { AddArchive(File.ReadAllBytes(host), list); }
                    catch (IOException) { }
                }
            }
            int changed = 0;
            foreach (SizeEntry e in list)
            {
                uint? existing = null;
                int nameIdx = nameSizes.FindIndex(x => x.name == e.Name);
                if (nameIdx >= 0) existing = nameSizes[nameIdx].size;
                uint crc = Crc32(e.Name);
                if (existing == null && crcSizes.TryGetValue(crc, out uint cv)) existing = cv;
                if (existing.HasValue)
                {
                    if (existing.Value < e.Need && !e.AddOnly)
                    {
                        if (nameIdx >= 0) nameSizes[nameIdx] = (nameSizes[nameIdx].name, e.Need);
                        else crcSizes[crc] = e.Need;
                        changed++;
                    }
                }
                else if (!e.Replaces && !crcSizes.ContainsKey(crc))
                {
                    crcSizes[crc] = e.Need;
                    changed++;
                }
            }
            if (changed == 0) return null;
            using var ms = new MemoryStream();
            using (var w = new BinaryWriter(ms, Encoding.ASCII, leaveOpen: true))
            {
                w.Write((byte)'R'); w.Write((byte)'S'); w.Write((byte)'T'); w.Write((byte)'B');
                w.Write((uint)crcSizes.Count);
                w.Write((uint)nameSizes.Count);
                foreach (var kv in crcSizes) { w.Write(kv.Key); w.Write(kv.Value); }
                foreach (var nv in nameSizes)
                {
                    byte[] nb = new byte[128];
                    int len = 0;
                    foreach (byte b in Encoding.UTF8.GetBytes(nv.name)) { if (len >= 127) break; nb[len++] = b; }
                    w.Write(nb);
                    w.Write(nv.size);
                }
            }
            return CompressYaz0Stored(ms.ToArray());
        }

        // 从 IStorage 读一段（给存储层接入用）
        public static byte[]? ReadRange(LibHac.Fs.IStorage s, long off, long len)
        {
            if (len <= 0 || len > 16L * 1024 * 1024) return null;
            byte[] b = new byte[len];
            Result r = s.Read(off, b);
            return r.IsSuccess() ? b : null;
        }
    }
}
