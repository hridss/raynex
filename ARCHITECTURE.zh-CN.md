# RayNex 系统架构设计文档

> 本文是对当前代码库的系统架构梳理，面向需要理解、维护或扩展 RayNex 的开发者。正文使用简体中文，代码符号、目录名、工具名和专有术语保留英文原文，以便与源码和上游文档对照。

## 1 文档说明

### 1.1 目的与范围

本文回答四个问题：RayNex 是什么、它由哪些层组成、一次游戏运行的数据如何流动、以及如何构建与扩展它。范围涵盖 Android 主线的运行时、图形、工具链、启动器和配置体系；Mac/iOS 上游路径只在说明共用与差异时提及。

### 1.2 信息来源与可信度

文中的路径、数字和调用链均来自当前仓库的源码与文档交叉核对，主要包括根目录的 `AGENTS.md` 与 `README.md`，`docs/agents/README.md`、`docs/players/how-it-works.md`，以及 `android/README.md`、`android/SHADERS.md`、`android/PORTING.md`。涉及实现细节的结论都能落到具体文件；少数仓库当前状态与文档描述不一致之处已就地标注。

### 1.3 与上游的关系

RayNex 是 Banana Native 的重命名衍生版，后者是 seedds 的 nxnative 的 Android 移植。上游 Mac/iOS 的 host 与工具链作为基线保留在 `dm/host`、`dm/gfx/tools` 等目录；Android 侧的改动以镜像目录 `dm/android/` 维护，目的是让上游合并保持干净。理解这一点是理解本仓库目录布局的关键。

### 1.4 阅读约定

- 代码块内为路径、命令或伪代码；表格用于归纳职责与键。
- 图使用 Mermaid 描述，可在支持 Mermaid 的 Markdown 查看器中渲染；文字流程作为等价补充。
- `[RED]` 开头的日志行表示尚未实现或出错，是排查入口。

## 2 系统定位

### 2.1 一句话定位

RayNex 以 Wine 的方式在 Android 手机上运行用户自己导出的 Switch 2 游戏：它不模拟主机硬件，而是让游戏自身的 ARM64 代码在手机 CPU 上原生执行，由自身实现游戏所调用的 Horizon 系统调用与 SDK 服务，并把 NVN 图形接口转译为 Vulkan、把着色器提前翻译为 SPIR-V。

### 2.2 能力边界

项目的输入严格限定为用户从自己主机导出的游戏文件夹 `base/ updates/ dlc/`（每个含 `exefs/` 与 `romfs/`），或由此打包的 `.nup`。项目不含密钥、任天堂代码、固件，也不解密任何内容。这一约束体现在工具链的每个入口，新增代码不应引入需要密钥或说明如何获取游戏的逻辑。

### 2.3 两条时间线

系统由两条时间线构成，理解它们的分离是理解整体设计的前提。

| 时间线 | 时机 | 主要工具 | 产物 | 运行环境 |
|---|---|---|---|---|
| 离线准备 | 每个游戏一次，PC/Mac 或手机 | `scripts/pack_android.py`、`patch_nso.py`、`vk_android_build.py` | `android-pack` | 命令行、GUI 或手机前台服务 |
| 运行时 | 每次启动游戏 | `libnxhost_<id>.so`、`libnxlaunch_<id>.so` | 游戏画面、音频、输入 | 手机的 `:game` 进程 |

```mermaid
flowchart LR
    D[用户自有 dump] --> P[离线准备<br/>重写代码 + 翻译 Shader]
    P --> K[android-pack<br/>代码 + 表 + SPIR-V 库]
    A[启动器 APK<br/>不含游戏代码] --> R[手机 :game 进程]
    K --> R
    D -->|RomFS| R
    R --> O[画面 音频 输入 存档]
```

### 2.4 核心设计原则

| 原则 | 含义 | 在架构中的体现 |
|---|---|---|
| 提供系统而非模拟硬件 | 不解释执行游戏指令，只补齐它依赖的系统接口 | host 应答 SVC 与 SDK 服务；游戏代码原生运行 |
| 通用优先于特例 | 先找对所有游戏成立的修复，再考虑单游戏规则 | Horizon/NVN/Vulkan 语义优先；profile 键与 build ID 门控兜底 |
| 根因修复 | 追到写坏值的指令与错误的语义再改 | 拒绝只用 stub、跳过、clamp、重试掩盖症状 |
| 按 build 门控 | 任何固定地址都绑定到 NSO build ID | `dm_main_build()` 比对，不匹配则不应用 |
| 增量可续 | 准备过程可暂停、复用、按 key 跳过 | `.android.key`、`vk_delta.tsv`、五步 Prepare |
| 平台差异隔离 | 上游字节保持，平台差异收敛到适配层 | `dm/android/replace/` 镜像与 `plat/plat.h` 抽象 |
| 数据与代码分离 | APK 不含游戏代码，dump 与 pack 留在用户处 | 一个 APK 配多个 pack，pack 按 title ID 发现 |

### 2.5 平台化愿景与边界

本节记录项目的上层目标与既定决策。目标表述为：以本仓库为底层，建设覆盖 Switch 1 与 Switch 2 游戏的在线联机平台与游戏商店，目标设备包括骁龙平台的 Android 手机，以及 iPhone、iPad 和 iMac。已确定的两项决策是：**在线联机采用 Nextendo Network 作为平台**，**游戏商店面向小用户群体，暂不以商业化合规为主要约束**。

#### 2.5.1 定位澄清

本仓库是**兼容层与原生运行时**，不是通用游戏引擎。它让已有的游戏 ARM64 二进制运行起来，提供系统服务、图形转译与着色器翻译；它不提供引擎意义上的场景图、资源管线、物理、脚本运行时、编辑器或跨平台导出。因此上层平台与底层运行时的代码复用度很低：运行时是本仓库的资产，联机由外部平台承载，商店与配套服务在平台层新建。

基于这一定位，架构可拆为四层。其中联机平台层不是自建服务，而是对 Nextendo 的客户端适配：

