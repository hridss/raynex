// ARMeilleure JIT 缓存分配器（CacheMemoryAllocator）的 64 位偏移单测（上游 0eb081f）。
// 分配器只做记账、不申请内存，所以不跑实现也能手算期望：
//   ① 3 个 1 GiB 区各分配 1 GiB → 偏移 0 / 1073741824 / 2147483648（第三块越过 int.MaxValue=2147483647）
//   ② 没有空间再分配 → -1
//   ③ 放回中间那块再分配 → 回到 1073741824（空闲表按 long 排序）
//   ④ 2 GiB 区连分两块 2 GiB → 0 / 2147483648
// 合入 0eb081f 之前偏移是 int：① 的第三块、④ 的第二块会溢出成负偏移 → ①④ 红
// 用法：bash tests/arm_cache_alloc_test.sh。退出码 0 = 全过
using ARMeilleure.Translation.Cache;
using System;

public static class P
{
    const long GiB = 1L << 30;

    static int Main()
    {
        int fail = 0, n = 0;

        void Check(string name, string want, string got)
        {
            bool ok = want == got; n++; fail += ok ? 0 : 1;
            Console.WriteLine($"{name}：期望 {want} → 真结果 {got} {(ok ? "✓" : "✗")}");
        }

        // —— ① 三块 1 GiB：第三个偏移越过 int.MaxValue ——
        {
            var alloc = new CacheMemoryAllocator(GiB, 3);
            long a = alloc.Allocate(GiB);
            long b = alloc.Allocate(GiB);
            long c = alloc.Allocate(GiB);
            Check("① 3×1 GiB 偏移（第三块 2147483648 > int.MaxValue）/ 偏移全部非负", "0 / 1073741824 / 2147483648 / True",
                $"{a} / {b} / {c} / {a >= 0 && b >= 0 && c >= 0}");

            // —— ② 没空间 ——
            Check("② 再分配 1 GiB：没有空闲块", "-1", $"{alloc.Allocate(GiB)}");

            // —— ③ 放回中间那块再分配 ——
            alloc.Free(b, GiB);
            Check("③ 放回 1073741824 再分配 1 GiB：回到原偏移", "1073741824", $"{alloc.Allocate(GiB)}");
        }

        // —— ④ 2 GiB 区连分两块 2 GiB：第二块偏移正好 2147483648 ——
        {
            var alloc = new CacheMemoryAllocator(2 * GiB, 2);
            long a = alloc.Allocate(2 * GiB);
            long b = alloc.Allocate(2 * GiB);
            Check("④ 2×2 GiB 偏移", "0 / 2147483648 / True",
                $"{a} / {b} / {a >= 0 && b >= 0}");
        }

        Console.WriteLine($"arm_cache_alloc：{n} 项，失败 {fail}");
        Console.Out.Flush();
        return fail == 0 ? 0 : 1;
    }
}
