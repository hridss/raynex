# compat/：Ryujinx 锁版本源码（服务接入线归属）

| 路径 | 内容 |
|---|---|
| `tree/` | 树内源码 = 上游原样 + `patches/series` 依序打补丁。构建只引用这里（如 `tree/src/Ryujinx.HLE/Ryujinx.HLE.csproj`） |
| `UPSTREAM` | 锁定的上游提交与 35 个导入路径的 git 对象号 / 模式（`import_upstream.sh` 生成） |
| `patches/` | 每条改动一个补丁 `<生成时刻>-名字.patch`（10-28 前的是 `NNNN-名字.patch`），`series` 定顺序；理由写在 `compat/改动清单.md` |
| `packages/` | 收录的 NuGet 包（LibHac 预发布包，上游包源在我方机器不通；ZstdSharp.Port 0.8.8：nx_unpack 解 nsz / xcz 的 zstd，纯托管、MIT，nuget.org 原包 sha256 f6797192deebf4535f0601c2273e750da0c02062e30a3e4a3c4011b9ac22403a） |
| `verify.sh` | 门禁项：上游 + 补丁 = 树内源码，外加 series / 补丁文件 / 改动清单三者一致 |
| `patch_new.sh` | 把 `tree/` 的未入补丁改动生成新补丁、登 series、追加清单一行，并自动核对 |
| `fetch_base.sh` | 全新克隆后取上游原样对象（按 `UPSTREAM` 提交号浅取到 `refs/compat/upstream`），`verify.sh` 要用 |
| `import_upstream.sh` | 锁 / 升上游版本时导入原样源码，自检逐字节一致 |

## 锁定版本
Ryubing 主干 `475615f0`（2026-08-26，「revert "Add raw copy dependencies for incompatible textures" (#181)」）。
旧称「1.3.2」（CHANGELOG 最后一条是 1.3.2），实际是主干快照。
上游原样对象不随本仓库提交：全新克隆后先跑 `compat/fetch_base.sh`，按 `UPSTREAM` 的提交号从上游浅取（缺省官方 `git.ryujinx.app/ryubing/ryujinx`，可用 `S2A_UPSTREAM_URL` 指向镜像），之后 `verify.sh` 不再需要网络。

## 改 Ryujinx 的流程（所有线通用）
1. 直接改 `compat/tree/...`。
2. `compat/patch_new.sh <名字> "<一句话理由>" [只收的路径…]` → 生成 `patches/<YYYYMMDD-HHMM>-名字.patch`、登 series、清单加一行、自动跑核对。
3. tree 改动 + 补丁 + series + 清单同一笔提交；提交前 `compat/verify.sh` 必须绿。
4. 改已有补丁：改 tree 后删掉该补丁及其 series / 清单行，重新 `patch_new.sh`（新补丁登在 series 末尾；若顺序有依赖，手工调整 series 后再核对）。

## 摘取上游单个修复（不升版本）
上游锁定之后 master 上的单笔修复可以按「摘取」并进树内源码，不必重锁版本。做法（12-26 一轮 32 笔的实际流程）：
1. 取上游：`git clone --bare --filter=blob:none --shallow-since=<锁定日期> <上游地址> /tmp/up`，`git -C /tmp/up log --oneline <锁定提交>..master` 列全部改动。
2. **先建路径映射**：#214（`12f681a` Move Kernel and Services to Ryujinx.Horizon）把 880 个文件的路径搬了家，之后提交的路径大多落在新布局上。用 `git -C /tmp/up diff -M30% --name-status <锁定提交> 12f681a` 得到「搬迁前 → 搬迁后」改名表，把每笔的路径反查回搬迁前路径，再看 `compat/tree` 里有没有对应文件。只按上游路径是否存在判断会漏掉一大批。
3. 判适用：路径对上了还要判 bug 在我们这版成不成立（上游 #214 之后的服务是新框架，我们的服务层仍是老 HLE 实现）。判据用三者之一并写清落点行：同一段代码、同一条线序 / 协议、上游注释与 switchbrew 的说法。
4. 落地：改 `compat/tree` → `patch_new.sh` 生成**增量**补丁（追加在 series 末尾，不动已有补丁）→ `verify.sh` 必须绿。上游文件我们没动过时优先整段套用：`git -C /tmp/up diff <父> <提交> -- <路径> | git apply -p1 --directory=compat/tree`，改后 `git hash-object` 应与上游提交里的对象号一致；路径已被 #214 改过的（如 `HleProcessDebugger.cs`）按语义手改。
5. 证据：能单测的先红后绿（同一支测试在摘之前的提交上红、摘之后绿），要测内部类型就顺带给工程加 `InternalsVisibleTo`（单独一条补丁）；图形 / DMA 类要 GAL 九款逐帧对拍，执行模型类（ARMeilleure）要 Mac 健康表九款整局——本机缺录像库 / 设备时在 PR 里写明未跑。

## 门禁
`compat/verify.sh --rev <待合入提交>`：退出码 0 一致、1 不一致（打印差异文件 / 缺登记项）、2 环境错。秒级；上游对象由 `compat/fetch_base.sh` 一次取到本地后不依赖网络。