```mermaid
flowchart TB
    A[分发层<br/>轻量游戏商店] --> B[联机平台<br/>Nextendo Network 外部服务]
    A --> C[兼容运行时层<br/>本仓库 + 联机客户端适配]
    C --> D[设备与系统层<br/>骁龙 Android iPhone iPad iMac]
    B -.认证 游戏令牌 网络重定向.-> C
```

#### 2.5.2 能力落差与责任划分

| 层 | 目标 | 当前状态 | 建设性质 |
|---|---|---|---|
| 设备与系统 | 四类设备覆盖 | Android 主线已具备；Mac/iOS 上游路径在仓库内但未纳入产品化 | 工程延续 |
| 兼容运行时 | 多平台稳定运行 | 核心机制已具备 | 工程延续 |
| 联机平台 | 账号、大厅、匹配、中继、状态同步 | 由 Nextendo Network 提供；本仓库需实现客户端适配 | 集成工作，少量新增代码 |
| 分发 | 轻量游戏商店 | 无 | 小用户群体，暂缓商业化与授权建设 |

联机的责任划分是关键设计决策：**服务端能力（账号体系、OAuth、游戏令牌、NEX/NPLN 服务器、NAT、中继、BCAT）由 Nextendo 提供，本仓库只负责让 guest 游戏能正确使用它**。客户端需要做的四件事在 2.5.3 展开。

运行时层仍有一个规模约束：每个游戏是独立的 host 库，依赖 build ID 门控与按游戏的补丁，扩展成本随支持的游戏数线性增长。因此"覆盖所有 Switch 1/2 游戏"不是一次性的工程投入，而是持续的逐游戏移植工作；联机还叠加了 Nextendo 的精确版本与逐游戏能力要求。

#### 2.5.3 Nextendo 联机集成模型

Nextendo Network 是面向 Switch 游戏的第三方在线服务。其官方文档说明，一个游戏通过它联机需要客户端完成四件事，本仓库的适配工作据此展开：

```mermaid
flowchart LR
    A[OAuth 2.0 PKCE 登录] --> B[获取 nx2 游戏令牌]
    B --> C[构建 BAAS id_token<br/>把 nx2 放进 nnex claim]
    C --> D[游戏内主机名重定向<br/>指向 Nextendo 服务器]
    D --> E[会话保活 心跳]
```

| 环节 | Nextendo 侧提供 | 本仓库侧需要做 |
|---|---|---|
| 账号登录 | `nextendo.network` 的 OAuth 2.0 PKCE，public client | 启动器打开浏览器并监听 loopback 回调，安全存放 refresh token |
| 游戏令牌 | `/api/nex-token` 返回 nx2 令牌，24 小时有效 | 启动时换取，每日刷新；令牌不解析、不落日志 |
| BAAS 认证 | id_token 规范，`nnex` claim | host 在 `acc` 服务的 `GetIdTokenData` 返回自签 RS256 JWT |
| 网络重定向 | 服务器地址 `nex.nextendo.network`、`nat.nextendo.network` | guest 内 DNS 重定向，按 Atmosphère hosts 语法；按 SNI 路由 |
| TLS 信任 | 自签根证书（如 `nextendo-network-ca.pem`） | 根证书放进客户端自身信任库，禁止关闭校验、禁止装进系统 |
| 版本与数据 | 签名目录 `game-catalog`、NPLN 补丁、BCAT 数据 | 按精确版本校验 build，提供 BCAT 文件，应用带 guard 的补丁 |

几个与现有架构直接相关的约束：

- `tv` claim 携带游戏版本，服务端校验，因此联机依赖本仓库已有的 build ID 与 profile `build` 行机制；版本不匹配会直接被拒。
- NPLN 补丁是带原始字节 guard 的 IPS32 写入，与 `patches.py` 中按 build 门控的剪切思路一致，但来源改为 Nextendo 的签名目录，需要校验 Ed25519 签名与修订号。
- 游戏中的 TLS 与客户端自身 API 的 TLS 是两套信任链，后者必须始终用系统信任库校验，不能因为前者而全局关闭校验。

#### 2.5.4 合规边界

项目当前的立身之本是不含任天堂代码、固件与密钥，不解密，只读取用户自己导出的游戏。Nextendo 要求玩家使用合法导出、且版本精确匹配的游戏，与这一边界一致；认证采用 OAuth 授权而非让玩家把密码交给第三方客户端，也比自建账号更规范。

需要记录但按当前决策不阻塞推进的风险：

- 联机服务替代官方在线服务，涉及服务条款与商标层面的争议风险；这是外部平台自身的性质，本仓库作为客户端适配方不承载服务端。
- 游戏商店面向小用户群体，暂不以商业化合规投入为重点；但"暂不考虑"不等于风险消失，后续若扩大分发规模或转向商业化，需要重新评估内容授权与平台规则（Apple 审核指南 4.7 要求开发者对所提供内容负责，Switch 2 也不属于"复古模拟器"的常见语境）。

#### 2.5.5 演进路线

| 阶段 | 内容 | 说明 |
|---|---|---|
| 一 固化引擎 | 稳定多平台运行时，恢复并验证 Mac/iOS 上游路径 | 当前真实资产，优先投入 |
| 二 联机适配 | 在 Android 启动器与 host 中实现 Nextendo 客户端适配 | 先打通登录、令牌、id_token、DNS 与 TLS 信任 |
| 三 逐游戏联机 | 按 Nextendo 的精确版本与能力要求接入游戏 | 复用 profile 的 build 门控与补丁机制 |
| 四 轻量商店 | 小用户群体的游戏分发入口 | 暂不做商业化与授权体系建设，规模扩大时重评 |

一句话概括：**引擎是底座，联机借 Nextendo，商店先轻量、规模扩大再谈合规。**

路线的任务拆解、派发卡与进度看板见 [产品管理机制](docs/pm/README.md)。

## 3 总体架构

