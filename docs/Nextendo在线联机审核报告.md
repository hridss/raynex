# Nextendo 在线联机实现审核与多端验收报告

- 审核日期：2026-12-30（Asia/Shanghai）。
- 审核基线：分支 `feat/botw-multiplayer`，提交 [`9b5ba3c18`](https://github.com/hridss/raynex/commit/9b5ba3c18)，展开提交为 `9b5ba3c18243dd969fa15af2a0882bcff7d294b`。下文的“已实现”指该基线，不代表后续提交的状态。
- 证据口径：源码审查、隔离编译、模拟单测、游戏 IPC 与最小子进程实测分开记录。没有访问真实玩家账号、运行游戏原件、访问线上 Nextendo 服务或搭起两台真机；本文不记录凭据、账号标识或设备隐私信息。
- 结论：**账号登录、令牌与部分网络接管已实现；游戏联网链路存在 P0 阻断，多端接入不完整，不建议以“在线对战已支持”发布。**

## 1. 摘要与待办

| 问题 | 级别 / 处置 | 实际影响 |
| --- | --- | --- |
| [共用 HLE 固定离线](</Users/ben/work/raynex/services/S2A.Services/Host.cs#L833-L862>) | **P0 / 发布阻断** | 已登录也会报告无互联网、DNS 提前失败、游戏 socket 走离线实现。 |
| [DNS 黑名单先于 Nextendo 解析](</Users/ben/work/raynex/compat/tree/src/Ryujinx.HLE/HOS/Services/Sockets/Sfdnsres/IResolver.cs#L649-L713>) | **P0 / 发布阻断** | 即使夹具临时打开游戏联网，NEX、Pia 及合成 NPLN 目标的请求仍进不了 Nextendo。 |
| [共享开关与心跳配置互相覆盖](</Users/ben/work/raynex/services/S2A.Services/Online/NextendoSession.cs#L679-L697>) | **P1 / 先修再验收多进程** | 启动器保存关闭后，游戏侧心跳能再写回开启。Android 有共享配置和多入口编辑，有同类条件。 |
| [测试路径初始化失败](</Users/ben/work/raynex/services/S2A.Services.Tests/NextendoTest.cs#L19>) | **P1 / 修测试入口** | 原版测试宿主进入静态初始化就失败，泛指所有进入测试主程序的模式，不限于 Nextendo 单测。 |
| [Mac 默认前端缺入口；旧面板异常退出可能卡忙](</Users/ben/work/raynex/launchers/macos/Sources/RaynexLauncher/NextendoPanel.swift#L65-L76>) | **P1 / 平台交付与异常处理** | 默认 Mac 包不能从界面登录；旧版正常业务失败可解忙，但作业启动失败/非成功退出没有终态回调。 |
| [Android 状态写回与登录反馈](</Users/ben/work/raynex/android/app/src/main/java/com/hrids/android/AndroidNextendoSettings.java#L66-L123>) | **P0/P1 边界 / 写回一致性、P2 反馈 / 验收时一起处理** | 旧窗写回会丢服务层新字段；写失败后 UI 仍显示已退出；登录中先上报浏览器成功，登录后勾选显示也不刷新。 |
| 账号缓存、系统好友、NPLN 补丁与 BCAT | **P1 / 按游戏逐项验收** | 已有账号名称与好友码不等于系统好友、在线状态或让所有 NPLN 游戏可用。 |

这里不将服务端支持的游戏数量当成 Raynex 已测兼容数量。本轮经实测的跨设备对局与其他端的实际登录完成数为零。

## 2. 范围与集成边界

Nextendo 是外部社区提供的在线服务。本次只审 Raynex 的账号、网络接管及平台接入。路线边界参照 [联机总览](</Users/ben/work/raynex/docs/方案_联机总览.md#L8-L19>) 和 [Nextendo 说明](</Users/ben/work/raynex/docs/在线联机Nextendo.md>)：

- **Nextendo**：接管 NEX / NPLN 的账号与网络调用，目标包括登录、匹配、好友与在线状态。不是本项目运营的 NEX 服务端。
- **LDN 中继**：转发游戏原有 `nn::ldn` 数据，另有独立设置及中继宿主，不等同于 NEX 改道，也不能替代在线登录。
- **旷野之息合作线**：走自身协议与合作路线，不属于 Nextendo。本次没有审核或改动该路线，也没有把三条线混算成一个“已实现联机”总体。

Nextendo 的集成依据见[实现边界与验证说明](</Users/ben/work/raynex/docs/在线联机Nextendo.md>)。本轮没有重新向外部核对支持列表、账号政策、证书签发时效或审核版本之外的提交，不以线上服务当前状态代替本地代码的证据。

### 2.1 已实现的核心能力

| 能力 | 实现 | 本轮证据 |
| --- | --- | --- |
| 账号会话 | OAuth PKCE、公开客户端、回环回调、access/refresh、nx2 游戏令牌和心跳 | 模拟登录与回环测试；历史真实登录记录单列。 |
| 平台账号入口与导出 | 共用导出接口、Android 页面/登录、旧版 Mac 面板/作业后端 | 均为本地测试；真机界面未验。 |
| BAAS id_token | `nnex` 携带游戏令牌、版本声明、程序号条件、RS256 与 3 小时有效期 | 合成密钥、签发与验签单测。 |
| 账号服务接线 | PID、账号可用性、订阅判断、游戏令牌读取 | HLE 复核；不等同于所有游戏接口都完整。 |
| 服务器与证书 | 服务器按地址或配置、重定向规则、Nextendo 根证书验证 | 环境覆盖、合成根和主机名测试。 |
| 游戏网络接管 | DNS 钩子、SNI、ALPN、BSD socket 所需网络状态 | 部分代码存在，**实际调用路径受阻**；见 3.1。 |

## 3. 重点问题与重现证据

### 3.1 P0：共用宿主固定离线，已登录也不提供联网

[NextendoHooks.Install](</Users/ben/work/raynex/services/S2A.Services/Online/NextendoHooks.cs#L13-L44>) 在 Host 起局前安装钩子；随后 [Host.BootCore](</Users/ben/work/raynex/services/S2A.Services/Host.cs#L813-L880>) 仍以 `enableInternetAccess: false` 构造 HLE。没有发现产品调用方经由 Nextendo 或后续逻辑打开互联网权限；会话初始化及登录态变化只同步账号绑定/PID，不改配置。LDN 模式选择也不能解决 NEX 的联网问题。

游戏服务分别依据同一个联网标记决定行为：

- NIFM：[IGeneralService](</Users/ben/work/raynex/compat/tree/src/Ryujinx.HLE/HOS/Services/Nifm/StaticService/IGeneralService.cs#L156-L169>) 报无互联网连接；[IRequest](</Users/ben/work/raynex/compat/tree/src/Ryujinx.HLE/HOS/Services/Nifm/StaticService/IRequest.cs#L42-L122>) 先是 OnHold，后为 Error / Unknown112。
- DNS：[IResolver](</Users/ben/work/raynex/compat/tree/src/Ryujinx.HLE/HOS/Services/Sockets/Sfdnsres/IResolver.cs#L649-L659>) 的 GetAddrInfo 和 [GetHostByName](</Users/ben/work/raynex/compat/tree/src/Ryujinx.HLE/HOS/Services/Sockets/Sfdnsres/IResolver.cs#L423-L480>) 对非本地/数字地址提前回失败。普通及带选项入口共享阻断逻辑。
- BSD：[IClient](</Users/ben/work/raynex/compat/tree/src/Ryujinx.HLE/HOS/Services/Sockets/Bsd/IClient.cs#L129-L135>) 默认使普通 Socket 或 SocketExempt 走离线网络；LDN 只对其中特定模式豁免局域网数据 Socket，不授予 NIFM/DNS 权限。TLS 也依赖实际 Socket 路径。

**实测（模拟账号绑定、起始于实际 Host.Boot 与游戏 IPC，不连接真实服务器）：**

| 项目 | 期望 | 已登录且默认设置的真结果 |
| --- | --- | --- |
| 启动后状态 | 会话已登录；联网由配置决定 | SignedIn / linked=True / internet=False |
| 游戏 NIFM 查询 | 可联网配置为 Available / Success | Submit 后 `2 → 1`（OnHold → Error），GetResult `0xE06E` |
| 游戏 UDP Socket 类型 | 联网配置提供真实宿主类型 | `OfflineSocket` |
| 游戏 DNS，普通 API 目标的两个接口 | Nextendo 解析成功 | netdbError=1、gaiError=7、size=0，钩子调用 0 次 |

该组使用禁用 Nextendo、仅启用未登录两个负对照，结果仍为离线状态，不能证明在线配置。

### 3.2 P0：DNS 屏蔽先于重定向，打开联网仍然不够

两个 DNS IPC 入口正常联网分支都先检查 `DnsBlacklist`，再进入 Nextendo 的解析钩子。屏蔽规则覆盖名称中包含特定形式的 lp1 NEX、Pia 和 NPLN 域，和 [NextendoDns 内置目标](</Users/ben/work/raynex/services/S2A.Services/Online/NextendoDns.cs#L16-L45>) 存在重叠；例如内置规则要求的 NEX 与 Pia 会提前被拦截，依据见[映射规则](</Users/ben/work/raynex/compat/tree/src/Ryujinx.Common/Helpers/Patterns.cs#L64-L93>)。

| 合成侧验证：DNS 目标（仅指定角色与合成路由地址，不发业务数据） | 直接调用 Nextendo | 已登录且默认配置的游戏 IPC | 仅测试夹具放开联网后的游戏 IPC |
| --- | --- | --- | --- |
| 普通 API 目标 | 成功 | 失败 | 成功 |
| 马 8 NEX 目标 | 成功 | 失败 | 仍失败 |
| 斯普拉遁 2 Pia 目标 | 成功 | 失败 | 仍失败 |
| 合成 NPLN 目标 | 成功 | 失败 | 仍失败 |
| 小计（4 个目标 × 两接口） | **8/8 成功** | **0/8** | **2/8 成功** |

对接本次任务的两个 DNS API：GetHostByName/GetAddrInfo；根 hle 另核对带选项变体。命令 2/10/6/12 同属受影响入口。这里只证明本地路由链问题，不能把失败份额称为游戏成功率。

**验收方向：**保留未启用、未登录时的原离线行为，措施失败时也要保持隔离；未接入不得被当成已联网。对成功接管的 Nextendo 目标，DNS 和 socket 的权限语义应一致，不能靠绕过失败回成功兜底。联网条件与 DNS 提前屏蔽是两个独立问题。使用实际游戏 IPC 路径做正负对照，直接解析函数通过不代表游戏能够解析。宿主构造、动态登录态变化、退出、关闭开关及 LDN 场景都需断言。

### 3.3 P1：配置是共享快照，游戏侧可覆盖最新设置

启动器与服务层共用配置路径。服务层缓存配置，保存游戏令牌/PID/用户名等更新时，[NextendoSession](</Users/ben/work/raynex/services/S2A.Services/Online/NextendoSession.cs#L679-L697>) 对当前内存配置重写整份文件；启动器的开关修改则直接写文件。在长期运行的游戏进程里，游戏侧心跳可以把早先的 `enabled` 等字段写回原值。账号刷新、在线阻断等字段也存在丢失最新值或误保留旧值的条件。

**Mac 本地合成实测：** 隔离应用配置，假心跳接口返回 allow=true；游戏夹具执行一次状态回写时，实际启动器作业设置保存关闭，三次独立运行均是修改前 `enabled=False`、回写后 `True`（**3/3 发生覆盖**）。没有使用真实账户、真实心跳数据或网络服务。

**Android 局部合成实测：** 用临时目录与 JDK 17 编译未经修改的 `AndroidNextendoSettings` / `NextendoSettings`，以最小 Android 替身实际调用显示、开关监听和退出。

| 场景 | 期望 | 真结果 |
| --- | --- | --- |
| 原窗口在 service 更新之前读取 generation=1 / onlineBlocked=false；另一写方保存 2/true；再使用旧窗关闭开关 | 保留最新字段并只改开关 | 写回 **1/false**，新值丢失 |
| 对照：重新打开窗口再关闭开关 | 读取最新字段 | **2/true** |
| 注入不含 refreshToken 的局部写失败，再点退出（不触网） | 等写成功再显示已退出 | UI 显示已退出，日志有失败，磁盘仍可读为 linked=true |

这些是受控的合成条件，非设备故障投放或实际并发概率。Android 的共享路径与多入口风险见[库页](</Users/ben/work/raynex/android/app/src/main/java/com/hrids/android/LibraryActivity.java#L364-L367>)与[局内菜单](</Users/ben/work/raynex/android/app/src/main/java/com/hrids/android/MainActivity.java#L1525-L1532>)。写回必须按字段更新最新状态、协调另一个进程的变更，以文件失败或持久化结果决定向用户报告什么；不要因关闭/退出失败只是写日志便宣布完成。

浏览器登录也存在反馈时间差：Android 收到回调即显示成功，早于令牌与账号获取落盘；写成功后强制 enabled=true 但未同步勾选状态。业务失败、宿主回调异常与配置写入异常应分别展示正确终态，不把仅抵达 OAuth 回调当成账户已经建好。

### 3.4 P1：原版服务测试入口初始化异常

原版 Release 测试程序的 `--bsd-poll`、`--account-lifetime` 两条真实命令，在隔离临时目录都退出 134；日志均为 `System.TypeInitializationException` → `ArgumentNullException: path1`，静态 cctor 指向 NextendoTest 第 19 行，早于主程序里的 Host.Boot。该字段设置配置路径时直接读 `AppDataManager.BaseDirPath`。

本次为了继续测试，只在临时观察夹具中先初始化隔离数据目录，并覆盖等效的五组原单测断言、额外 IPC 观察；**定向通过不代表原版测试命令已通过**。未修改正式测试源码、未将此说明成完整门禁通过。

### 3.5 P1：Mac 默认发版前端缺入口，旧面板异常退出可能卡忙

- [Package.swift](</Users/ben/work/raynex/launchers/macos/Package.swift#L8-L23>) 与 [frontend_layout.py](</Users/ben/work/raynex/launchers/macos/frontend_layout.py#L20-L35>) 显示默认产品是 `RaynexApple`；构建的 [RaynexLauncher 设置页入口](</Users/ben/work/raynex/launchers/macos/Sources/RaynexLauncher/Views.swift#L443>) 只出现在回退前端。最终核对指定前端的动态设置定义，未发现 Nextendo 配置项。
- [旧版面板](</Users/ben/work/raynex/launchers/macos/Sources/RaynexLauncher/NextendoPanel.swift#L26-L76>) 能触发状态、开关、登录、退出作业。[main.py](</Users/ben/work/raynex/pack/jobs/main.py#L179>) 与 [nextendo.py](</Users/ben/work/raynex/pack/jobs/nextendo.py>) 是真实后端。模拟回环分发能到取令牌、查身份和退出作业；Mock 成功不能证明正式前端可用。
- 旧面板的忙碌态只在回调解除；作业正常成功发 `succeeded`，业务失败通常发 `completed` + `result.ok=false`。特殊启动失败或非成功退出可能不发 `completed`；这条异常路径只从调用链核对，未注入真实 Swift GUI 作业。不能用“业务 `ok:false` 已处理”推断所有失败均会解忙。
- 游戏执行路由的 [runtime_env 注入](</Users/ben/work/raynex/pack/jobs/build.py#L309-L313>) 确实能传到子进程，且有路径保真；详见 4.2。Mac 服务端真实启动仍需先修共用 P0。

### 3.6 P1/P2：其他功能缺口与条件风险

| 项目 | 实证或限制 | 验收边界 |
| --- | --- | --- |
| 好友 / 在线状态 | [FriendService](</Users/ben/work/raynex/compat/tree/src/Ryujinx.Horizon/Sdk/Friends/Detail/Ipc/FriendService.cs#L43-L85>) 好友列表与 ID 列表固定 count=0，[在线状态](</Users/ben/work/raynex/compat/tree/src/Ryujinx.Horizon/Sdk/Friends/Detail/Ipc/FriendService.cs#L239-L249>) 只记 stub 后返回成功。 | 游戏自带好友码能拿到不表示系统好友服务已支持。 |
| 账号资料缓存 | [ManagerServer](</Users/ben/work/raynex/compat/tree/src/Ryujinx.HLE/HOS/Services/Account/Acc/AccountService/ManagerServer.cs#L125-L130>) 的账号资料命令仍按未注册返回。 | 依赖生日、国家等资料的游戏需定向验收。 |
| NPLN / 会员特例 | NPLN 签名补丁及 BCAT 待接；没有服务专用 BAAS 密钥时，会员/签名依赖行为有限制。 | 不据 NEX 通用令牌签发通过宣称 NPLN 或特殊会员场景可用。 |
| TLS / SNI / ALPN | SNI 接受最近一次重定向映射，ALPN 的 h2 取决于游戏请求及目标标识；读取的是待请求协议而非实际协商结果。复用同一 IP 的不同目标可能使反向 SNI 指向最后写入者。 | 未设 SNI、共享 IP、多域交错、NPLN h2 协商及证书续期以实际握手为准。 |
| 日志 / 错误可见性 | 心跳网络错误发生后只重试；仅从 Nextendo 层状态检查“已登录”，无法证明 HLE 权限、服务端接受或游戏内成功。 | 真机需同时记录游戏侧和请求结果，诊断要另按游戏输出脱敏。 |

## 4. 多端情况

### 4.1 平台矩阵

| 平台 / 发行形态 | 实际入口 | 登录 / 配置传递 | 游戏在线链路 | 现阶段判断 |
| --- | --- | --- | --- | --- |
| Android | 库级和局内 Nextendo 页；默认进程负责登录与保活，`:game` 进程启动前注入配置 | 已接，回调/状态写回有上述风险 | 有游戏服务构建路径，仍受共用 P0 阻断 | 接入最多，优先做真机验收 |
| Mac 默认新版前端 | 默认装的是 RaynexApple | 未找到可见 Nextendo 入口；共享作业后端可复用 | 构建产品远未证明实机对局 | 正式包缺登录能力 |
| Mac 旧版回退前端 | 设置页 `NextendoPanel` | 有 UI → 作业 → 配置路径 | 仍受共用 P0 阻断 | 只证明旧前端路径和模拟测试 |
| iOS / iPadOS | 服务导出与构建已有，平台应用代码未找到成品入口接入 | 未完成 | 共用层阻断且游戏客户端链未验 | 不能标“支持 Nextendo” |
| HarmonyOS | 服务导出与 S2A.Ohos 构建已有 | 未找到成品页面、回调编排或游戏起局链 | 未验 | 不能标“支持 Nextendo” |
| Windows | 文档提及启动器，现有核过的代码入口/调用链未显示独立 Nextendo 设置/登录接入 | 服务工具接口不是成品客户端 | Windows 主要出包给 Apple 设备，不作为本报告的游戏验证载体 | 典型运行端待证，历史抽成登录不等同实时支持 |
| Linux | 启动器原型与 Android 构建辅助有对应目录，不含本次有效游戏接入证据 | 不据导出函数或目录名认作已接 | 未验 | 不列入当前玩家支持范围 |

平台根目录的 Nextendo 静态命中为空只指当前树中未发现对应接入，不是对历史或所有构建产物存在性的断言。需要同时检查前端和动态设置：**共用接口存在不等于平台入口存在。** [C ABI 导出](</Users/ben/work/raynex/services/S2A.Services/Online/NextendoExports.cs#L21-L79>) 和 [iOS/鸿蒙共用服务构建依据](</Users/ben/work/raynex/ohos/cs/S2A.Ohos.csproj#L33-L48>) 最多证明可复用基础，没有跨端游戏连接验收。

### 4.2 Android 与 Mac 的运行路径及实测读数

| 场景 | 实际结果｜分母 | 边界 |
| --- | --- | --- |
| Android 设置/接口专项 | 6/6 通过，含 SHA-256 与 scope 负对照 | 编译零改动的 Java 策略，真实系统 OAuth 未验。 |
| Android 应用 UI 接线静态检查 | 2/2 | 不验证真实触摸与布局。 |
| Android 局内菜单/相关静态检查 | 2/2 | 不证明游戏启动或游戏网络。 |
| Android 构建变体 | 默认 build.gradle 变体为 diagnostic；game 需要 OpenSSL 与静态服务，core 运行时进入完整 `Exports.Initialize`，诊断 native bridge 不走完整 `S2A_Init` | 后续联机测试须使用 game 包，诊断包只证明 GPU/引擎等诊断路径。 |
| Mac Python 登录与前端选择测试 | 指定单测 11/11（回环登录 5 + 布局 6）；独立 CLI 请求 5；回环授权/取令牌/退出 4 | 都是离线合成，非仓内单测合计 20。 |
| Mac 真实启动脚本 + 模拟最小宿主 | 4/4，验证注入后值原样进入真实子进程 | 只证明配置环境传递，不调用真正游戏，不证明 enabled 生效。 |
| Mac 路径与配置状态矩阵 | 4 类路径 × 7 种状态 = 28；父函数与最小子进程各 28/28，父环境未改 28/28 | 见下方规则；未编译或点按 Swift GUI。 |

**Android 运行细节：** [主活动启动前点](</Users/ben/work/raynex/android/app/src/main/java/com/hrids/android/MainActivity.java#L483-L487>) 位于测后/调试配置块之外，在创建游戏宿主之前设置共用配置路径。[AndroidNextendoSettings](</Users/ben/work/raynex/android/app/src/main/java/com/hrids/android/AndroidNextendoSettings.java#L51-L64>) 指向应用私有目录；[登录保活服务](</Users/ben/work/raynex/android/app/src/main/java/com/hrids/android/NextendoSignInService.java>) 与 `:game` 是不同进程。以上证明接线成立，不证明进程冻结、系统杀后台、真实浏览器回环或特定 ABI 设备均通过。Android 与 Mac 的真前台登录都尚未验收。

**Mac 配置矩阵：** 路径用普通 ASCII、带空格、中文、中文加空格四种；分别覆盖不存在、同名目录、空对象、`enabled=false`、`enabled=true`、文件缺失但父进程继承另一个配置、同存时私有文件覆盖继承。前两者无继承时不设路径且不建私有文件；空对象/关闭/开启三种文件存在情形，确实原样传递可读配置路径；系统继承与覆盖分别按两种预期生效。**缺少私有文件不意味着清空继承值：** [core 环境构造](</Users/ben/work/raynex/pack/jobs/core.py#L1241-L1245>) 保留该键，[runtime_env](</Users/ben/work/raynex/pack/jobs/build.py#L309-L313>) 仅在私有文件存在时显式重定向。连私有配置或 `enabled` 均不在这里决定真实游戏联网，真联网仍受 3.1 / 3.2 阻断。

**Mac 正常路径：** 旧面板调用作业，经 Python 状态/开关/登录/退出分发，再由游戏启动配置传入。正式前端缺少界面是发布阻断点；不能只为测试把开发环境变量当成玩家可用的默认路径。

## 5. 游戏兼容与能证明到哪一步

| 类型 | 审核结论 / 下一验收条件 |
| --- | --- |
| 马 8 豪华版 | 已有目标 NEX 路由，但游戏 IPC 仍被 P0 截断；适合作首个双设备 NEX 验收目标。 |
| 斯普拉遁 2 | Pia 路由和会员、资产相关条件需同时通过；路由单测成功不是在线大厅解锁。 |
| 宝可梦朱/紫及其他 NPLN 游戏 | 需核实签名补丁、BCAT、实际 h2 和版本匹配；合成 NPLN 行为只证明本地调用错误。 |
| 动森等账号资料相关游戏 | 除核心路由外，资料或资产接口可用性需逐项确认。 |
| 其余第三方服务支持的游戏 | 仅作为候选，不据 Nextendo 公开支持列表给玩家承诺。 |
| 旷野之息 | 非本报告 Nextendo 测试对象，不能套用兼容数字或在其他合作线中“借通过”。 |

本轮没有以游戏分辨率、帧率、性能或存档功能作为 Nextendo 成功标准，也未使用玩家存档作验证素材。真机使用已有合规测试游戏、独立测试账号与精确匹配版本，并保留输入为人工控制。

## 6. 验收顺序与通过门槛

1. **先止血并恢复测试底座。** 修正服务层配置路径初始化，并恢复正式测试的定向运行。非 Nextendo 用户的原离线与 LDN 路径需回归。不要让测试初始化异常掩盖联网问题。
2. **共用的 P0 两件一起验收。** 校验 Host 构造、动态会话和登录失败时的 NIFM/NSD 语义、联网配置与实际普通/带选项 DNS、Socket、SocketExempt。覆盖正路由、关闭、启用但未登录、退出、LDN 独立模式以及失败目标；确保规定的离线场景不返回联网成功。DNS 纯函数、真实 IPC、游戏侧反馈和实际双向收发属于不同证据层，前一层通过不可替代后一层。
3. **稳定账号及设置。** 重启、续期、撤销/被拒、换号和退出、多进程读写、旧窗口写回、写失败与资源不足、异常退出反馈。以文件最终状态和刷新后 UI 为准，旧 generation 不得重放覆盖新的独立字段。
4. **优先完成两端真机。** Android 用 game 包，核实允许网络访问、前台登录，Android 与 Mac 默认正式发版都要能进入玩家界面。两台设备用不同测试账号、同一精确支持版本和不同网络/公网环境，分别核验：
   - 账号登录/令牌、DNS、TCP/UDP 和 TLS 成功日志；
   - 游戏内能进入在线服务、同赛局、完成比赛并正确结算；
   - 客机断开和重连、主机退出、关闭开关、主动退出、重启后状态可持续；
   - 清除游戏缓存测试不会把偶然连接归功于正确认证；只在确认阶段边界失败时对相关路径做最小化验证，避免暴露任何凭据。
5. **逐类扩展，不按服务端支持数扩张承诺。** 先 NEX，后带 SNI/多域交错与 h2 的 NPLN，核实专用游戏版本及补丁/BCAT，再覆盖系统好友、在线状态、账号资料缓存。iOS、鸿蒙及每个声称支持的运行端分别走相同入口、权限和游戏通信链；Windows/Linux 未接构建/玩家层不标已支持。
6. **每次平台报告带验收分母。** 注明包或提交指纹、系统与硬件、游戏号/精确测试版本、账号间隔离、网络条件、设备数、实测局数、成功局数、失败阶段、真实游戏内证据。记录“已完成真机登录”与“完成在线对战”为两个独立计数，不把模拟测试、历史记录、网页登录和构建补齐混在一起。

## 7. 本轮实测记录、限制与复现

### 7.1 证据账

| 类型 | 证据与分母 | 说明 |
| --- | --- | --- |
| 共用服务层编译及测试 | Release 离线编译通过（0 错误）；在原版测试启动失败之外，临时隔离夹具等效执行原 Nextendo 单测 5 组 / 断言 23 项通过；退出前停止服务检查通过 | 编译警告未作零警告承诺；单测内临时自签根不计真实 Nextendo 可能更新后的线上证书。 |
| 服务端业务和 TLS 的历史外部证据 | [现有文档](</Users/ben/work/raynex/docs/在线联机Nextendo.md#L81-L85>) 记载 2026-12-08 Windows 独立程序真实登录、换令牌及心跳接口通过 | 历史引用，不重新联网核对，不算此次真机联机。 |
| HLE 源码复核 | 共用 Networking/DNS/TCP/UDP/TLS/ACC/NSD 路径，二次独立检查 | 未冒充最新版真实游戏实跑。 |
| 游戏 IPC 对照 | 已登录默认配置；禁用/只启用未登录负对照；仅合成夹具放开联网的 A/B 对照；固定目标/接口覆盖率见 3.1/3.2 | 使用无害合成值、受控假外部解析及网络隔离，未访问线上服务。 |
| 平台模拟检验 | Android 专项 / UI / 局内静态分母、Mac 登录/前级后端/模拟分发/环境矩阵见 4.2 | 不折算成仓库完整单测、不折算成真机通过。 |
| 本轮未验 | 真实设备、真实 GUI 操作、证书链真实握手/ALPN、真实 NEX/NPLN 登录、NAT 与跨网、多机匹配、完整对局、能耗与网络性能、其他运行平台 | 不能用静态证据代替；结论仅限被覆盖的路径与条件。 |

参考运行环境（主机测试）：Apple Silicon Mac / macOS 27.0 arm64，.NET SDK 10.0.405，Python 3.12.16，Android Java 策略以仓库 JDK 17.0.21.1 编译。不同测试依其入口使用独立临时数据、隔离宿主和占位内容。审核中的合成夹具已清理，产品源码未改；交付时仅新增报告并更新相关索引。

### 7.2 可对照的既有测试命令

下列命令是**已存在的入口**；其中原版服务测试启动异常是待修问题，不能据目录存在/编译成功推定所有命令均通过。新文档检查命令见[贡献规范](</Users/ben/work/raynex/CONTRIBUTING.md#L81-L94>)。

```sh
# Mac 模拟 OAuth / 状态 / 退出和默认前端选择
python3 -B -m unittest -v pack/jobs/tests/test_nextendo.py launchers/macos/Tests/test_frontend_layout.py

# Android 设置策略、应用 UI 接线、局内静态接线（使用临时 JDK 路径）
jc=$(bash android/tools/jdk17.sh)
export PATH="${jc%/*}:$PATH"
python3 -B android/tests/nextendo_settings_test.py -v
python3 -B android/tests/app_ui_wiring_test.py -v
python3 -B android/tests/ingame_gear_test.py -v

# 原版服务测试，需检查退出码；已知静态初始化异常须先修
bash services/test.sh

# 文档和相关索引检查
python3 -B tests/docs_consistency_test.py
```

本轮对 IPC、只读日志计数和配置写回采用了临时观察夹具，分别记录来源与真实分母，没有把临时夹具纳入仓内测试账，也没有用 `--no-restore`/`--no-build` 等简化编译运行作为完整 contributor 门禁。需要重跑 P0 回归时，应把真实入口的断言纳入正式测试，并在修复前后报告红/绿及负对照；本轮仅报告缺陷、证据与修复建议，不声称已修复。