### 3.1 分层视图

系统自下而上分为基础设施层、执行层、图形层、运行时服务层、启动器层，另有贯穿始终的离线工具链层。

```mermaid
flowchart TB
    subgraph L5[启动器层]
        APP[android/app<br/>Java Activity/Service + JNI]
    end
    subgraph L4[运行时服务层]
        SVC[Horizon SVC 与 SDK 服务<br/>hle_svc hle_thread hle_fs hle_hid hle_audio ...]
    end
    subgraph L3[图形层]
        GFX[NVN 重放 + Vulkan 1.3<br/>vk_android + dmsh_vk.lib]
    end
    subgraph L2[执行层]
        HOST[模块加载 内存 线程 gate 分发<br/>dm/host + dm/android/replace/host]
    end
    subgraph L1[基础设施层]
        OS[Android bionic JNI AAudio Vulkan]
    end
    subgraph TOOLS[离线工具链层]
        T[patch_nso.py + shader_split + vk_android_build + pack_android]
    end
    APP --> SVC
    APP --> GFX
    SVC --> HOST
    GFX --> HOST
    HOST --> OS
    T -.生成.-> GFX
    T -.生成.-> HOST
```

### 3.2 三类产物的职责边界

| 产物 | 位置 | 含什么 | 不含什么 |
|---|---|---|---|
| 启动器 APK | 构建产物，约 23.8 MB（含机内打包器） | host 库、JNI 库、工具与 profile 编译信息 | 游戏代码、RomFS、着色器库 |
| android-pack | `<game>/../<title ID>-work/android-pack/` | 重写后的模块与表、SPIR-V 库、`pack.tsv` | RomFS、存档 |
| 用户 dump | 用户自有的游戏文件夹 | `exefs/` 代码、`romfs/` 资源 | 不进入仓库与提交 |

这一分离带来两个直接结果：APK 更新与游戏 pack 可以独立演进；同一 pack 可以在 respected 的 APK 版本间按库版本复用。

### 3.3 运行时进程视图

启动器按职责把运行拆到不同进程，游戏运行在独立的 `:game` 进程，避免与主界面互相干扰。

| 进程 | 组件 | 职责 |
|---|---|---|
| 主进程 | `MainActivity` 等 | 游戏列表、设置、更新检查、分享日志 |
| `:game` | `GameActivity` | 启动 host、持有存档锁、承载游戏帧循环 |
| `:pack` | `PackService` | 手机侧 Prepare 前台服务，可暂停与恢复 |
| `:selftest` | `SelftestActivity` | 不依赖游戏的 Vulkan 图形自检 |
| `:readiness` | `ReadinessActivity` | 载入 host 与 GPU 驱动，检查设备能力 |

### 3.4 目录地图

| 路径 | 角色 |
|---|---|
| `android/app` | 启动器：Gradle + CMake + Java + C JNI |
| `android/host` | `libnxhost.so` 的 CMake 构建，每游戏一库 |
| `android/ondevice` | 机内打包器的 native 侧：嵌入式 CPython 与 `libnxpack.so` |
| `android/tools` | adb 调试与测试脚本 |
| `dm/host` | 上游核心 host：加载器、SVC、HLE 服务、内存与线程 |
| `dm/android/replace/host` | Android host 源码快照与平台适配 |
| `dm/android/replace/gfx` | Android 图形替换树，含 `vk_android` |
| `dm/android/tools` | Android 工具链镜像，含带 `--target` 的重写器与 Vulkan 翻译器 |
| `dm/host/plat` | 平台抽象，Apple 与 Android 的分界 |
| `dm/games` | 每游戏 profile、着色器表与 `patches.py` |
| `dm/gfx` | 着色器链 ABI、版本头与上游翻译工具 |
| `dm/tools` | 重写器与审计、文档、补丁工具 |
| `scripts` | 打包器、GUI 入口、NSP 处理脚本 |
| `docs/agents` | 面向开发者的移植、调试与开发循环指南 |
| `docs/reference` | 按子系统组织的机制条目与症状索引 |

## 4 执行层

### 4.1 职责

执行层让游戏的 ARM64 代码成为合法的 Android 进程代码：加载并重定位模块，提供一个符合 Horizon 语义的地址空间与线程模型，并把游戏发出的系统调用与 SDK 调用接 host 实现。对应源码为 `dm/host` 与 `dm/android/replace/host`。

### 4.2 启动链

从 host 入口到游戏帧循环的调用链如下，顺序复刻了 SDK 的 `nn::init::Start`。

```
main()  [dm/host/main.c]
 ├─ host_preload()                 -- 时间零点、崩溃处理、参数、load_modules()
 └─ front_run(guest_main)          -- Android 上在当前线程直接运行
     └─ guest_main()               -- 复刻 SDK 初始化顺序
         ├─ guest_thread_init()    -- TLS/TLR/K 槽
         ├─ guest_gate_stack(0)    -- 主线程 gate 栈
         ├─ svc_thread_main_init() -- 主线程句柄
         ├─ _init_libc0/1/2()      -- libc 初始化
         ├─ nninitInitializeSdkModule() -- 服务层初始化
         ├─ nninitStartup()
         ├─ run_module_inits()     -- 逆序调用各模块 DT_INIT
         └─ nnMain()               -- 进入游戏，随后进入游戏自身帧循环
```

`run_module_inits()` 采用逆序是必要的：列表中靠后的 `sdk` 模块被靠前的 `main` 依赖，必须让 SDK 的全局构造先于 main 的静态初始化。

`module_t` 是加载器的核心结构，保存模块基址、大小、build ID、符号哈希表、init/fini、NRO 信息，以及大量按 build 门控的固定地址字段。`load_modules()` 依次完成读布局、解析 MOD0/DT_*、注册 gate、处理重定位（`R_AARCH64_RELATIVE`、`DT_RELR`、`GLOB_DAT`、`JUMP_SLOT`）和预加载 NRO。

### 4.3 SVC 与 gate 拦截机制

这是 host 最核心的机制，由离线重写器与运行时入口共同完成。

```mermaid
flowchart LR
    A[重写器改写 svc/mrs] --> B[gate 块<br/>压栈并跳到 KGATE 槽]
    B --> C[entry.S _dm_gate<br/>独立 gate 栈保存寄存器]
    C --> D[gate_dispatch<br/>按返回地址查 g_gate 表]
    D -->|cntpct/cntvct| E[guest_ticks]
    D -->|obs| F[观察回调]
    D -->|spin| G[dm_spin_wait]
    D -->|svc| H[svc_dispatch / svc_thread]
```

要点：

- 重写器把 `svc #n`、`mrs cntpct_el0`、`mrs cntvct_el0` 改写成 gate 块，地址写入 `<module>.gates.tsv`，格式为 `ret kind arg orig`。
- `entry.S` 把 `x0-x30`、`q0-q31`、`nzcv/fpsr/fpcr` 保存到独立的 800 字节 gate 栈帧，而不是借用 guest 栈下方——Horizon 内核在 SVC 时不碰线程栈。
- `gate_dispatch()` 以返回地址为键查开放寻址哈希表，避免模块间偏移冲突。
- 内存与进程类 SVC 由 `hle_svc.c:svc_dispatch()` 应答，如 `SetHeapSize`、`MapMemory`、`QueryMemory`、`GetTicks`、`GetInfo`；线程与同步类由 `hle_thread.c:svc_thread_impl()` 应答，如 `CreateThread`、`StartThread`、`WaitSynchronization`、仲裁锁与地址等待。

### 4.4 内存与线程

guest 地址空间一次性 `mmap` 保留，再固定切分为 heap、stack、alias 三个区。Horizon 使用 4K 页而 Android/Apple 使用 16K 页，`MapMemory` 把可访问区扩展到 16K 边界；alias 区用页位图管理，承担共享内存与物理内存映射。

线程的 `x18`、`tpidr_el0`、`tpidrro_el0` 被重写为四个线程本地槽 `K18/KTLS/KTLR/KGATE`。Android 上槽基址取自 `[tpidr_el0 + 0x10]` 的 Bionic `TLS_SLOT_APP`，与 Apple 的 `tpidrro_el0` 不同。由于游戏线程栈可能只有 8KB 而 host 的 HLE 函数按 `PATH_MAX` 分配缓冲，host 在受控入口检测当前栈位于 guest 地址块时切换到独立的 512KB host 栈，返回后切回。

### 4.5 HLE 服务

Horizon 与 SDK 服务由 `dm/host` 的 `hle_*.c` 系列以 HLE 实现，而非独立进程。服务通过 `DM_REGISTER` 宏登记到 `swhle`、`swforce`、`swsf` 三类表：普通实现、强制接管、IPC 服务会话。

| 服务 | 文件 | 职责 |
|---|---|---|
| 文件系统 | `hle_fs.c` | `rom:`/`save:`/`temp:` 映射到主机目录 |
| 输入 | `hle_hid.c`、`hle_haptics.c`、`hle_touch.c` | 手柄、振动、触摸状态，由前端推送、游戏按帧读取 |
| 音频 | `hle_audio.c`、`hle_audren.c` | 输出走 AAudio，渲染用 SDK 自带 CPU 渲染器 |
| 时间 | `hle_time.c`、`hle_os.c` | 系统时钟与 guest 单调时钟 |
| 账户 | `hle_account.c` | 本地持久化用户 |
| 图形驱动 | `hle_nvdrv.c`、`hle_nvn.c`、`hle_render.c` | 录制 NVN 命令、渲染配置改写 |
| 编解码 | `hle_codec*.c`、`hle_movie*.c` | Opus 走 libopus，视频走 AMediaCodec 或 libvpx/dav1d |
| IPC | `hle_sf.c` | CMIF/HIPC 命令、handle 表、domain session |

### 4.6 Android 适配与 build ID 守护

Android 不直接编译上游 `dm/host`，而是编译 `dm/android/replace/host` 的快照，使上游源码字节保持不变。平台差异收敛到 `dm/host/plat/plat.h` 与 `dm/android/replace/host/plat/plat_android.c`：表注册从 Mach-O section 改为 ELF section，汇编经 `macho_asm_to_elf.py` 转换，guest 地址块固定在 `0x4000000000`，前端在当前线程运行而不建窗口。

build ID 来自 NSO build ID，由重写器写入 `<module>.fixups.tsv`，加载器读入 `module_t.build_id`。所有固定地址字段的 fixups 行都带 build 字段，运行时用 `dm_main_build()` 比对，不匹配则不应用；代码写保护同理，build ID 不一致时以 `[RED]` 报错并拒绝对改写过的文字写代码。这保证了新版本游戏不会误用旧版本地址。

## 5 图形与着色器

### 5.1 两条后端路径

图形的共性是 `hle_nvn.c` 把游戏命令录进 command memory，两条路径都在 submit 时遍历这些记录；差异在后半段。

| 维度 | Mac/iOS 上游 | Android |
|---|---|---|
| 回放后端 | `dm/gfx/nvn/nvn_mtl.m` | `dm/android/replace/gfx/vk_android` |
| 中间语言 | SPIR-V 经 SPIRV-Cross 转 MSL，再编 metallib | SPIR-V 直接交付 Vulkan 1.3 |
| 着色器库 | `b-<DMSH_CHAIN>/` | `v-<DMSH_VK_CHAIN>/dmsh_vk.lib` |
| 版本 | `DMSH_CHAIN` | `DMSH_CHAIN` + `DMSH_VK_CHAIN` + `DMSH_VK_ABI` |

### 5.2 着色器离线翻译流水线

```mermaid
flowchart TD
    A[游戏RomFS中的Shader容器] --> B[shader_split.py<br/>提取控制段与代码区 计算key]
    B --> C[shader_map/facts/pairs.tsv]
    C --> D[dmsh_build.py job_for<br/>读取NVN控制段生成job]
    D --> E[dmsh_xlate_bin<br/>Ryujinx翻译器 输出SPIR-V]
    E --> F[vk_android_spv.py<br/>Vulkan ABI改写与反射]
    F --> G[spirv-val<br/>vulkan1.3 校验]
    G --> H[vk_android_build.py<br/>打包 dmsh_vk.lib]
    H --> I[vk_android_delta.py<br/>增量清单]
    I --> J[pack_android.py 写入 pack]
    J --> K[回放层 vka_shader 首次draw时加载]
```

各步骤的职责与产物：

| 工具 | 职责 |
|---|---|
| `shader_split.py` | 扫描容器，生成 `shader_map.tsv`、`shader_pairs.tsv`、`shader_facts.tsv` |
| `dmsh_build.py` | 复用上游 `job_for` 读取控制段；Android 侧直接取函数源码，不复制 |
| `dmsh_xlate_bin` | 基于 Ryujinx 的翻译器，Android 额外注入设备答案 |
| `vk_android_spv.py` | set/binding 重编号、输出初始化、特化常量、变体与反射 |
| `vk_android_build.py` | 批处理、结果缓存、写库与索引；每个 shader 一个可续跑结果 |
| `vk_android_delta.py` | 按 entry hash 生成增量清单与 ABI 摘要 |
| `shader_layer.py` | 运行时按需把缺失 shader 编成小库 |
| `shader_sample.py` | 抽样校验旧库是否可沿用 |

Android 翻译器向 Ryujinx 提供的设备答案与 Apple 默认值不同，这是后端差异的关键：`subgroup_size=64`、`ssbo_align=64`、`gs_passthrough=false`、`shared_max=32768`、`gather_bias=8`。这些值进入每 shader 的 cache key，因此不同后端的库互不混用。

### 5.3 版本与库格式

| 版本 | 覆盖 | 作用 |
|---|---|---|
| `DMSH_CHAIN` | 上游翻译链与共享工具 | host 只加载对应 `b-<V>/` |
| `DMSH_VK_CHAIN` | `DMSH_CHAIN` 加 Vulkan 链文件 | 回放只加载 `v-<V>/dmsh_vk.lib` |
| `DMSH_VK_ABI` | ABI 头文件的摘要 | 模块与回放之间的契约，同 ABI 的旧库仍可播放 |

`dmsh_vk.lib` 为小端格式，magic 为 `MSVK`：128 字节 header 记录链版本、游戏与输入摘要，随后是定长 entry、bind、module 记录和 zstd 压缩的 SPIR-V blob。entry 按 key 排序以便运行时二分查找；超过 4 GiB 的库用高位偏移字段寻址。

配套机制使更新无需全量重编：`vk_delta.tsv` 记录每个 key 的 entry hash，`vka_abi_compat.h` 列出可兼容的旧 ABI，`vka_known_transitions.tsv` 登记视觉无影响的版本迁移。

### 5.4 NVN 到 Vulkan 的回放

回放层位于 `dm/android/replace/gfx/vk_android`，纯 C 实现，通过 `mtl_*` 接口与 host 对接。

| 文件 | 职责 |
|---|---|
| `vka_dev.c` | Vulkan 1.3 实例与设备、图形与计算队列、timeline semaphore |
| `vka_mem.c` | 把 guest RAM 作为 placed Vulkan memory，管理地址到 BDA 的转换 |
| `vka_tex.c` | NVN 格式映射、image 生命周期、上传与 deswizzle |
| `vka_exec.c` | submission 遍历、clear/copy/event/fence |
| `vka_shader.c` | 读库、按 NVN stage 解析 program |
| `vka_bind.c` | 遍历 binding 记录，填充 uniform/ssbo/纹理 |
| `vka_pso.c` | set-0 layout 与 graphics/compute pipeline 缓存 |
| `vka_draw.c` | 绘制状态、动态渲染 pass、draw/dispatch |
| `vka_present.c` | swapchain、present 线程、显示时序 |
| `vka_framegen.c` | LSFG 帧生成 |

一次 draw call 的调用链：

```
hle_nvn.c 录命令
 → mtl_sub_begin / mtl_exec
   → vka_state_op 写入 vka_dstate
   → vka_draw
       ① vka_prog_shaders 按 program serial 解析各 stage
       ② vka_rp_open_for 管理动态渲染 pass
       ③ vka_walk 遍历 binding 记录
       ④ vka_layout_of 取 set-0 layout
       ⑤ vka_gfx_pipeline 按 vka_gkey 取或建管线
       ⑥ 绑定 descriptor set 与动态状态
       ⑦ vkCmdDraw / DrawIndexed / DrawIndirect / DrawMeshTasksEXT
 → mtl_sub_commit：vkQueueSubmit，推进 timeline semaphore
```

纹理与采样器采用 bindless 风格：set 1 的 binding 0 是采样图像池，1 是采样器池，2 是存储图像。渲染默认使用动态渲染，附件保持 `VK_IMAGE_LAYOUT_GENERAL`，每个操作后全屏障——正确但不快，这是明确的取舍。

### 5.5 帧生成与自定义驱动

帧生成从 Eden/lsfg-vk 移植，构建开关为 `NX_LSFG`。shader 来自用户自己的 `Lossless.dll`，运行时读取，从不打包。接入点在 present 线程每次 present 之前调用 `vka_fg_frame`，生成的帧以等分间隔展示，并区分游戏帧与生成帧计数。开关通过 `DM_LSFG*` 环境变量或 JNI 接口热切换。

自定义 GPU 驱动以 `DM_VK_DRIVER` 指定，经 `libadrenotools` 在独立 linker namespace 加载私有 Vulkan loader，Mesa Turnip 即由此安装。由于高通的 hook 可能静默回退，driver 创建后会读 `/proc/self/maps` 确认自定义库确实被映射，未映射则打 `[RED]` 并在 readiness 中标记失败。

## 6 工具链与打包

### 6.1 重写器职责

重写器 `patch_nso.py --target android` 把游戏模块改造成可作为 Android 进程执行的代码，主要改写如下。

| 改写 | 原因 |
|---|---|
| `x18` 读写改到线程槽 `K18` | 系统内核会破坏 x18，而 Horizon 用它作 TLS |
| `mrs/msr tpidr_el0` 改到 `KTLS` | 系统内核修改该寄存器，不能让 guest 直接读 |
| `mrs tpidrro_el0` 改到 `KTLR` | Horizon 线程局部区指针无对应物 |
| `svc`、`mrs cntpct/cntvct` 改到 gate | SVC 与计时器需由 host 应答 |
| `sub sp,sp,xN` 向上取整到 16 | 未对齐的 sp 在系统内核会 fault |
| 独占访问加 acquire/release 语义 | 匹配所需内存序 |
| 自旋循环回边过 spin gate | host 在 gate 处让出核，避免手机忙等 |
| 注册剪切 `CUTS` 与函数匹配剪切 `MATCH_CUTS` | 逐 build 修复已知问题 |
| 观察门 `OBS` | 运行时只读回调，便于诊断 |
| 16K 页重排与 patch area 布局 | 适配宿主页大小与跳转范围 |

输出为 `<module>.patched.bin` 及 `.fixups.tsv`、`.gates.tsv`、`.sites.tsv`、`.changed.tsv`、`.cuts.tsv`、`.obs.tsv` 等表。

需要如实说明的仓库现状：`pack_android.py` 调用的是 `dm/tools/patch_nso.py` 并传 `--target android`，但当前树中真正解析 `--target`、写出 `# TARGET_ANDROID 1` 的副本在 `dm/android/tools/dm/tools/patch_nso.py`；`dm/tools` 下的文件保持上游 Apple 字节。这是上游字节保护策略与 Android 镜像并存的结果。

### 6.2 pack 结构

`pack_android.py` 从 dump 生成 pack，写入 `<game>/../<title ID>-work/android-pack/`。pack 不含 RomFS。

```
<game>/../<title ID>-work/android-pack/
├── main.patched.bin, main.fixups.tsv, main.gates.tsv, ...
├── sdk.patched.bin, sdk.*.tsv
├── main.android.key, sdk.android.key        # 完成标记，最后写入
├── rewrite_main.log, build_src.sha256
├── pack.tsv                                  # launcher 读取的清单
├── game.tsv                                  # profile 副本，供参考
├── shaders/v-<DMSH_VK_CHAIN>/dmsh_vk.lib     # SPIR-V 库
├── shaders/v-<V>/inputs.tsv                  # 输入摘要
├── nro.tsv, nro<n>.patched.bin               # 运行时加载的 NRO
├── scene_res/                                # 场景分辨率覆盖资源
└── cheats/                                   # 作弊码
```

`pack.tsv` 记录格式版本、title ID、版本、模块及其 build ID、RomFS 与 DLC 路径、着色器库路径和打包器提交。模块无 `.android.key` 即视为未完成，启动器拒绝加载。

### 6.3 一次 Prepare 的流程

手机侧 `PackService` 把准备拆为五步，每步可续，进度写入 `job.json`；服务持有 partial wake lock，进程被杀后恢复。

| 步骤 | 工具 | 作用 |
|---|---|---|
| identify | `DumpCheck.check()` | 校验 dump 的 title、版本与布局 |
| rewrite | `pack_android.py --code-only` | 重写模块代码 |
| split | `shader_split.py` | 扫描着色器容器 |
| shaders | `vk_android_build.py` | 翻译并打包 SPIR-V 库 |
| pack | `pack_android.py` | 生成 `pack.tsv` 与最终 pack |

PC/Mac 侧由 `scripts/bananative.bat` 或 `scripts/bananative.command` 准备环境并打开 `pack_gui.py`，GUI 调用的仍是同一个 `pack_android.py`。`scripts/build_ipa_from_nsp.py` 是上游 Mac/iOS 的全流程入口，无 profile 时先生成 survey。

## 7 游戏配置

### 7.1 profile 结构

每个游戏有一个 profile，目录为 `dm/games/<base title ID>/`，核心是 `game.tsv`（`key<TAB>values`），外加着色器表、可选 `patches.py` 与游戏说明 `README.md`。`game.py header` 把 `game.tsv` 编译为 `gen/<id>/game_profile.h`，使每个游戏编译出独立的 host。

### 7.2 键分类

| 分类 | 代表键 | 用途 |
|---|---|---|
| 身份 | `title_id`、`program_id`、`name` | program_id 用于 `svcGetInfo` 上报 |
| 应用身份 | `pad_layout`、`languages`、`perf_mode` | 手柄布局、语言、性能模式 |
| 版本与构建 | `build`、`modules`、`package`、`variant` | 每个版本一行，定义加载顺序 |
| 内存 | `mem_reserve`、`mem_alias`、`mem_stack`、`app_pool` | guest 地址空间分区 |
| NVN 与图形 | `render_cfg`、`render_cond`、`tex_flush_upload`、`depth_mode` | 翻译行为、纹理上传、屏障顺序 |
| 着色器表 | `shader_map.tsv`、`shader_facts.tsv`、`shader_pairs.tsv` | key、查询答案与配对 |
| 帧率 | `fps_target`、`fps_decouple`、`present_interval` | 帧步进、限帧、解耦 |
| 启动器设置 | `android_window`、`drs_ctl`、`option`、`recommend` | 玩家可见开关与推荐 |

### 7.3 消费方

| 消费方 | 选择方式 | 读取内容 |
|---|---|---|
| 着色器工具 | `DM_GAME=<id>` | 着色器表与 `shader_*` 键 |
| host | `GAME=<id>` | 生成的 `game_profile.h` |
| `pack_android.py` | `game.load(titleId)` | `build` 等重写相关行 |
| Android 启动器 | 编译进 `BuildConfig.NX_PROFILES` | 名称、版本、状态、推荐等展示列 |

新增游戏的流程是：对 dump 运行 survey，写 `game.tsv`，用重写器核对指令统计，在 Mac host 上启动调试到进入帧循环，提取并翻译着色器，最后做 Android pack 与手机测试。完整清单见 `docs/agents/README.md`。

## 8 启动器

### 8.1 职责与组件

启动器为 Java 加 C JNI，包名 `dev.nxnative.android`，测试版名为 `dev.raynex.android.test`。

| 组件 | 职责 |
|---|---|
| `MainActivity` | 游戏列表、设置、添加游戏、更新检查 |
| `GameActivity` | 在独立进程启动游戏、组装环境与输入 |
| `PackService` | 手机侧 Prepare 前台服务 |
| `ReadinessActivity` | 设备能力检查 |
| `SelftestActivity` | 图形自检 |
| `LogProvider` | 日志分享 |
| `NxApp` | 应用级状态与 `.nup` 打开 |

### 8.2 JNI 与环境变量

`Native.java` 按 title ID 加载 `libnxhost_<id>.so` 与 `libnxlaunch_<id>.so`，`nxlaunch.c` 把 JNI 调用转发到 host 的 `nxhost_*` 接口。接口按功能分组：启动与日志、Surface 与生命周期、输入、触控控件、帧率与覆盖层、运行时控制。

游戏启动时环境按以下顺序叠加，后写者胜：Advanced 开关、`env.txt`、游戏自身设置、`env-<title ID>.txt`。路径类变量受 `PROTECTED` 限制，防止玩家设置覆盖存档与 pack 路径。live control 文件 `DM_CTL` 允许在不重启的情况下调整图像与帧率相关参数。

### 8.3 pack 发现与校验

启动器按候选优先级搜索 pack：为游戏记录的 pack 文件夹、应用存储的 `packs/<title ID>`、游戏文件夹旁、以及向上若干级目录中的 `<title ID>-work/`。只有格式正确、目标为 android、代码完整且 build 与 dump 匹配、并且在本 APK 支持列表内的 pack 才会被接受。着色器库版本不匹配时给出准备或仍然启动的选择；着色器缺失在受支持的 Switch 2 游戏上可由 `shader_layer` 边玩边补。

### 8.4 存档与可观测性

存档通过 `DM_SAVE` 指定，备份与恢复使用文件锁和 manifest 校验，并以 `.pend1/.pend2` 前滚日志与 host 的原子改名对齐，保证中断后不会出现混合状态。可观测性由三层构成：运行日志写入每个游戏的日志目录并同步 logcat；overlay 在屏幕上显示帧率、GPU 时间、CPU 频率、温度与内存；`LogDigest` 在异常退出时摘要崩溃、`[RED]` 与错误行，帮助玩家和开发者定位。

## 9 端到端流程

### 9.1 从 dump 到首次运行

```mermaid
sequenceDiagram
    participant U as 用户
    participant L as 启动器
    participant P as 打包器
    participant G as :game 进程
    participant H as host
    participant V as Vulkan 回放

    U->>L: 添加游戏文件夹或 .nup
    L->>L: 识别 title ID 与 build，校验 profile 是否在 APK 内
    U->>P: Prepare
    P->>P: rewrite → split → shaders → pack
    P-->>L: 生成 android-pack
    U->>L: Play
    L->>G: 组装 env，启动独立进程
    G->>H: nxhost_main(pack)
    H->>H: load_modules，注册 gate，映射 guest 地址空间
    H->>H: guest_main → nnMain → 游戏帧循环
    H->>V: 提交录制的 NVN 命令
    V->>V: 解析 shader 库，建管线，draw 与 present
    V-->>U: 画面与音频
```

### 9.2 单次 draw call

游戏调用 NVN 绘制，命令被 `hle_nvn.c` 记录；提交时回放层遍历命令，更新 `vka_dstate`，进入 `vka_draw`；后者解析 program、维护渲染 pass、遍历绑定、取或建管线、绑定描述符与动态状态，最后发出 Vulkan draw 命令。present 线程按 timeline semaphore 等待完成，处理后显示，必要时插入帧生成。

### 9.3 游戏更新

新版本加入 dump 的 `updates/` 后，需要对比导入符号，用 `nso_fnmap.py` 把 per-build 地址迁移到新 build 并反汇编核对，为两个版本重建着色器表，然后重新打包。固定地址在新 build 上未经核对不得启用。

## 10 构建体系

### 10.1 构建方式

仓库没有 `Android.mk`，Android 侧使用 CMake 加 Gradle。

| 文件 | 作用 |
|---|---|
| `android/host/CMakeLists.txt` | 构建 `libnxhost.so`，arm64-v8a、API 33+ |
| `android/app/src/main/cpp/CMakeLists.txt` | 每游戏一个 `libnxlaunch_<id>.so` |
| `android/app/build.gradle` | product flavors、CMake、profile 编译进 `BuildConfig` |
| `dm/host/Makefile` | 上游 host 与单元测试，`GAME=<id>` 选择 profile |

host 构建通过 `-PnxGames=<title ID>,...` 为每个游戏生成一对库；游戏进程只加载自己的那一对。profile 不在 APK 内时，相应游戏被拒绝启动而不是崩溃。

### 10.2 机内打包器

每个 APK 都携带机内打包器，包含 CPython 3.14、仓库工具、翻译器和 SPIRV-Tools。stage 由 `android/ondevice/build.sh` 生成，Gradle 通过 `-PnxPackStage` 收入 APK；`-PnxPackEngine=fake` 构建仅用于界面开发的模拟打包器。这使手机侧 Prepare 与 PC/Mac 侧使用同一套工具。

### 10.3 发布类型

发布构建使用 `-PnxLive=true`、`-PnxVersion`、`-PnxVersionCode` 与 `-PnxReleaseKind`，后者决定应用内显示的更新类型标记。预览版本保留 `-preview` 后缀，构建参数不一致时构建失败。

## 11 版本与一致性机制

系统用四把锁保证“正确的代码、正确的库、运行在正确的版本上”。

| 机制 | 保护对象 | 失败表现 |
|---|---|---|
| 重写 key `.android.key` | 模块是否被当前重写器完整处理 | 启动器拒绝模块 |
| `.android.key` 的哈希输入 | 重写器文件、模块、`patches.py`、`game.tsv` 的 build 行 | 输入变化触发重写 |
| build ID 门控 | 所有固定地址与代码写保护 | 不匹配则不应用或 `[RED]` 中止 |
| `DMSH_VK_CHAIN` 与 `DMSH_VK_ABI` | 着色器库与回放层的契约 | 版本缺失时按兼容表处理 |

着色器链版本由工具文件的摘要生成，修改链工具后必须更新版本头并重建相应库；游戏 profile 的着色器表不进入链版本，而是进入每 shader 的 cache key 与库输入的 `inputs.tsv`。这套机制使得工具升级与游戏输入变化可以分别处理，避免无谓的全量重编。

## 12 质量保障

### 12.1 测试分层

| 层次 | 命令或工具 | 覆盖 |
|---|---|---|
| host 单元测试 | `make -C dm/host/tests GAME=<id> run` | 加载器、SVC、内存、线程 |
| 图形单元测试 | `dm/gfx/tests` | 与图形相关的改动 |
| Python 与 JVM 测试 | `dm/tools/tests`，含 `test_android_*.py` | 打包器、文档、启动器规则 |
| 真机短测 | `android/tools/nxrun` 等 | 约 20 秒漫游，系统驱动与 Turnip 各一轮 |

真机测试只使用测试应用，不覆盖正式版或 release，也不删除或覆盖存档。每轮都包含一次 Turnip 驱动运行，因为不少问题只在特定驱动上出现。

### 12.2 开发循环与文档约束

修改链工具、profile 输入、host 或 APK 后，需要按依赖顺序重建：更新版本头、重建该 profile 的着色器库、重建 host 与 APK。拉取请求只包含源码，不含二进制、版本锁文件或第三方树改动。

`AGENTS.md` 规定了知识落点：单游戏事实进该游戏 note，通用机制进 `docs/reference` 的对应条目并更新症状索引。仓库自带的 `dm/tools/tests/test_docs.py` 会校验所有相对链接、标题锚点、游戏 note 与表格行的一致性，以及入口文档的长度。本文的链接与锚点也已按该规则自检。

## 13 设计权衡与约束

| 权衡 | 选择 | 理由 |
|---|---|---|
| 模拟硬件与原生执行 | 原生执行 | 游戏代码直接在手机 CPU 上跑，代价是需要重写器与门禁 |
| 全量翻译与增量构建 | 增量、可续 | 首次准备耗时长，后续只需处理变化部分 |
| 全量预编译与边玩边编 | 两者并存 | 受支持的游戏可先玩后补 shader，降低首次等待 |
| 通用规则与游戏特例 | 通用优先 | 特例只在无通用解时用 profile 键或 build ID 门控 |
| 直接改上游与镜像维护 | 镜像维护 | 保持上游字节，便于持续合并 |
| 正确性与性能 | 先正确 | 动态渲染与全屏障即为例证，优化另行推进 |

已知限制包括：只支持 64 位 ARM 程序，32 位程序在 survey 阶段即停止；需要 Android 13+、Adreno GPU 与较大内存；部分图形特性尚未实现，如 SINT 附件变体、transform feedback、texel buffer；着色器翻译结果经 `spirv-val` 校验，但尚无 Adreno 编译器层面的实机覆盖；Android 上代码页可写别名尚未实现。完整状态以 `android/SHADERS.md` 与 `android/README.md` 为准。

## 14 关键目录索引

| 想了解 | 从这些文件开始 |
|---|---|
| 项目规则与知识落点 | `AGENTS.md` |
| 玩家视角的工作原理 | `docs/players/how-it-works.md` |
| Host 入口与启动链 | `dm/host/main.c`、`dm/host/loader.c` |
| SVC 与 gate | `dm/host/hle_svc.c`、`dm/host/hle_thread.c`、`dm/host/entry.S` |
| Android 平台适配 | `dm/host/plat/plat.h`、`dm/android/replace/host/plat/plat_android.c` |
| 图形回放 | `dm/android/replace/gfx/vk_android/vka.h`、`vka_draw.c` |
| 着色器链与版本 | `dm/gfx/nvn/dmsh_chain.h`、`dm/gfx/nvn/dmsh_chain_vk.h`、`android/SHADERS.md` |
| 重写器 | `dm/tools/patch_nso.py`、`android/PORTING.md` |
| 打包器 | `scripts/pack_android.py` |
| profile | `dm/games/README.md` |
| 启动器 | `android/README.md`、`android/app` |
| 调试与开发循环 | `docs/agents/README.md` |

## 15 术语表

| 术语 | 含义 |
|---|---|
| Horizon | Switch 系统的内核与用户态接口集合，RayNex 用 host 应答其系统调用 |
| SVC | Supervisor Call，游戏发出的系统调用，被重写为 gate 由 host 处理 |
| gate | 重写器插入的跳转块，把受管指令转到 host 的 C 实现 |
| NSO | Switch 可执行模块格式，重写器处理的对象 |
| build ID | NSO 的版本标识，用于门控固定地址与补丁 |
| NVN | Switch 的图形 API，Android 上被重放为 Vulkan |
| SPIR-V | 着色器中间表示，Vulkan 消费的格式 |
| profile | 单游戏配置集合，位于 `dm/games/<id>/` |
| pack | 由用户 dump 生成的游戏包，供启动器加载 |
| HLE | High Level Emulation，以功能等价方式实现系统服务 |
| Turnip | 高通 Adreno 的 Mesa Vulkan 驱动，可自定义安装 |
| LSFG | Lossless Scaling 帧生成，present 阶段插入生成帧 |
