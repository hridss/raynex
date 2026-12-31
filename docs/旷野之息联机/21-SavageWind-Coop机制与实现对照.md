# 21　SavageWind-Coop 机制与 Raynex 实现对照

**基准**　2026-12-30 核对 SavageWind-Coop `7f05b79`（0.7.7，SW129）与 Raynex `9b5ba3c18` 工作区（含已有的 Mac HUD 帧同步改动），游戏版本 Switch 1.9.0。下文区分参考行为、代码调用和已记录的实测。

**范围**　涵盖参考库 `runtime/coop/` 的 87 个实现片段和 1 个共用头文件，以及外层调度、传输、菜单、启动器、资源生成、分屏与语音。第 4–9 节每一行对应一个文件，文件名链接到固定提交，省略 `.inc`，头文件保留后缀。第 10 节按事件号复核发送路径。第 11 节提供验收顺序与开关索引。属于模块级静态分析，未逐个执行开发开关、每种怪物、每种装备或每个任务。只看到校验器、队列、缓存或配置时，表中明确停在哪一步。

- **查一端有怪或死亡残影**，先看第 3 节，再看第 6 节中的敌人武器、掉落和布娃娃。
- **查一个功能为何没生效**，先查第 4–9 节对应模块，再用第 10 节反查线上事件。位置、动作、敌人等连续状态另走第 2 节的快照。
- **准备实现**，从触发条件、对象身份、主控权、落地调用、释放条件五处逐个验证。参考文件路径相对 SavageWind-Coop 根目录。Raynex 主要入口是[适配层](../../mods/botw_coop/adapter.c)、[网络层](../../runtime/src/s2a_coop_net.c)、[事件桥](../../runtime/src/s2a_coop_w_bridge.c)、[设置页](../../launchers/macos/frontend/Sources/NX2Apple/LaunchSettingsSheet.swift)和[会话配置](../../pack/jobs/coop_save.py)。

**本轮人工测试**　大地图能看到队友箭头，选中后传送到队友附近的功能缺失。详见[地图与暂停菜单两条入口](#coop-map-teleport)、[菜单逐页核查](#coop-menu)及[可靠事件执行情况](#coop-event-gaps)。

[移植边界](#coop-port) · [会话与传输](#coop-wire) · [敌人缺失与残影](#coop-enemy) · [模块清单](#coop-modules) · [事件索引](#coop-events) · [验收与开关](#coop-check)

<a id="coop-port"></a>

## 1　能否整体移植

**行为可以逐项对齐，完整移植要替换执行接口并核对资源。** 两边都在运行各自的游戏世界。每台机器自己加载场景、运行物理、处理背包和存档。网络只交换选定状态、输入和事件。同一个敌人即使名字相同，也可能是固定放置对象、随机生成对象、剧情临时对象或另一台机器的副本。全量复制内存地址不能建立这种对应关系。

| 层 | SavageWind-Coop 的依赖 | Raynex 的接入方式和边界 |
|---|---|---|
| 游戏帧与函数调用 | `runtime/coop.c` 的 `rt_coop_game_frame` 从帧更新进入，`guest_call` 使用重编译运行时的 CPU 上下文调用游戏，调用后恢复上下文 | `botw_install` 核对站点并安装帧跳板，`guest_frame` 在游戏线程用当前映像和 ABI 访问对象。移植每个新调用前核对参数、返回值、指针和对象寿命，游戏偏移留在 Mod |
| 玩家与对象 | 游戏指针、生成参数、临时页、模型、碰撞体、动画和声音句柄互相引用 | 线上只传玩家号、区域、HashId、动态编号和可序列化属性。本机用对象地址、处理单元和代次复核。演员删除后禁止继续读指针 |
| 资源 | `Co-op/build_overlay.py` 组装覆盖层，`bfres_rename.py`、`armor_dye.py`、`astree_tables.py`、`look_clips.py` 分别处理资源命名、染色、动作表和外观动作。运行时文件服务参与装载 | 先检查目标包能否解析所需的模型、动作、声音、物品表。只提交生成工具和合成夹具。资产缺失与同步错误分开诊断，见[资源手册](15-资源生成与替身构建手册.md) |
| 房规与配置 | `runtime/ui`、`Co-op/launcher`、个人设置和环境变量分别承载玩家选择、房间选项和调试选项 | 启动器配置按用户存，本局生成 `session-coop.ini`。访客读取房主房规。传入配置、线上广播、客户端采用、游戏内效果需分别验证 |
| 平台与交付 | `Co-op/COOP-HOWTO.md`、`setup_coop.*`、`play_coop.sh`、平台打包脚本，另有 Steam、端口映射和多进程分屏 | 通用宿主只提供平台和运行时接口。Mac 插件与窗口宿主配套核验。不能从 Mac 通过推断其他平台已接入 |
| 来源与复用 | 参考库根 `LICENSE` 标示 MIT。如直接引入对应源文件或实质片段，保留适用的版权和许可文本，第三方目录另查 | 本文描述行为和接口。代码许可与游戏资产来源分别核对，仓库不收游戏文件、密钥或存档 |

### 一帧的顺序为何重要

参照 `runtime/coop.c:710` 起的调度。以下只列有依赖关系的先后顺序。

1. 读取会话、菜单、读档和场景状态。暂停、剧情和加载会限制创建对象或应用变化。停用时清除本模块设置的临时限制。
2. 发布本机状态，更新主替身，再定位坐骑、瞄准、布娃娃和追加玩家。装备和脚、手修正依赖当前骨骼。旧骨骼不能带入新替身。
3. 先更新敌人身份、生命和控制权，再处理敌人布娃娃、掉落、消失、武器。收到死亡后仍强制跟随会与原生死亡流程冲突。
4. 地面物品先认领背包变化，再做世界和共享物品差量。料理的背包操作先于赠送协议。重复认领会让一件物品结算两次。
5. 世界事件落地后再显示飞箭。陀螺仪操作先于物理对象归属判定。进度、倒地、休息、菜单、存档和重载保护各有独立状态，不能用一个“已联机”开关统管。

<a id="coop-wire"></a>

## 2　会话、传输和权限

`runtime/coop_net.c` 负责连接、会话回声、地址确认、房主转发、超时、事件确认及分片。参考房间容量为 8 人，默认 UDP 端口 47000。房主编号为 0，名册数组下标不代表玩家号。重连后还要核对会话，同一席位的新人不能继承前一人的待收料理或旧半包。

| 通道 | 携带内容与接收规则 | Raynex 现状及验证点 |
|---|---|---|
| SWCO | 高频玩家状态、区域、姿势、动作序号、装备、朝向、瞄准和来源。房主转发时保留原玩家号 | 有状态收发和名册。逐人测迟到、掉线、复用编号和跨场景。额外玩家能投影到地图不代表各有角色模型 |
| SWCN | 名称、玩家号、外观与颜色、主机选项。`tint` 低四位为识别色，高四位为外观号。房规有“已知”状态 | 配置与部分房规已接。本版发送 `tint=0`，地图和护甲采用本机视角的蓝色。对齐个人选色需保存、广播、转发、接收和热更新 |
| SWCA | 发送动画树各层及输入。动作名称相同也可能是下一次动作，须比较序号和进度 | 有动作树、序号和替身播放路径。检查跑动同时拉弓、同招连击、切换动作后旧输入释放 |
| SWCE | 敌人身份、累计伤害、加载、控制、位置、动作和动态名字，兼有时钟等字段。一个包可带 16 个条目、2 个轮换名字 | 有扫描、收发、位置跟随和生命结算。名字按 ID 缓存，每只怪独立计时。当前发送 `hour=-1`，天气与时钟不能据此判定完成 |
| SWCB | 物理对象位姿、速度、归属与代次。移动、释放和静止后的归属都要可收敛 | 有对象跟随和持有者判定。需测试同抢、交接、落地静止、掉线后恢复本地物理 |
| SWCV | 地址确认与可靠事件共用标识，按包结构区分。事件有序号、确认、重发和去重。参考队列 128 项，每包最多 8 项 | 有分派、中继和若干落地路径。传输确认、应用成功、玩家看到结果是三项不同证据 |
| SWCK | 大包不能正常到达时拆分，参考单段负载上限 1160 字节，重组后再按原消息解析 | 有分片收发。验证乱序、重复、缺一片、跨会话旧片和短包继续到达 |
| SWCR / SWCD | 玩家与敌人布娃娃姿态分别传送，按对象匹配，在正常动画恢复时释放骨骼控制 | 未找到等价的两条完整收发与骨骼播放链。单个倒地动作无法表达每根骨骼 |
| SWCF | 房主向访客发送附近生态快照，配合轮询、名册和移除事件 | 有编解码，未见网络层调用。小型随机动物默认各端独立，见第 9 节 |
| SWCS | 可选邻近语音，`coop_voice.c` 管采集、传输和播放。玩家距离规则与角色配音分开 | 未定位对应实时语音管线。名册能传昵称不表示麦克风已接通 |

**接入分支。** `coop_steam.c`、`coop_steam_proc.inc` 处理可选 Steam 接入，`coop_upnp.cpp` 和 `coop_upnp_logic.c` 处理端口映射，`coop_split.cpp`、`coop_split_linux.inc` 管本地多实例。验证直连时把这些路径分别记账。Raynex 的 RXD1 独立决斗使用 47001，属于额外功能，不能用于证明普通房间战斗兼容。

**房规核查。** 参考共享进度、共享背包默认各自关闭。卢比共享依赖共享背包。共享剧情、友伤、菜单内世界运行、菜单受击、死亡处理、休息投票、房主统一存读档分别生效。额外敌人数量和生命百分比是两项独立难度设置。访客晚加入先从当前房主获取设置，再处理本地差量。当前 Raynex 已有部分配置入口，未发现游戏适配层完整消费共享进度、卢比、统一存读档三项的证据。

### 启动器、分屏和语音如何与会话衔接

以下条件来自参考版 [玩家说明](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/Co-op/COOP-HOWTO.md)及对应代码，不能当作 Raynex 已有的选项。

| 路径 | 谁决定、什么时机生效 | 复测要点 |
|---|---|---|
| 选择联机模式 | 个人选择开房或加入，主机维护成员、房规和中继。先确认能互收状态，再判断是否在同一世界 | 同协议、同房间、双端入世界、同区、更新年龄分别记录。握手成功后仍可能因跨区域看不到人 |
| 存档与重启 | 各实例保留自己的文件，统一存档仅协调保存和载入时刻。更换外观需要重新装载文件 | 检查临时缓冲、会话与角色对象全部重新绑定，验证原单机档可独立读取 |
| 分屏与输入 | 本机启动多个游戏实例，手柄各自绑定。共享窗口支持横向或纵向，也可分窗口、分显示器。参考版允许在已加入的常规房间再加本地玩家，Steam 加入有例外 | 交换手柄、关闭第二实例，再次加入后检查玩家编号和各自存档。三人布局的第四格读取共享 HUD |
| HUD 缩放 | 每人选择自己的整体与分组比例。参考整体可至 200%，分组可按整体的 50%–200% 或隐藏 | 原生游戏元素与宿主叠加图层坐标分开核对，验小地图旋转、宽屏、隐藏与窗口重建 |
| 语音 | 每人自选是否启用，默认关闭，可按键说话或开麦检测。房主选择 15、30、60 米或全域，默认 30 米。分屏只用首位玩家的音频设备 | 验权限、静音、麦克风释放、跨区、距离衰减和说话指示。默认关闭时不应打开麦克风 |
| 资源与 Mod 组合 | 参考版的设置脚本生成覆盖层，运行时文件服务装载，外观编号依赖对应资源表 | 分别记录游戏版本、联机代码、覆盖层和外观清单。相同数字在两端必须指向同一模型与动作 |

<a id="coop-menu"></a>

### 2.1　玩家能从哪里操作

2026-12-30 按参考版 [`k_rows`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/ui/coop_menu.mm#L85-L332) 核对 9 页共 142 行。去掉 12 行子页导航，页内合并设置与局内的同名行（`_L`），8 个玩家席位合为一行，得到 **84 个菜单项**。房间码在联机页填写、在房间页复制，分开计。按键操作和后台机制另查，例如大地图的 A 键不在这 84 项里。下表按入口盘点，数量不代表独立功能数或通过率。

| 参考页 | 项数 | Raynex 已接路径 | 未实现或仍需核对的玩家行为 |
|---|---:|---|---|
| SETUP 启动 | 6 | Mac 按款启用联机、选择主客、填写昵称并起局。[本地合作档](../../pack/jobs/coop_save.py)按用户和世界分代 | 参考版可选择、切换或新建合作档。未见 Mac 联机页对应的三个操作，切换前应说明未保存进度的影响 |
| ONLINE 联机 | 6 | 直连、访客地址和端口、房间码。房主监听端口有 `S2A_COOP_PORT` | 缺房主端口输入、自动端口映射与释放、Steam 连接方式和好友房主选择 |
| LOBBY 房间 | 8 | 网络层维护成员和状态 | 缺局内房间状态、路由器状态、局域网地址与房间码复制、成员列表、刷新、离房返回标题和[传送到队友](#coop-map-teleport) |
| PLAYER 个人 | 11 | 队友衣料固定蓝色，地图按窗口换算 | 缺个人颜色、外观选择及应用、传送开关、HUD 总比例和心、体力、小地图、方向键与能力、传感器与天气、操作提示六组独立缩放或隐藏 |
| MARKS 标记 | 12 | 有自动箭头、昵称和生命体力数据 | 缺头顶名字与字号、队伍面板、屏外箭头模式与大小、描边色、距离、头顶箭头、角色轮廓模式与粗细、倒地倒计时位置、图钉与印章共享档位 |
| OPTS 房规 | 13 | Mac 提供其中 10 项，见下表 | 缺复活点选择、休息方式、额外敌人数。已有选项仍需验证实际效果 |
| DISH 料理 | 2 | 能收请求并回拒收 | 缺选菜和赠送。还要核对背包内赠送入口、收件人及结果。共享料理差量另走事件 42 |
| VOICE 语音 | 6 | 未见 SWCS 游戏语音链 | 缺启用、按键或开麦、房主选范围、音量、麦克风增益和设备选择 |
| SPLIT 分屏 | 20 | 有多人网络名册，Mac 同机多窗口测试用独立进程 | 缺添加与移除席位、布局、窗口或显示器、手柄分配、三人地图缩放、共享配置，以及第 2–4 人各自的名字、声音、设备、音乐 |

**房规从界面到游戏**　[Mac 设置页](../../launchers/macos/frontend/Sources/NX2Apple/LaunchSettingsSheet.swift#L653)有 9 个布尔开关和 2 个选择或数值控件。其中 `world` 是 Raynex 自己的世界同步开关，故与参考页重合 10 项。[配置](../../pack/jobs/coop_save.py#L415)还保留 `respawn`，共 12 个字段。以下按[房规打包](../../runtime/src/s2a_coop_pvp.c#L183)、[名册收发](../../runtime/src/s2a_coop_net.c#L825)和[游戏帧调用](../../mods/botw_coop/adapter.c#L5460)分开判断。

| 参考房规 | 当前代码能做到什么 | 缺口与验收 |
|---|---|---|
| 玩家伤害、共享剧情、敌人生命 | 有房主选项、受击判定、剧情启动和按人数调整生命的调用 | 分别测关闭友伤后的敌弹、个人剧情例外和离队再加入时敌人生命。敌人生命加成不改变数量 |
| 菜单继续运行、菜单受击 | `hit_protected` 读取两项，用于受击资格 | 缺持续模拟、被击关菜单及松键后才重开。分别测地图、装备轮盘、新物品弹窗和读档 |
| 共享背包 | `coop_inv_shared` 要求世界和背包均开启，普通物品差量能调用增减 | 缺首次按较高数量对账、装备槽、升级、暂停中反馈、满包恢复和共享料理 |
| 共享进度、共享卢比、房主统一存读档 | 房主能发选项，网络层提供 `share_prog`、`share_rupees`、`hostsave` 读取函数，适配层未调用这三项 | 分别验远处开塔与奖励、背包共享关闭时的收支、按同一保存时刻读回各自的档 |
| 死亡处理、复活点 | 有死亡通告。复活点能编码解码，未见访客按选项执行复活 | [参考枚举](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L317-L322)中 1 为限时救援失败全队死亡，2 为共同命运，3 为限时救援失败仅本人死亡。[Mac 中文兜底](../../launchers/macos/frontend/Sources/NX2Apple/LaunchSettingsSheet.swift#L919-L924)把失败一起倒下写在 3，1 没写失败范围。须核对显示、发包与实际结果 |
| 休息方式、额外敌人数 | 休息只有事件校验。未见额外敌人选项 | [休息模式位](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.c#L951)未接。额外敌人是参考版实验选项，按 2、3、4 倍普通怪验收，大型敌人与首领保持原数 |

[共享标记](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/mapmark.inc#L650-L696)是个人设置。第一次扫描只登记已有标记，后续按设置发送新增和删除。[同色图钉保护](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/mapmark.inc#L619-L627)保留本人的图钉。语音距离与休息方式由房主决定。Raynex 现有 `share_opts` 组包未写入语音距离与休息模式，[竞技场等级位](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L352-L353)也未在 `revive` 高字节填入。分别用不同语音距离、仅房主休息、不同竞技场进度做主客对照。

<a id="coop-enemy"></a>

## 3　敌人同步、死亡回收与残影定位

### 3.1　同一只怪如何识别

| 场景 | 参考的处理 | Raynex 当前差距 |
|---|---|---|
| 营地、哨塔等固定怪 | 读取地图放置的 HashId。在同一 ID 的多个候选中区分已初始化对象与休眠对象。是否在本机地图加载由游戏决定 | 按 HashId 合并，偏好有刚体、生命大于 1 的对象。两端存档击杀旗标不同、地图还未加载、敌人变体不一致时，不能仅靠发位置在另一端补出固定怪 |
| 夜间骷髅、蝙蝠等动态怪 | 生成端分配含来源的编号并运行 AI，发送名字、加载标志、位姿。副本跟随，不得再以生成者身份发布 | 已限定只有原生对象发布 `SPAWNED`。一端生成的怪可在另一端创建副本。双方在附近各自刷出同种怪的去重、特殊敌人的归属和多人合并仍不完整 |
| 跨进度、死亡与重载 | 参考保存已死亡、上次伤害基线、重生代次、血月以及区域切换信息。处理读档时抑制错误广播 | 当前有区域清表和部分消失事件。需补死亡跨区重放、读档基线、血月重置和同名不同代对象隔离 |

### 3.2　从生成到回收

1. **找到本机对象。** `enemies.inc` 的 `enemy_set_up`、`enemy_owner` 和 `enemies_frame.inc` 区分占位与活动状态。固定敌人可能暂时只有 1 点生命且没有刚体。给这个值加成或减伤，会先于真正的初始化发生。当前 `enemy_prepare_life` 对该组合延后结算，并保留对端累计伤害。真正的一血敌人、骷髅头和身体另测。
2. **确定控制权。** 参考的固定怪由房主综合距离、锁敌、仇恨、双方忙碌状态和交接结果裁定。交接失败可回退，倒地或死亡过程限制交接。动态怪始终由原生端驱动。Raynex 当前固定怪两端都加载时优先房主，只有本机加载时本机可驱动。完整仇恨交接尚缺。
3. **发送位置。** 主控端采刚体位置、旋转和动作。参考对找不到刚体的蝙蝠、起身中的骷髅等可使用模型矩阵，并以 `MTXPOS` 标注坐标原点。接收时不能再从脚点减一米。当前已为动态蝙蝠和骷髅增加矩阵路径。缺少骨骼、武器与物理体并不等于缺少网络包。
4. **生成副本。** `enemies_frame.inc:370` 的 `spawned_frame` 先核来源和名字，判断距离与条目年龄，避免加载时创建。参考普通副本在 100 米内创建，超过 140 米可回收。访客去重会参考同种、距离、是否已受伤，部分怪另有规则。Raynex 当前创建要求加载、位置、名字对应，位置小于 1 秒且距离小于 100 米。远距回收、剧情期间的完整延迟策略和种类去重待补。
5. **跟随与受击。** 跟随端暂停本地 AI，应用位置和动作。当前保留 1.2 秒击退窗口。普通敌人的共享目标生命按满血减两端相对各自基线的累计伤害计算，最低为 0。累计量避免同一快照重放时重复扣血。生命加成改变时保留已受伤害。新建副本前 1.5 秒暂缓写入对端伤害。多人累计、伤害来源和真实受击反应仍需完整校验。
6. **判断死亡。** 普通怪死亡时应立即停止位置写入和 AI 冻结，交还游戏执行死亡动画。固定怪死亡用 `GONE` 表示持久世界变化。动态怪卸载不写地图死亡旗标。骷髅身体归零仍可能靠头颅重组，不能把倒地当成永久击杀。参考还处理骷髅头、合体、布娃娃和击杀归属。
7. **回收与迟到消息。** `SPAWNED` 仅表示动态来源，`LOADED` 才表示来源仍加载。Raynex 逐只读取条目年龄。明确卸载时回收活副本，缺报时容忍 3 秒，死亡动画保留短时窗口。释放前再次检查对象、处理单元和代次。原生删除失败时保留记录重试，删除成功不再读旧对象。原生游戏提前回收仍存活的副本时，允许冷却后按新鲜快照重建。已死亡且对端仍报告的同编号副本不会立即重建。

### 3.3　把两种故障分开验收

本地访客单端日志观察到两名守卫从 1 点按 250% 放大至 2 点，收到 9 点对端伤害后被写成 0 并发出 `GONE`。另有三只蝙蝠收到 `flags=0x8` 后被转为本机运行，其中一只从 `Die` 转回 `Hover`，随后出现 `Attack`。前者与未初始化生命误算一致，日志没有同时记录这两个守卫的刚体，不能据此证明它们当时一定在休眠。后者直接说明卸载标志被错误处理。单端日志无法确定屏幕上的阴影属于哪一个实例。

**离线对照**　同一 Apple Silicon Mac 上，替换回修复前的适配层，休眠守卫在首次更新就被当作已加载。单独输入蝙蝠卸载标志 `0x8`，旧版输出“由本机运行”并在回收断言处失败。改后这两项通过，同时覆盖删除失败保留引用重试、对象代次复用不误删、骷髅身体倒地不发送永久消失。配套 Mac 测试版引擎 ID 前缀为 `9b065b73`。以下画面验收仍待完成。

| 复测 | 期望 | 已有证据与下一步 |
|---|---|---|
| 同一营地，访客先站远，房主先打一下，再靠近 | 占位阶段保持 1，完成初始化后再扣一次 | 合成对象原生 13、250% 取整为 32，收到 9 点伤害后为 23。真机对齐两端 HashId、刚体、生命、`mine/follow` 和消失旗标 |
| 蝙蝠明确卸载、丢包及过期 | `0x8` 卸载不接管，2999 ms 仍保留，3000 ms 回收。别的敌人更新不能延长寿命 | [合成测试](../../mods/botw_coop/tests/enemy_fixture.inc)覆盖三种情况及代次变化。复测须看到 `回收副本`，同一编号之后不应继续攻击 |
| 死亡后仍有黑影 | 同时录制本体、武器、脚下阴影和锁定目标，记录击杀时刻及 3 秒后状态 | 先比对同编号对象是否还存活、是否还在跟随、是否出现第二个编号。对象已销毁而画面仍有阴影时，再查装备子对象、特效以及阴影绘制。当前尚无该画面证据 |
| 骷髅断头与重组 | 身体倒下可以重组，头被最终消灭才进入终态，不能重复掉落 | 当前只隔离身体归零与普通死亡。头身关联、拾起头颅、重组与布娃娃未完整对齐 |
| 读档、血月、重连和跨区 | 同一死亡不重放奖励，新一代怪不继承旧伤害或删除消息 | 使用独立测试档。核对读取前后的区域、旗标、会话、原生代次和伤害基线。未做双机验证 |

<a id="coop-modules"></a>

## 4　运行时基础与诊断

| 文件 | 参考行为与依赖 | Raynex 对照与验收 |
|---|---|---|
| [`coop_common.h`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/coop_common.h) | 共用世界状态、玩家指针、地址窗、坐标和时间等辅助逻辑 | 适配层有地址窗和玩家检查，需确认加载、读档、切换场景时对“在世界内”的定义一致 |
| [`bootmem`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/bootmem.inc) | 登记游戏临时内存指针，原地重启前统一清空，防止把重新分配的空间当成旧缓冲使用 | 有工作页与临时缓冲。验调用嵌套时内存不互相覆盖，卸载后不再访问 |
| [`player_state`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/player_state.inc) | 将每个远端玩家的替身、动画和附属对象状态隔离 | 主替身使用一组状态。追加玩家需要逐人拆分，离线只清理对应一组 |
| [`reload`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/reload.inc) | 从读档开始覆盖世界拆除、恢复和重新采样，防止恢复中的差量发给队友 | 有部分区域重置。验连续读两次档时不会发送伪丢弃、击杀或进度倒退 |
| [`evcalm`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/evcalm.inc) | 在事件中维持合适的替身表现，限制推挤、重复入镜和错误唤醒 | 有可见性和剧情保护，补对话、共同过场、跳过与恢复动作矩阵 |
| [`commands`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/commands.inc) | 开发命令查询状态、注入测试动作及重置会话 | 可通过日志和合成夹具复核部分行为，开发入口与玩家功能分开计数 |
| [`dev_probes`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/dev_probes.inc) | 观察任务旗标、小钥匙等变化，定位写入路径 | 有若干探针。验收要看到真正的游戏变化和读档结果，不能只凭日志打印 |

## 5　玩家、动作、外观与界面

| 文件 | 参考行为与依赖 | Raynex 对照与验收 |
|---|---|---|
| [`avatar`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/avatar.inc) | 远端角色出生、位置插值、装备替身、隐藏被衣物覆盖的身体部位、切区销毁 | 已有主替身和装备链。连续回收会延时重建，需实测传送后无多余身体或武器 |
| [`multi`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/multi.inc) | 为额外玩家切换独立上下文，逐人跑替身、装束与状态更新 | 名册与 Mac 大小地图支持多编号，模型仍以主替身为主。三人同区应看见另外两人各自换装 |
| [`astree`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/astree.inc) | 采集动画输入、动作名、层和播放状态，远端重放并清理旧输入 | 有采样和应用。验原地连续挥击、移动拉弓、上下层切换与断线重入 |
| [`faces`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/faces.inc) | 表情动作名与传输编号对应 | 有面部动作路径，核同一套表及未知编号回到中性 |
| [`aim`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/aim.inc) | 用骨骼修正瞄准方向，使身体、上下身和装备指向目标 | 有瞄准采集与部分应用，验仰俯角和转身时弓箭方向一致 |
| [`grip`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/grip.inc) | 在动画基础上修正持双手武器时手部与握把的位置 | 已有基础持握与移动时的武器回写。双手握把反向修正、拉弓及收刀分别验，不能据此判定全部姿势对齐 |
| [`footik`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/footik.inc) | 根据地形单独调整替身脚和装备骨骼，离开时释放 | 未确认全链路。验斜坡、台阶、腾空和落地 |
| [`ragdoll`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/ragdoll.inc) | 传递失控倒地时的骨骼姿态，再恢复正常动画 | 缺 SWCR 播放闭环。验爆炸、坠落和起身时无双重骨骼控制 |
| [`eat`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/eat.inc) | 采集菜单里的进食饮水动作，在替身上显示对应动作 | 有 `avatar_eat_tick`。验吃完、取消、关菜单后恢复上一动作 |
| [`horse`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/horse.inc) | 对端骑乘时显示马匹、毛色和骑手座位关系，野马各自独立 | 未确认完整骑乘副本和下马清理。验上下马、换马和远离 |
| [`cyclefx`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/cyclefx.inc) | 跟随摩托车车体和轴向表现相关特效 | 未确认完整路径，验召唤、行驶、下车和消失 |
| [`avatarfx`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/avatarfx.inc) | 依据远端动作和环境放置角色效果，如涉水飞溅 | 有部分动作状态，需核效果创建、跟随点、停止及资源缺失 |
| [`avatarsnd`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/avatarsnd.inc) | 远端脚步、材质和角色状态声音随动作播放 | 未确认完整声音链。验水面、落地、静止和距离衰减 |
| [`voices`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/voices.inc) | 按外观选择角色语音资源和触发动作 | 未确认外观语音库，独立于 SWCS 语音聊天 |
| [`avatarbolt`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/avatarbolt.inc) | 远端穿戴金属装备的雷暴预警和落雷表现 | 待核穿戴、换装、丢弃时预警是否转移或结束 |
| [`champ`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/champ.inc) | 将英杰能力的发动与终止显示在对方身上 | 有 `avatar_champ_frame`，需逐项核发动、冷却、终止与死亡 |
| [`looks`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/looks.inc) | 自选识别色、名字、外观，能染色时使用对应原生染色，不能染色时按材质着色，受击表现优先 | 当前自机原色、队友衣料蓝色。缺原版选色、名牌、原生染色动画及外观分发 |
| [`lookapply`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/lookapply.inc) | 外观资源在启动时装载，应用新外观触发原地重启及联机恢复 | 缺对应入口。验换外观后位置、连接、其他玩家模型都恢复 |
| [`outline`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/outline.inc) | 根据可见性和身体位置提示被遮挡的队友 | 未确认轮廓绘制，验遮挡、出屏、跨区时隐藏 |
| [`party`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/party.inc) | 整理队友生命、体力和状态供队伍界面使用 | VITALS 有收发，缺完整队伍面板与席位回收 |
| [`mapicon`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/mapicon.inc) | 通过游戏地图图标对象维护队友标记和生命周期 | Mac HUD 在小地图和大地图叠加自动队友箭头。原生临时图标的创建、编号和回收未接 |
| [`mapmark`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/mapmark.inc) | 投影、边缘箭头、玩家色、图钉和印章增删、传送提示 | Mac 大小地图已有箭头。缺共享标记、同色图钉保护和[光标命中](#coop-map-teleport) |
| [`ping`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/ping.inc) | 望远镜 ZL 指点位置、署名、更新与撤除 | 有接收、缓存和过期日志，未见主动发送、地图或世界绘制 |
| [`tpbuddy`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/tpbuddy.inc) | 大地图按 A 前往指定玩家，暂停菜单前往最近合适玩家 | **玩家入口均未实现**。调试移动和出口跟随分别见[第 5.2 节](#coop-map-teleport) |
| [`splithud`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/splithud.inc) | 多实例共享 HUD 数据，三人分屏时余下区域显示地图和玩家信息 | 未接相同的分屏合成。多人网络名册只提供部分输入 |
| [`splitaudio`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/splitaudio.inc) | 同机共享扬声器时按距离调整第二实例音量，减少重复音源 | 未确认多实例混音，验同地与分开时的听感 |

<a id="coop-map"></a>

### 5.1　Mac 自动队友箭头

[网络层](../../runtime/src/s2a_coop_net.c)从 `SWCO` 玩家状态更新名册。[minimap.inc](../../mods/botw_coop/minimap.inc) 的 `minimap_tick` 按名册里的玩家号取位置和朝向，跳过自己。双方区域号须相同且非零，远端须在世界内、坐标有效且更新距今不足 3 秒，见[可见性判断](../../runtime/src/s2a_coop_avatar.c)。自动箭头独立于共享图钉和印章的 `MAPMARK 34` 事件与 `SHAREMARKS` 选项。

- **开图和遮挡**　暂停状态为 2 时，`full_map_transform` 从屏幕管理器核对 AppMap 虚表、地图页和平板页的活动状态。背包、对话框、图章编辑、足迹模式或面板无效时隐藏箭头，避免在右下角误画小地图箭头。
- **位置和朝向**　每帧只读 AppMap 的平移、缩放和两轴比例，交给[投影函数](../../runtime/src/s2a_coop_mapview.c)。面板中心为原点，世界 X 向右、Z 向下，平移量已含缩放。大地图朝北，箭头取队友朝向，中心超出横向 ±640 或纵向 ±340 时隐藏。关图后恢复小地图的旋转、近距缩小和贴边。
- **直连实际出图视口**　移动焦点框时底图会平移。旧 HUD 沿用小地图的 `MIN` 等比倍率，在非 16:9 铺满时箭头相对地标漂移。首版 `86565acff` 改按整个 drawable 分轴缩放，仍会把黑边算进地图。Codex 在 `4d5bc1b03` 给 [hud.m](../../mods/botw_coop/hud.m) 增加 `full_map_rect`。大地图的 `drawRect:` 先取补丁画幅，未指定时取源图尺寸，复用直连的 [pf_viewport](../../graphics/nvn/gfx/nvn/nvn_present_fit.h) 在 drawable 内等比居中。固定输出还要计入 `CAMetalLayer` 自身的居中留边。
- **换算和裁剪**　将视口从 Metal 像素换成 AppKit 点坐标，按视口裁剪并平移原点。箭头中心和轮廓随视口宽度 / 1280、高度 / 720 分轴缩放，铺满时沿用双轴倍率。小地图仍走原等比路径。旧宿主若无法提供有效画幅或源尺寸，只能按整个 drawable 估算，无法识别内部黑边。
- **大地图帧同步**　焦点绕行时，游戏回调读到的地图位置可能领先底图数帧。[hud.m](../../mods/botw_coop/hud.m) 用 [直连宿主](../../graphics/nvn/gfx/nvn/nvn_mtl.m) 的 `nvn_be_present_progress` 取得入队序号，在 16 个槽位中按序号保留首次采样。AppKit 主线程取帧时，由新到旧查 `nvn_be_presented_time`，选取最近一次实际显示的快照。未显示或已丢弃的帧不参与选择。接口或已显示快照不可用时，仍绘制最新位置。
- **绘制和清理**　[visuals.h](../../mods/botw_coop/visuals.h) 定义帧数据与蓝色箭头样式。小地图沿用最新帧，关图、可见队友变更或序号回退时废弃大地图历史。最后一人离开可见范围时立即发布空帧，[插件卸载](../../mods/botw_coop/adapter.c)时等帧回调退出后也发空帧隐藏图层。大地图无需已有图章，不创建原生标记，不写地图存档。

[visuals_fixture.inc](../../mods/botw_coop/tests/visuals_fixture.inc)覆盖无图章、缩放、平移、出界、清空与关图恢复。[sites_verify_fixture.c](../../mods/botw_coop/tests/sites_verify_fixture.c)核对屏幕管理器和 AppMap 虚表。[hud_test.m](../../mods/botw_coop/tests/hud_test.m)模拟宿主读数，使用真实 `NSView`、`CAMetalLayer` 和 `drawRect:` 核对离屏位图。11/11 场景通过，覆盖 16:9 和非 16:9 铺满、宽窄窗口留边、补丁画幅、固定输出、Retina、边界裁剪及小地图反例。`8cfcb1082` 仅重命名测试变量，消除扫描误报。

**小地图仍缺距离文字**　参考版在[贴边箭头内侧](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/ui/menu.mm#L3140-L3152)显示到伙伴的水平距离，按米或公里格式化。当前 [`coop_arrow`](../../mods/botw_coop/visuals.h) 只有编号、贴边和近距标志、坐标与角度。[`draw_arrows`](../../mods/botw_coop/hud.m#L47)画箭头，未绘制距离。此项与屏外人物方向提示、望远镜指点距离分别验收。

**动态验证**　[联机完成情况 M9](../旷野之息联机完成情况.md#mac-map-motion) 记录 14062 宿主本机双端复测。修前 16:9 移动中最大单轴误差 81.42 px，修后 16:9、非 16:9 留边、非 16:9 铺满三局各 25 组，分别为 0.71、0.90 和 0.63 px。连续摇杆画圆和独立双机仍待复测，详见[待办 M9](22-SavageWind-Coop未实现与遗漏待办.md#coop-map-focus)。iPhone、Android 和鸿蒙画面待验。

<a id="coop-map-teleport"></a>

### 5.2　大地图选中队友后传送（M4，玩家功能未实现）

**人工复测报告**　2026-12-30，玩家已能在大地图定位队友，无法继续传送到队友附近。本次报告未附设备、包号或局数。下表按固定版本源码核对，未新增游戏实测。自动箭头的定位、[M9 的跟随精度](#coop-map)和按 A 传送分别验收。

| 操作 | SavageWind-Coop 0.7.7 | Raynex 工作区 |
|---|---|---|
| 光标移到队友箭头上 | [读取地图光标](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/mapmark.inc#L178-L197)，在 1280×720 布局坐标中，选[距离小于 20 且不透明度大于 0.3 的最近箭头](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/mapmark.inc#L497-L514)。[原生提示](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/mapmark.inc#L749-L804)显示姓名与“传送”，缺提示控件时由 [HUD](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/ui/menu.mm#L3153) 补画，移开后恢复 | [大地图投影](../../mods/botw_coop/minimap.inc#L123)带玩家号和位置，[HUD 帧](../../mods/botw_coop/visuals.h)只有绘制数据。未找到光标命中、选中对象或传送提示 |
| 按 A 前往指定队友 | [输入汇合处](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/hle/input.c#L1786)调用 [`coop_maptp_buttons`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/mapmark.inc#L254-L276)。首次按下 A 时锁定玩家号，松开前不再把这次按键交给原生地图。请求入队成功后用约 0.2 秒的 B 关图，解除暂停后由游戏线程执行 | 未找到 A 键处理、按玩家号排队、关图和执行链。小地图贴边箭头、图钉、印章和望远镜指点都没有这项作用 |
| 暂停菜单前往最近队友 | [个人开关](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/settings.c#L59)默认开。[房间菜单](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/ui/coop_menu.mm#L1444)提交 `-1`，关菜单后按三维距离选最近的合适队友。地图入口传具体编号 | 未见个人开关或局内“传送到队友”操作。启动设置里的联机开关只控制起局 |
| 到达与恢复控制 | [`tpbuddy_frame`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/tpbuddy.inc#L366-L484)跟踪加载、二次探地、提示和结束。只有发起者移动，队友留在原地 | [`teleport_tick`](../../mods/botw_coop/adapter.c#L430)需环境变量 `S2A_COOP_TP`，`peer` 分支取[单个远端位置](../../runtime/src/s2a_coop_net.c#L1468)并沿世界 X 加 2 米。没有选中玩家号。[出口跟随](../../mods/botw_coop/adapter.c#L5099)由 `GATE_LEAVE` 触发，目标是出口或升降机 |

**参考机制的边界**　以下数字用于设计对照用例。Raynex 尚未实现这些规则。

- [目标选择](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/tpbuddy.inc#L67-L102)会重新取小于 2 秒的在场状态，检查区域和着地动作。当前 Mac 箭头的显示窗口为 3 秒，存在能看见箭头但参考传送不会采用该位置的时段。指定目标失效时不能换成别人。参考版对三维距离 ≤10 米、过场、加载、倒地、骑乘和冷却等情况给出原因，成功后冷却 10 秒。
- [近处与远处](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/tpbuddy.inc#L292-L364)按**水平距离**分支。默认小于 300 米直接尝试落位，复用[复活落点探测](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/gate.inc#L2932)，检查地面和头顶空间，更新坠落高度。未探到地面时有临时落点及后续复查。
- 达到 300 米后，参考版[挑选中转点](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/tpbuddy.inc#L230-L265)。最近可用点离队友小于 1,200 米且比直达少走超过 200 米，才尝试先到神庙出口或塔，再向原目标移动。无合适点时走远距加载。远距直达完成后约 0.7 秒重新取目标、探地并视距离微调。玩家说明的“约一公里”不宜用作唯一分界。
- 同一大世界内的中转与[跨场景](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/tpbuddy.inc#L266-L290)分开。后者需显式开启 `TPSTAGE=1`，仅有特定方向的入口或返程分支。参考版在中转、远距直达和遮罩上分别设有超时。落点复查时若队友已离开，参考代码仍可能返回 `TP_DONE`。验收需查看实际落点、可操作性和对端观察。

**与共享剧情的交互**　参考版将[传送等个人过场](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/story.inc#L201-L220)和[个人教程、神兽终端操作](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/story.inc#L280-L294)排除在共同播放之外。当前 [`story_tick`](../../mods/botw_coop/adapter.c#L6960-L6985)按流程名前缀、回传时间和房规决定发送，[事件桥](../../runtime/src/s2a_coop_w_bridge.c#L84-L125)做去重与编解码，未见同等的个人过场筛选。接入远距中转时须在共享剧情开启和关闭两种情况下验证，发起者旅行时其余玩家能继续操作。这里记录的是代码差异，尚无对端被带走的实测记录。

**验收入口**　见[交互规格](16-界面设置与文案规格.md#coop-map-teleport)与[M4 分步验收](22-SavageWind-Coop未实现与遗漏待办.md#coop-map-teleport)。关闭全部调试传送变量，三人同区时分别选中远处队友和使用菜单前往近处队友。两次都须核对姓名、玩家号、实际落点和恢复操作。参考版使用已有队友位置执行本地传送，不借用 `MAPMARK` 或 `PING` 事件。

## 6　敌人、战斗、友伤与倒地

| 文件 | 参考行为与依赖 | Raynex 对照与验收 |
|---|---|---|
| [`enemies`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/enemies.inc) | 维护身份、活动状态、刚体、所有权、仇恨、锁定和交接失败处理 | 有固定怪和动态怪两条主控路径。补近者接管、锁敌、忙碌让渡、交接中死亡与三人目标 |
| [`enemies_frame`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/enemies_frame.inc) | 每帧结算、动态副本、同种去重、额外怪、击杀与收包补偿 | 见第 3 节。额外怪按常见种类生成并补武器，大型敌人和首领不应倍增。当前生命加成不增加怪物数量 |
| [`lynel`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/lynel.inc) | 竞技场同一位置有四种等级和四个放置编号。按房主进度协调等级，避免两端各自选出不同 HashId | 未确认等级选择与原生替换。验两份进度差异明显的存档 |
| [`enemyweapon`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/enemyweapon.inc) | 同步敌人持有、拾取、换手、脱手以及武器最终静止位置 | 有 47、55 事件缓存。验地面武器和手持武器只有一个可交互实例 |
| [`enemyrag`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/enemyrag.inc) | 运行端采集被击飞、倒地和临死骨骼，跟随端按姿态驱动，再交还本地动画 | 缺 SWCD 完整链路。验击飞方向、尸体落点、恢复或回收，无残留部件 |
| [`enemyloot`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/enemyloot.inc) | 单一世界模式下关联敌人死亡和附近新掉落，让运行端生成结果并处理重复品 | 未接唯一掉落。参考默认各得一份，实验模式两人都开启 `ONEWORLD` 才按唯一份额验收 |
| [`gone`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/gone.inc) | 记录放置敌人或破坏物的消失旗标，处理对象未加载、已加载和重新加载 | 有固定敌人 `GONE` 收发及删除调用。破坏物、血月、读档和重放范围待补 |
| [`elemfoe`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/elemfoe.inc) | 同步敌人身上的元素状态，不再提交第二次攻击 | 需分别验证扣血、冰冻、燃烧、触电的持续和解除 |
| [`beams`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/beams.inc) | 追踪守护者瞄准、光束发射与落点，区分预警和实际命中 | BEAM 有数据处理。验锁定不同玩家、盾反、遮挡与单次伤害 |
| [`arrows`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/arrows.inc) | 区分玩家与敌箭，轨迹、插入、消失和命中事件分开处理 | 已有 ARROW_FLY 和 AREAFX。重点测第三人中继、穿身、落地和过期箭删除 |
| [`elemarrow`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/elemarrow.inc) | 把属性箭转为游戏本身的元素状态，受盾牌、防护和持续时间影响 | 有 `elem_native_start` 和状态轮询，验元素触发不重复计普通伤害 |
| [`shots`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/shots.inc) | 识别敌方投掷物的来源、轨迹和命中，和玩家友伤分开归类 | 有 `pvp_shots_tick`。部分敌弹处理仍位于 PvP 分支，关闭友伤要验敌人仍可伤人 |
| [`pvp`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/pvp.inc) | 近战、箭、炸弹、投掷、风和范围效果按来源、命中、格挡和去重判定，普通友伤不能打到零心 | 有多条战斗路径。验每挥只扣一次、背后与正面盾牌、友伤关闭及最后一点生命。决斗另测 |
| [`downed`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/downed.inc) | 房主选择正常死亡、限时救援或共同命运，倒地、救援、超时和起身须一致 | 有 REVIVE 状态发包，缺完整救援输入、距离校验、复活点和原生恢复 |
| [`bullet`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/bullet.inc) | 附近玩家跟随慢动作，状态结束或离开范围时恢复时间倍率 | 有事件数据，未确认倍率落地。验远方玩家不被拖慢、暂停和断线能恢复 |
| [`liveworld`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/liveworld.inc) | 菜单、地图和轮盘允许继续模拟。受击可关菜单并抑制按键立刻重开，保存加载仍需保护 | 有受击资格检查。需验证持续模拟、原生关菜单、按键释放以及新物品弹窗 |

## 7　物理对象、谜题、场景与环境

| 文件 | 参考行为与依赖 | Raynex 对照与验收 |
|---|---|---|
| [`objects`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/objects.inc) | 共享刚体、抓取、投掷、释放、归属和玩家或坐骑碰撞 | 有 SWCB 和运动跟随。验双方同时抓取、失去控制权、落地休眠与再次移动 |
| [`gyro`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/gyro.inc) | 由正在操作机关的一方发布倾斜，防止通用物体同步覆盖操作 | 有 GYRO 数据路径。需在真实机关验证开始、旋转、退出与交接 |
| [`rails`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/rails.inc) | 让各自从载入时开始循环的平台对齐轨道阶段 | 未确认轨道相位校正。错开进场时间，验站上平台时无瞬移 |
| [`switches`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/switches.inc) | 压力开关随占用变化，击打开关按触发事件更新 | 有 SWITCH 和 SWITCH_HIT 原生路径。验双人压住、一人离开、最后一人离开和连击 |
| [`doors`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/doors.inc) | 村庄房门按伙伴穿过和门的动作状态开合 | 未确认房门动作联动。与神庙入口事件分别测 |
| [`runes`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/runes.inc) | 处理静止器、制冰器等能力作用对象和冰柱创建、破坏、冷却 | 有部分事件和对象状态，缺完整冰柱生灭与结束后恢复 |
| [`magbeam`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/magbeam.inc) | 从远端角色连接磁力效果到正确目标，目标消失时释放 | 缺连接特效闭环。验磁力吸取、切物和松开 |
| [`stasisfx`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/stasisfx.inc) | 同步静止器目标、锁定反馈及蓄力方向箭头 | 未确认原生特效与目标解绑，验冻结结束后只产生一次冲量 |
| [`water`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/water.inc) | 水流、机关、旋转与计时共同决定谜题阶段 | 有 WATERPUZ 数据。验不同时间进场后水位、轮转和出口条件最终一致 |
| [`trees`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/trees.inc) | 记录树木受击、砍倒方向、树干、剩余生命、果实以及后加入时的状态 | TREE、TREE_HIT 有落地调用。TRUNK、TREE_LIVE、FRUIT 和伐木产物待闭环 |
| [`grass`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/grass.inc) | 由伙伴走动和挥砍驱动草地弯曲和割草表现 | 未确认对端草地反馈，验视觉与实际掉落分开 |
| [`grassfire`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/grassfire.inc) | 同步草地起火和变化区域 | 有 GRASSFIRE 事件处理。验扩散、雨灭和重复点燃 |
| [`fire`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/fire.inc) | 营火、火把、可点燃物和蓝火跨端传播，区分点燃与熄灭 | 有 FIRE 收发。验蓝火传递、熄灭、再进入场景和重复事件 |
| [`weather`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/weather.inc) | 对齐天气、临时覆盖、雷击和血月日程，避免普通天气覆盖剧情设置 | 发送时钟缺失，雷击数据未形成完整天气链。验跨天、特殊区域和血月重置 |
| [`swordbolt`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/swordbolt.inc) | 跟踪金属掉落物的雷暴警告与落雷，从持有到掉落切换目标 | DROPBOLT 有缓存，待验装备切换、丢下、拾起和单次打击 |

## 8　世界进度、区域与存档

| 文件 | 参考行为与依赖 | Raynex 对照与验收 |
|---|---|---|
| [`world`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/world.inc) | 以房主时间为基准，筛选可同步旗标、任务阶段、奖励和区域。区分附近与全图共享 | 有部分世界事件，通用进度键尚无完整写回。验同区、跨区、开关切换和奖励只发一次 |
| [`gate`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/gate.inc) | 塔、神庙、升降机、门、传送点、菜单期间暂存的奖励及地图小钥匙 | 有乘梯、出口跟随和关箱路径。缺远距开塔与初始塔集合区分、[延后发奖](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/gate.inc#L646-L683)及[小钥匙计数](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/gate.inc#L369-L406) |
| [`orbcatch`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/orbcatch.inc) | 补齐加入前已完成神庙对应的试练通过证，避免只设完成旗标却失去奖励 | 待补神庙完成记录与奖励对应。重复加入不得多领 |
| [`story`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/story.inc) | 共同播放前对齐起始矩阵，保留个人过场、教程和神兽终端例外 | 有 STORYREQ、STORY、STORY_ACK，缺[个人过场筛选](#coop-map-teleport)。应答仅记录，待验忙碌、距离、区域、跳过和重入 |
| [`memories`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/memories.inc) | 将回忆地点标签、具体流程入口及播放完成状态关联 | 未确认各回忆点的实际触发和完成旗标，验重复到访 |
| [`beast`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/beast.inc) | 神兽内部独立区域，终端、旋转、宝箱、沉睡与加入阶段相关联 | 有部分事件数据。验神兽内远距同步、不在同一神兽时隔离、晚加入恢复 |
| [`beastwp`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/beastwp.inc) | 同步最终战弱点的出现、命中、关闭和眼部阶段 | BEAST_WP 有解析，未确认游戏调用。验同一弱点只结算一次 |
| [`castle`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/castle.inc) | 用神兽完成进度决定城堡相应首领战是否跳过 | 未确认跨进度进入城堡的跳过判定与恢复 |
| [`fairy`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/fairy.inc) | 大妖精与马神解锁关联复活旗标、数量和后续费用阶段 | 待补数量型状态与开启旗标一起更新，验下一处费用正确 |
| [`sword`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/sword.inc) | 大师之剑拔取和授予按玩家独立处理，避免另一人的场景消耗本人的物品 | 验先后拔剑、共享背包开关和读档后都能独立持有 |
| [`korok`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/korok.inc) | 同步发现阶段、附近出现与种子，控制重复发现的奖励 | 有事件数据。需验证谜题完成、实体出现与种子增量不会重复 |
| [`rest`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/rest.inc) | 全员在 15 秒内投票，或仅房主决定。投票通过后可集合到发起人身边，失败返还符合条件的住宿费 | 有 REST 校验，未见休息房规接入、投票、时钟执行、集合和退款 |
| [`hostsave`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/hostsave.inc) | 开启时由房主发起，大家分别保存各自的档并按同一次保存匹配读档，缺匹配档时取本机最新档 | 当前有[本机存档隔离](13-存档隔离设计.md)。尚缺房主存读档时刻、对应槽位与访客实际加载。先用可丢弃测试档 |

## 9　物品、生态与 NPC

| 文件 | 参考行为与依赖 | Raynex 对照与验收 |
|---|---|---|
| [`drops`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/drops.inc) | 关联背包变化、地面实体、拾取、消耗、树木产物与重复品。拾取时通知其他端回收 | 有 DROP 和 DROP_GONE。验同名物品消耗、拾取竞态、背包满、菜单延迟和重复入区 |
| [`weaponbonus`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/weaponbonus.inc) | 跟踪武器附加属性，让丢弃和转移保留对应属性 | 未确认全属性恢复。验同名不同词条、耐久、交换后再拾起 |
| [`sharedinv`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/sharedinv.inc) | 按房规同步材料、箭、装备、成长等。首次对账取较高已有进度或数量，之后处理增减，卢比单独受控 | 有普通物品差量。需补首次对账、装备槽、升级、卢比、满包失败恢复以及反馈去重 |
| [`armorswap`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/armorswap.inc) | 强化已穿护甲时处理旧件仍穿在身上的情况，配对旧件移除与新件获得 | 未确认成对换件，验双方都穿着同款时不会多出一件旧甲 |
| [`dishinv`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/dishinv.inc) | 料理背包提供赠送动作，按同区、10 米内最近伙伴确定收件人，打开窗口后固定目标 | 未见主动赠送入口，验背包和联机菜单两条入口、原目标离开与多人换位 |
| [`dishgive`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/dishgive.inc) | 料理携带属性、玩家和会话标识，接收方检查空间，回结果后处理发送方物品 | `dish_tick` 当前明确拒收。需补双方实际增减、满包拒绝、重发和断线不丢不重 |
| [`npc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/npc.inc) | 对齐城镇 NPC 所处位置与动作，避免对话期间被强拉 | 未确认全链路。验一端对话时另一端接近、离开与恢复行走 |
| [`roadnpc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/roadnpc.inc) | 房主同步道路旅客、驴和随行关系，处理靠近、远离和重建 | 当前敌人副本仅接收 `Enemy_`，道路角色需要独立入口和释放规则 |
| [`critters`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/critters.inc) | 地图放置的小生物被捕获或死亡后通知对方移除 | 有 CRITTER 数据。验捕获、重入与奖励归属 |
| [`fauna`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/fauna.inc) | 默认小型随机动物各端独立。关闭 `FAUNALOCAL` 且启用 `FAUNA`、`WILDLIFE` 时可共享附近生态 | 有 [SWCF 编解码](../../runtime/src/s2a_coop_fauna.c)，未见正式网络收发与实体调用。可选共享与默认行为分开验 |
| [`wildlife`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/wildlife.inc) | 访客轮询附近生态，房主返回名册，捕获须能关联已提供的条目 | 有 WILD_POLL、WILD_ROSTER 相关数据，需验名册更新、旧编号、重复捕获与离区清理 |

<a id="coop-events"></a>

## 10　协议 129 可靠事件索引

按当前代码表逐项比对，参考和 Raynex 的事件编号、名称 **51/51 对应**。识别入口 **51/51**，可定位本机发送调用 **20/51**。编号 14、16、31、32、53 没有对应的事件定义，最大编号 56。快照、挑战包、转发、测试构包、RXD1 消息均不计入这 51 项。

点事件名可查参考定义。发送列链接到适配层直接调用或世界事件桥。接收列的“直达”表示网络层专门分支，其他三类表示对应校验器。“—”表示未定位到生产发送调用。每行最后一列是验收条件，完成度以第 4–9 节为准。即使两列都有代码，也可能只有拒收、记录日志或缓存。例如 36 能回复，但当前固定拒收料理。

| ID | 参考事件 | Raynex 本机发送 | Raynex 接收 | 要看到的结果 |
|---:|---|---|---|---|
| 1 | [`WORLD`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/world.inc#L65) | — | [杂项](../../runtime/src/s2a_coop_misc_events.c#L203) | 世界中的旗标按范围生效，重载不反向覆盖 |
| 2 | [`ITEM`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/world.inc#L66) | — | [杂项](../../runtime/src/s2a_coop_misc_events.c#L204) | 与旗标配对的物品、地图小钥匙或卢比只发一次 |
| 3 | [`GATE_RIDE`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/gate.inc#L5) | [事件桥](../../runtime/src/s2a_coop_w_bridge.c#L176) | [进度](../../runtime/src/s2a_coop_progev.c#L183) | 入口升降机根据集合状态启程 |
| 4 | [`GATE_LEAVE`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/gate.inc#L6) | [事件桥](../../runtime/src/s2a_coop_w_bridge.c#L190) | [进度](../../runtime/src/s2a_coop_progev.c#L184) | 已离开的伙伴不会被重复传送 |
| 5 | [`SWITCH`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/gate.inc#L295) | [事件桥](../../runtime/src/s2a_coop_w_bridge.c#L77) | [进度](../../runtime/src/s2a_coop_progev.c#L185) | 压力板保持与释放正确 |
| 6 | [`SWITCH_HIT`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/gate.inc#L296) | [事件桥](../../runtime/src/s2a_coop_w_bridge.c#L81) | [进度](../../runtime/src/s2a_coop_progev.c#L186) | 击打开关只切换一次 |
| 7 | [`STORY`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/story.inc#L182) | [事件桥](../../runtime/src/s2a_coop_w_bridge.c#L111) | [进度](../../runtime/src/s2a_coop_progev.c#L187) | 可共享剧情实际开始播放 |
| 8 | [`OBJ`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/objects.inc#L565) | — | [物体](../../runtime/src/s2a_coop_obj_events.c#L197) | 释放物体后恢复物理，消失后不重建旧对象 |
| 9 | [`AREAFX`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L608) | [适配层](../../mods/botw_coop/adapter.c#L2785) | [直达](../../runtime/src/s2a_coop_net.c#L889) | 箭、投掷和爆炸按来源造伤，重包不重复扣血 |
| 10 | [`DROP`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L630) | [事件桥](../../runtime/src/s2a_coop_w_bridge.c#L263) | [物体](../../runtime/src/s2a_coop_obj_events.c#L198) | 物品在正确位置出现，属性保留 |
| 11 | [`DROP_GONE`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L631) | [事件桥](../../runtime/src/s2a_coop_w_bridge.c#L280) | [物体](../../runtime/src/s2a_coop_obj_events.c#L199) | 被捡走的地面副本及时回收 |
| 12 | [`BEAST_ROT`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L634) | — | [进度](../../runtime/src/s2a_coop_progev.c#L190) | 神兽机关角度与可行走状态一致 |
| 13 | [`STORY_ACK`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop/story.inc#L372) | [事件桥](../../runtime/src/s2a_coop_w_bridge.c#L141) | [进度](../../runtime/src/s2a_coop_progev.c#L188) | 反馈实际启动结果，失败可辨认 |
| 15 | [`GYRO`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L646) | — | [进度](../../runtime/src/s2a_coop_progev.c#L191) | 操作者退出后恢复正常物理控制 |
| 17 | [`ICE`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L660) | — | [物体](../../runtime/src/s2a_coop_obj_events.c#L200) | 冰柱位置、破坏和数量上限一致 |
| 18 | [`TREE`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L673) | [事件桥](../../runtime/src/s2a_coop_w_bridge.c#L212) | [物体](../../runtime/src/s2a_coop_obj_events.c#L201) | 树倒向一致，破坏不重复 |
| 19 | [`CRITTER`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L749) | — | [杂项](../../runtime/src/s2a_coop_misc_events.c#L205) | 捕捉后对应小生物消失 |
| 20 | [`TRUNK`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L735) | — | [物体](../../runtime/src/s2a_coop_obj_events.c#L202) | 树干落地和再次砍伐结果一致 |
| 21 | [`TREE_HIT`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L682) | [事件桥](../../runtime/src/s2a_coop_w_bridge.c#L227) | [物体](../../runtime/src/s2a_coop_obj_events.c#L203) | 树木生命与受击表现各触发一次 |
| 22 | [`ARROW_FLY`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L719) | [适配层](../../mods/botw_coop/adapter.c#L2576) | [直达](../../runtime/src/s2a_coop_net.c#L994) | 飞行、插入和消失可见，命中另验 9 |
| 23 | [`CHEST_SHUT`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L758) | [事件桥](../../runtime/src/s2a_coop_w_bridge.c#L162) | [进度](../../runtime/src/s2a_coop_progev.c#L192) | 关箱后能按规则再次交互 |
| 24 | [`WILD_POLL`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L766) | — | [杂项](../../runtime/src/s2a_coop_misc_events.c#L206) | 访客按自身附近范围请求生态 |
| 25 | [`WILD_ROSTER`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L767) | — | [杂项](../../runtime/src/s2a_coop_misc_events.c#L207) | 只按当前名册生成和认领 |
| 26 | [`FAUNA_GONE`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L811) | — | [杂项](../../runtime/src/s2a_coop_misc_events.c#L208) | 同一只动物从正确的名册中消失 |
| 27 | [`FIRE`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L824) | [事件桥](../../runtime/src/s2a_coop_w_bridge.c#L247) | [物体](../../runtime/src/s2a_coop_obj_events.c#L204) | 火焰点燃、蓝火和熄灭一致 |
| 28 | [`GRASSFIRE`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L838) | — | [物体](../../runtime/src/s2a_coop_obj_events.c#L205) | 草地蔓延和熄灭不会反复点燃 |
| 29 | [`WATERPUZ`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L846) | — | [进度](../../runtime/src/s2a_coop_progev.c#L193) | 水机关状态和出口条件一致 |
| 30 | [`LIGHTNING`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L1054) | — | [杂项](../../runtime/src/s2a_coop_misc_events.c#L209) | 雷击时刻和目标位置一致 |
| 33 | [`BEAM`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L872) | — | [杂项](../../runtime/src/s2a_coop_misc_events.c#L210) | 瞄准、发射、命中与盾反各只执行一次 |
| 34 | [`MAPMARK`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L1035) | — | [进度](../../runtime/src/s2a_coop_progev.c#L197) | 仅校验手放图钉和印章的增删消息。共享范围、落地和补发待接。[自动队友箭头](#coop-map)走玩家状态与名册 |
| 35 | [`DISH`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L1206) | — | [直达](../../runtime/src/s2a_coop_net.c#L899) | 正确的收件人看到带完整属性的料理 |
| 36 | [`DISH_RESULT`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L1207) | [适配层](../../mods/botw_coop/adapter.c#L5324) | [直达](../../runtime/src/s2a_coop_net.c#L908) | 收下或拒收后双方数量守恒 |
| 37 | [`SHRINE_RIDE`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L1189) | — | [进度](../../runtime/src/s2a_coop_progev.c#L194) | 神庙乘梯先后顺序正确 |
| 38 | [`SHRINE_DOOR`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L1190) | — | [进度](../../runtime/src/s2a_coop_progev.c#L195) | 入口开门后伙伴可实际通过 |
| 39 | [`REVIVE`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L895) | [适配层](../../mods/botw_coop/adapter.c#L5382) | [杂项](../../runtime/src/s2a_coop_misc_events.c#L211) | 倒地、救援、超时和恢复各自一致 |
| 40 | [`SHAREDINV`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L907) | [事件桥](../../runtime/src/s2a_coop_w_bridge.c#L291) | [直达](../../runtime/src/s2a_coop_net.c#L916) | 背包差量只落一次，关闭共享后不写 |
| 41 | [`REST`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L1045) | — | [杂项](../../runtime/src/s2a_coop_misc_events.c#L212) | 全员同意才推进时间，取消保留原时钟 |
| 42 | [`SHAREDINV_DISH`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L1218) | — | [直达](../../runtime/src/s2a_coop_net.c#L928) | 料理属性和数量随规则对齐 |
| 43 | [`KOROK`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L1227) | — | [进度](../../runtime/src/s2a_coop_progev.c#L196) | 克洛格出现与种子奖励不重复 |
| 44 | [`BULLET`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L1240) | — | [杂项](../../runtime/src/s2a_coop_misc_events.c#L213) | 近距慢动作同步，离开后恢复倍率 |
| 45 | [`VITALS`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L1251) | [适配层](../../mods/botw_coop/adapter.c#L5076) | [直达](../../runtime/src/s2a_coop_net.c#L938) | 各玩家心数与体力显示在正确席位 |
| 46 | [`GONE`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L933) | [适配层](../../mods/botw_coop/adapter.c#L4265) | [直达](../../runtime/src/s2a_coop_net.c#L952) | 正确的放置对象消失，不误删同名其他对象 |
| 47 | [`ENEMY_WEAPON`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L942) | — | [直达](../../runtime/src/s2a_coop_net.c#L964) | 敌人手里武器和槽位一致 |
| 48 | [`HOSTSAVE`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L981) | — | [杂项](../../runtime/src/s2a_coop_misc_events.c#L214) | 每名玩家读回同一时刻自己的存档 |
| 49 | [`DROPBOLT`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L992) | — | [杂项](../../runtime/src/s2a_coop_misc_events.c#L215) | 地面武器落雷警告与打击一致 |
| 50 | [`PING`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L1014) | — | [进度](../../runtime/src/s2a_coop_progev.c#L198) | 指点的署名、位置、撤销和超时正确 |
| 51 | [`STORYREQ`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L1005) | [事件桥](../../runtime/src/s2a_coop_w_bridge.c#L125) | [进度](../../runtime/src/s2a_coop_progev.c#L189) | 播放前对齐剧情起始矩阵与朝向 |
| 52 | [`TREE_LIVE`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L693) | — | [物体](../../runtime/src/s2a_coop_obj_events.c#L206) | 晚加入仍能看到受损或已砍的树 |
| 54 | [`FRUIT`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L704) | — | [物体](../../runtime/src/s2a_coop_obj_events.c#L207) | 果实离树和拾取只结算一次 |
| 55 | [`ENEMY_WEAPON_REST`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L955) | — | [直达](../../runtime/src/s2a_coop_net.c#L973) | 敌人武器落地、静止或被重新持有 |
| 56 | [`BEAST_WP`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_net.h#L967) | — | [进度](../../runtime/src/s2a_coop_progev.c#L199) | 最终战弱点开闭和命中阶段一致 |

<a id="coop-event-gaps"></a>

### 10.1　从接收识别追到游戏结果

按上表 51 行复核。[网络层](../../runtime/src/s2a_coop_net.c#L889)有 10 种专门分支，另外 41 种经过进度、物体、杂项三个校验器。发送端从 [`adapter.c`](../../mods/botw_coop/adapter.c) 追到 6 种直接调用（含数字 9）和 14 种[事件桥](../../runtime/src/s2a_coop_w_bridge.c)调用。再查[适配层消费](../../mods/botw_coop/adapter.c#L3449)和[事件应用](../../runtime/src/s2a_coop_events_apply.c#L45)。下表每个编号只出现一次，按能到达的代码位置分类。

| 本机发送 | 接收后能追到哪里 | 数量 | 事件编号 |
|---|---|---:|---|
| 有 | 游戏对象、受击、剧情、背包或视觉效果有调用，范围与结果仍待验 | 16 | 3、4、5、6、7、9、10、11、18、21、22、23、27、40、46、51 |
| 有 | 剧情应答只记日志，赠送结果固定拒收，倒地只有通告与状态，生命体力只有缓存 | 4 | 13、36、39、45 |
| 未找到 | 有日志、缓存、状态模型或拒收回复，未见对应的完整游戏结果 | 17 | 8、17、19、20、26、30、33、35、37、38、42、43、47、49、50、54、55 |
| 未找到 | 校验入队后，在适配层与事件应用函数未见该类型的处理分支 | 14 | 1、2、12、15、24、25、28、29、34、41、44、48、52、56 |

**如何复核缺口**　例如 `MAPMARK 34` 能通过进度事件校验，但不会在游戏里放置标记。`PING 50` 到达 [`g_pings`](../../mods/botw_coop/adapter.c#L3555) 后能过期和打印距离，缺主动发送与绘制。`DISH 35` 有 [`dish_tick`](../../mods/botw_coop/adapter.c#L5298) 回 36，`accepted` 固定为 0。[进度键读取](../../mods/botw_coop/adapter.c#L3437)只统计数量，不能证明旗标已写回。传输确认、游戏执行、玩家看到结果须逐项记录。31 种未找到本机发送调用的事件见[待办分组](22-SavageWind-Coop未实现与遗漏待办.md#coop-event-plan)。

<a id="coop-check"></a>

## 11　实施次序和验收清单

以一组**独立测试档**为起点，双方记录版本、引擎 ID、房主与访客身份、地图区域、房规和时间。保留录屏时间点及必要的脱敏日志。每次只改一项条件，换主客身份再跑。跨版本兼容和两台 Raynex 分开记账，不上传存档、游戏资源、房间码或原始抓包。

| 批次 | 先解决的依赖 | 正向场景 | 对照场景与失败信号 |
|---|---|---|---|
| M4　队友传送 | 大地图光标、带玩家号的请求、游戏线程落位 | 指定远处队友与菜单最近队友分别成功，落地后能移动 | 移开光标、按住 A、切区、换人和加载超时，原生操作保留，旧请求不生效 |
| 1　敌人的一生 | 稳定编号、活动判定、唯一主控与回收 | 同一营地轮流攻击，半途加入，夜间蝙蝠与骷髅，死亡后拍摄 3 秒以上 | 一端暂不加载、丢包、离线再回。不能出现双 AI、早死、副本复活、重复装备和残影 |
| 2　主控与战利品 | 交接、击杀归属、掉落物和背包关联 | 玩家换位拉仇恨，击飞后落地，先后拾取 | 默认各得与双人单一世界分测。满包、丢弃和同时拾取不得复制或吞物 |
| 3　多人表示 | 所有状态按玩家号与会话隔离，补来源转发 | 三人分别换装、上马、拉弓、指点，访客之间互见 | 一人离开后复用其编号。不能继承旧模型、旧颜色、箭或赠送请求 |
| 4　房规与存档 | 权限、首次基线、差量去重和重载保护 | 逐一打开进度、物品、卢比、剧情、统一存档 | 同世界但关闭背包，令对端消耗物品。另一端物品必须不变，关闭统一存档后恢复本机操作 |
| 5　区域与任务 | 物理所有权、升降机、门、任务奖励和区域切换 | 一起解谜、进出神庙、完成神兽、领取奖励 | 一人晚到、传送、跳过或读档。不能卡门、重复发奖或把另一区域的事件套过来 |
| 6　表现与平台 | 骨骼、资源、天气、声音、语音、输入与窗口生命周期 | 多人动作和效果，地图开合，分屏或其他目标设备独立测试 | 缺少可选资源、关闭语音、切设备。检查临时效果消失和连接恢复 |

### 开关查询

[参考开关注册表](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def)和[读取逻辑](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switch.h)使用统一环境变量前缀 `SAVAGEWIND_COOP_`。该提交有 **765** 个名称，默认开启 601 项，默认关闭 25 项，数值或文本 139 项。数值范围、默认值和依赖以具体读取处为准。注册表还含探针、平台和测试开关，不能将总数当成功能数。Raynex 没有自动继承这些环境变量。

<details>
<summary>按参考源码分组查全部 765 个开关，点击组名定位注册表</summary>

每行顺序为文件、默认开、默认关、数值或文本。名称省略统一前缀，长行可用编辑器搜索。分组采用参考表的首次读取位置，同一文件的补充组保留原顺序。

| 参考组 | 默认开 | 默认关 | 值 |
|---|---|---|---|
| [`coop.c`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L8) | `SPAWNBACKOFF` `SPAWNHOLD` `TOWERHOLD` `RELOADHOLD` `SPAWNGAP` `PUPGAP` | — | `NAME` |
| [`coop/aim.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L17) | — | `BMODREUSE` | `BMODREUSE_MS` `AIM` |
| [`coop/arrows.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L22) | `ARROWS` `ARROWFLY` `FOE_ARROWS` `MULTIHITS` `ARROWSTUCK` | — | `ARROWTRACE` |
| [`coop/astree.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L30) | `NGSEQ` `CLIMBTOP` `ASRESTART` `NGBOW` `PAUSE_PAD` `SLATEPOSE` `FACEHOLD` `PAUSE_IDLE` `NORESUME` `IDLESYNC` `DRAWSNAP` `GUARDSYNC` `ENDGUARD` `PHASELOCK` `PHASEGATE` `CLIPMATCH` `ARMWAITT` `ASMAP` `UPPER11` `HOLDUPPER` `HORSEAIM` `EQUIPNG` `EQUIPON` `EQUIPLATE` `EQUIPIDLE` `STANCEOFF` `STANCENS` `EQUIPHOLD` `EQUIPCUT` `NODEPOS_AVATAR` `OFFHOLD` `EQUIPVARIANT` `RETURNFACE` `NOSHIELD` `EQUIPCARRY` `DRAWSTOP` | `SWIMDASHMAP` | `EQUIPTRACE` `THROWTRACE` `POSETRACE` `ASTREE` `PAUSE_PAD_AS` `TARGETDIAG` |
| [`coop/avatar.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L75) | `REVIVE` `ANIMATIONS` `FACE` `HURT_FLASH` `CHESTEVENT` `BACKSPINE` `HOLDARM` `HANDHOLD` `HOLDGRIP` `HAIRBINDREQ` `PUTHOLD` `PUPDEL` `DEFAULT_NOTINT` `AVLEAD` `AVAIMPOS` `AVATARFX` `SOUNDS` `CHESTHURT` `CHESTKICK` `LOOKGLIDER` `HELDSTATE` `LONGBACK` `HOLDWIDE` `HELDITEMS` `GLIDER_EARLY` `SLATESWAY` `PADSTOW` `ARROWSHOW` `GLIDERTRAIL` `GLIDERTAILKEY` `GLIDERWAIT` `SWORD` `WBKEY` `WBINDLEFT` `REALDYE` `PUPPETDYE` `DYEPART` `DYE0_KEEP` `HAIRTEX` `BOWPOSE` `CHEMFX` `SLATEPOD` `SNAPHIDE` `QUIVER` `QUIVERPOD` `NOCK` `HAIR` `DEFAULT_UPPER` `DEFAULT_LOWER` `HEADFIX` `ARMOR` `EARS` `POUCH` | `ARMORBOSS` `LOOK_LOG` `AIMDIAG` `ARMDIAG` `PODDIAG` `XPROBE` `HAIRBINDCALL` `GLIDEFX` `BOLTWARN` `BOLTFX_SHOW` | `CLIMBTRACE` `GEARLAG` `BOLTFX_REFIRE` `NEARLOG` `SLATETRACE` `QUIVERTRACE` `HAIRBIND` `WBIND` `HEADCMP_CLOTH` `HEADCMP_CLOTHREF` `HEADFIXLEAD` `LOWERCMP` `HEADCMP` `HEADPATH` `HEADCMP_BONE` |
| [`coop/avatarbolt.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L155) | `AVATARBOLT` | — | `BOLTWATCH` |
| [`coop/avatarfx.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L159) | `RIPPLE_MTX` `TRAILBIND` `FXFADE` `SPEARWIN` `WADESPLASH` `FXPROPS` `CHARGEFX` `RIPPLE` `WADE` `RIPPLE_WATER` `RIPPLE_APPLY` `WEAPONFX` `SPLASH` `SPLASHVS` `SPLASHPOS` | — | `RIPPLE_REFIRE` `RIPPLE_DY` |
| [`coop/avatarsnd.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L178) | `SHOCKSTOP` `SHOCKSND` `AVSTEPS` `SNDENUM` `STEPS` `SWINGSND` `GEARSND` `ACTSND` `MAGNESND` `EATSND` `STATUSFX` | `SNDWATCH` `FROZENFX` | `GLIDELOOP` |
| [`coop/beams.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L194) | `BEAMS` `BEAMLASER` `BEAMSOUND` `BEAMSCOUT` `BEAMODDSTOP` `BEAMQUIET` `TURRETFREEZE` | — | — |
| [`coop/beast.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L203) | `BEAST` `BEASTROT` `PLATEAUKING` `SHRINECOUNT` `BEASTCATCHUP` | — | — |
| [`coop/beastwp.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L210) | `BEASTWP` | — | — |
| [`coop/bullet.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L213) | `BULLETTIME` | — | `BTTRACE` `BTSLOT` |
| [`coop/castle.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L218) | `CASTLE` `BLIGHTSKIP` | — | — |
| [`coop/champ.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L222) | `CHAMP` | — | — |
| [`coop/commands.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L225) | `RESETCLEAN` | — | — |
| [`coop/critters.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L228) | `CRITTERS` | — | — |
| [`coop/cyclefx.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L231) | — | — | `CYCLEFX` |
| [`coop/dishgive.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L234) | `DISHGIVE` | — | — |
| [`coop/dishinv.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L237) | `DISHINV` | — | — |
| [`coop/doors.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L240) | `DOORS` | — | — |
| [`coop/downed.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L243) | `DOWNED` `DOWNED_ANIM` `DOWNED_GROUND` `DOWNED_STOP` `REVIVE_COMBAT` | — | — |
| [`coop/drops.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L250) | `DROPS` `FARDROP` `SMOOTH_THROW` `THROWPOSE` `THROWREPLAY` `COOKNODROP` `MENUDROP` `DROPVEL` `THROWFIX` `THROWARC` `DROPEARLY` `DROPRACE` `TREEDROP` | — | `DROPGONE_DELAY_MS` `THROWPATH` |
| [`coop/eat.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L267) | `EAT` | — | — |
| [`coop/elemarrow.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L270) | `ELEMARROW` `FOE_ELEM` | — | — |
| [`coop/elemfoe.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L274) | `ICELOOK` `ELEMHOLD` `ELEMFOE` | — | — |
| [`coop/enemies.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L279) | `SPAWNED` `ENEMY_ANIM` `ENEMY_WARM` `NOTICE` `ERAGUPHOLD` `GETUPFIX` `DOWNCOPYLATE` `FLINCH` `AGGRO_KICK` `ENEMY_WAKE` `ENEMY_TARGET` `HANDOFF` `FARDEATH` `LOADHOLD` `LOADKILLS` `SAVELOADHP` `STALHEAD` `STALNIGHT` `CHUCHU` `CHUCHUDEAD` `STALSYNC2` `YIGASYNC` `HITFX` `STALPAD` `STALCARRY` `STALAPART` `STALHEADKILL` `STALPAIRLINK` `STALPAIRDEAD` `LYNELTWIN` `STALWAKE` `DEADSAVE` `KEESEPOS` `HPGAUGE` `YIGAREPLACE` `STALRISE` `STALWAIT` `STALUNITE` `STALWAKE2` `SWAPHOLD` `SKULLGLIDE` `STALSKULL` `BODYSLOT` `DEATHTHROW` `STALCLIMB` `DOWNEASE` `HITREACT` `KNOCKHOLD` `FACEPRE` `FACEDIR` `FACEAXES` `FACECHECK` `STALKNOCK` `HITKIND` `HPSETUP` `BATTLE_HOLD` `WAKE_FRESH` `WAKE_KICK` `TARGET_CALM` `STALEWAKE` `STUCKWAKE` `THREAT` `MULTITARGET` `SWITCHHOLD` `ARMORAIM` `LOSTAIM` `LYNELAIM` `GUARDIANPICK` `FETCHAIM` `ALERTSWAP` `CAMPMATES` `LOOKOUT` `HANDFAIL` `GUARDLOCK` `ENEMYEVENT` `BOSSHOLD` `HOLDFOLLOW` `FIGHTSWAP` `LOSTSWAP` `DORMANTHAND` `DEADKEEP` `ANIMALS` `SPAWNDEDUP` `SPAWNANIMALS` `RTIDSEED` `MTXPOS` `STASISFOLLOW` `STASISFOE` `STASIS` `ENEMYLOOK` `MULTILOOK` | `LOOKTRACE` `LOOKDIAG` `FACESCAN` `GPICKLOG` `TGTTRACE` `AGGRO` | `GUARDIANAIM` `OCTO_AIM` `YIGAREPLACE_TRACE` `YIGAREPLACE_BREAK` `PORT` `PEER` `THAW_MASK` `BODYTRACE` `ENEMYHP` |
| [`coop/enemies_frame.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L387) | `STALDEADWAIT` `EXTRANEARGUEST` `EXTRAWEAPON` `KEESEHOST` `ANIMALNEAR` `STALHEADFALL` `STALSKULLHIT` `STALRESET` `STALNOXEYE` `STALFATE` `FIREONCE` `COPYBUMP` `DOWNLIFE` `KILLPASS` `DORMANT` `DORMANTKILL` `STALBODY` `STALSKULLDIE` `STALAPARTRETRY` `DOWNCOPY` `DOWNBOTH` `STALPILEHIT` `STALHIT` `CARRYOWN` `DIEWAKE` `DEAFAI` `TAKEOVERTGT` `FIGHTFIRST` `WILDLIFE` | `HITKIND_ANY` | `EXTRAENEMIES` `YIGADEDUP` |
| [`coop/enemyloot.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L421) | — | `ONEWORLD` | — |
| [`coop/enemyrag.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L424) | `ENEMYRAG` `ERAGDIE` `ERAGDOWN` `ERAGFREEZE` `ERAGDRIVE` `ERAGINTERP` | — | `ERAG_FRAMES` `ERAG_LOG` |
| [`coop/enemyweapon.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L434) | `WEAPONSYNC` `WEAPONTAKE` `EWREADY` `EWLOOSE` | — | `EWREARM` |
| [`coop/evcalm.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L441) | `DEMOCALM` `EVANIM` `JUMPWAKE` | — | `EVANIM_BITS` |
| [`coop/fauna.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L447) | `FAUNALOCAL` `FAUNASMOOTH` `FAUNA` | — | `FAUNA_GATE` |
| [`coop/fire.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L453) | `FIRE` `FIRELANTERN` `FIRETORCH` `TORCHLIGHT` `FLAMEKIND` | — | — |
| [`coop/footik.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L460) | `FOOTIK` | — | `FOOTIK_LOG` |
| [`coop/gate.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L464) | `GATE` `RELOADSYNC` `KOROK` `SHRINEDOOR` `TOWERSOLO` `FOUNDRUPEES` `SMALLKEY` `PICKUP_TOAST` `SESSIONKILLS` `OWNPLAYEDITEMS` `PEERKILL` `KOROKRADIUS` `ORBNAME` `KOROKCOUNT` `ORBOWN` `FULLDROP` `CHESTMINE` `CHESTOWNFLAG` `GAINBUF` `GAINDEDUP` `FASTPICKUP` `DOORSTART` `DOORSCENE` `RIDETOGETHER` `OWNPLAYED` `QUESTTAKE` `TOWERTERM` `QUESTBUSY` `SAFE_RESPAWN` `MENUSHARE` `CHESTOPEN` `CHESTLIDNEAR` `CHESTPAUSE` `CHESTWALKUP` `CHESTFAR` `CHESTBOTH` `ORBWAIT` `CHESTEARLY` `CHESTALL` `CHESTITEMEARLY` `CHESTSHUT` `SHRINEFLAGS` | — | `GETDEMO` |
| [`coop/gone.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L509) | `GONE` | — | — |
| [`coop/grass.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L512) | `GRASS` `GRASSSPEAR` `GRASSRUSTLE` `GRASSBLUNT` | — | `GRASSBEND` `GRASSBEND_R` `SPINCUT` |
| [`coop/grassfire.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L521) | `GRASSFIRE` | — | — |
| [`coop/grip.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L524) | `HOLDWRIST` `GRIPSNAP` | — | — |
| [`coop/gyro.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L528) | `GYRO` `MULTIGYRO` | — | — |
| [`coop/horse.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L532) | `HORSERIDER` `HORSEMINE` `HORSE` `MOUNTS` `SEAL` `SIDON` `CYCLE` `MOUNTWILD` `REINS` | — | `HORSECOAT` `HORSEOWN` |
| [`coop/hostsave.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L545) | `HSLOADBLOCK` `SAVEGUARD` `SAVEREC` `HSDEATH` | — | `HOSTSAVE` |
| [`coop/korok.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L552) | `KOROKAPPEAR` `KOROKSTAND` `KOROKDIRECT` `KOROKLATER` `KOROKFAR` `KOROKOWN` | — | `KOROKHIDE` |
| [`coop/liveworld.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L561) | `LWITEM` `LWCHEST` `LWREOPEN` `LWRECLOSE` `LWMENULINK` `WHEELTALL` `WHEELFLICK` `HITLOCK` `LWHIT` `LWHITCLOSE` | — | `LWBG` `LWPAUSELOG` `LWDBG` `LIVEWORLD` `LWBGWHEEL` |
| [`coop/lookapply.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L578) | — | — | `LOOKAPPLY_CONTINUE` |
| [`coop/looks.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L581) | `TINT` `NAMETAGS` `REVIVE_UI` `TAGOCCLUDE` `TINTFIX2` `FARARROW` `TAGCAM` `FIGTINT` `DYE_NOSTAIN` `ARROWONSCREEN` | — | `OWNTINT` `TINT_ALPHA` |
| [`coop/lynel.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L595) | `LYNELARENA` | — | — |
| [`coop/magbeam.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L598) | `MAGBEAM` | — | `MAGBEAM_LOG` |
| [`coop/mapicon.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L602) | `MULTISTARS` `MAPCLEAN` `MAPSWEEP` `MAPICON` | — | — |
| [`coop/mapmark.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L608) | `MAPHIDE` `MAPTRUE` `MAPNEAR` `PINKEEP` `MAPARROW` `MAPSTAR` `MAPEDGE` `MAPFIX2` `MAPTP` `SHAREMARKS` | — | `MAPDBG` |
| [`coop/memories.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L621) | `MEMORIES` `MEMORYTAG` | — | — |
| [`coop/multi.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L625) | `MULTIBODY` `MULTIFAR` `MULTI` | — | `MAX_AVATARS` |
| [`coop/npc.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L631) | `NPCBOTH` `NPCFAR` `NPCEVENT` `NPCPAUSE` `NPC` | `NPCLOG` | — |
| [`coop/objects.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L639) | `OBJECTS` `HINGE` `CARRY` `BREAK` `BREAK_LOOT` `FARBREAK` `FARBREAK_HIT` `COLLIDE` `ICECHEST` `HOSTAUTH` `SHRINE_CALM` `CHAINED` `CRATEFIX` `SEESAWLOCAL` `MAGKEEP` `SOCKSEAT` `RAFTGUST` `RAFTCALM` `BREAKFAR` `BREAKFX` `RAFTRIDER` `RIVERFLOAT` `BOTHNEAR` `CHESTOBJ` `MINECART` `CRATES` `JUMPSOFT` `BODYLIFT` `HORSECOLLIDE` | — | `RAFTGUST_V` |
| [`coop/outline.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L671) | `OUTLINE` | — | `OUTLINE_OWNCOVER` |
| [`coop/party.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L675) | `PARTYHUD` | — | — |
| [`coop/ping.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L678) | `PING` `PINGSTAMP` | — | `PING_SECS` |
| [`coop/pvp.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L683) | `PVP` `FOE_MELEE` `GUARDFX` `AREAFX` `HITSPARK` `BOMBPUTAWAY` `BOMBSYNC` `BOMBSND` `BOOM` | `FOE_MELEE_TRACE` | `HITSND` `WINDPUSH` `WINDEXTRA` |
| [`coop/ragdoll.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L698) | `HAIRNECK` | — | `RAGDOLL` `HAIRNECKLEAD` |
| [`coop/rails.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L703) | `RAILSYNC` | — | `RAILSYNC_V` |
| [`coop/reload.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L707) | `RELOADGUARD` | — | — |
| [`coop/rest.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L710) | `REST` `RESTTP` `RESTCALL` `RESTFIX` | — | — |
| [`coop/roadnpc.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L716) | `ROADTALK` `ROADNEAR` `ROADAS` `ROADRIDER` `ROADNPC` `ROADFRESH` `ROADADOPT` `ROADSHARE` `ROADHOLD` `ROADSEAM` | `ROADLOG` | — |
| [`coop/runes.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L729) | `CRYONIS` `STASISCD` `ICECOPY` `ICEGRACE` `ICEOWN` `ICESAFE` `ICEKEEP` | — | `STASISFX_ON` `STASISFX_OFF` `ICECOPY_AI_MS` `STASISFX` |
| [`coop/weaponbonus.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L742) | `WEAPONBONUS` `WEAPONLIFE` | — | — |
| [`coop/armorswap.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L745) | `ARMORSWAP` | — | — |
| [`coop/sharedinv.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L747) | `SHAREINV_LIVEPAUSE` `SHARERUPEES` `SHAREDISH` `RUPEEFIX` `RUPEESAVE` `STAMSAVE` `POUCHSHARE` `SHARELOC` `RUNEUP` `FARTRAVEL` `BEASTTRAVEL` `SINVRELOAD` `PROGRELOAD` `ORBCATCH` `STATUEORBS` `SHAREPROG` `SHAREINV` `SINVTWIN` `ARMORTWIN` | — | — |
| [`coop/shots.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L768) | `FOE_SHOTS` `MULTISHOTS` `SHOTVIEW` | — | `SHOTVIEW_HOLD` |
| [`coop/splitaudio.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L774) | — | — | `SPLIT_JOINED` |
| [`coop/splithud.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L777) | `SPLITMAP` `MAPFOG` | — | — |
| [`coop/stasisfx.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L781) | `STASISPRESS` | — | `STASISFX_LOG` |
| [`coop/story.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L785) | `STORY` `STORYWAIT` `YIGAOWN` `STATUEOWN` `STORYOWN2` `MONK` `KINGTALK` `GUIDEOWN` `CAMPSCENE` `STORYGIVEUP` `STORYSPOT` | — | — |
| [`coop/switches.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L798) | `SWITCH` `PINSPIN` | — | — |
| [`coop/swordbolt.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L802) | `SWORDBOLT` | — | `CHMWATCH` |
| [`coop/tpbuddy.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L806) | `TPBUDDY` `TPCOVER` `TPWARP` | — | `TPBUDDY_NEAR` `TPSTAGE` |
| [`coop/trees.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L813) | `TRUNKFOLLOWBREAK` `TRUNKCLAIM` `TREELINK` `TREES` `TREEHITS` `TREEWAKE` `TREELIVE` `TREEZONE` `TZSTUMPKEEP` `TRUNKS` `TRUNKWOOD` `TREEREMOVE` `TREESTUMP` `FRUITFALL` `FRUITONE` `FRUITZONE` | — | `TREELINK_BREAK` |
| [`coop/voices.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L832) | `LOOKVOICE` `LVPAUSE` `LINKVOICE` `FACEVOICE` | — | `LOOKVOICESPLIT` |
| [`coop/water.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L839) | `MULTIWORLD` `WATERPUZ` | — | — |
| [`coop/weather.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L843) | `GUESTBOLT` `LIGHTNING` `WEATHERHOLD` `TIMEHOLD` `WEATHER` `WEATHERBLEND` `BLOODMOON` | — | `WETLOG` |
| [`coop/wildlife.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L853) | `CATCHONE` | — | — |
| [`coop/world.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L856) | `TIME` `SHARE` `QUESTS` `RUNESHARE` `FARQUEST` | — | `TIMEDRIFT` `SHARE_RADIUS` `MODQUESTS` |
| [`coop_net.c`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L866) | `ENEMYPICK` `FARSHARE` `RELAYRATE` `MENU` `ASFLUSH` | — | `MTU` `LOG` `SIM` `CODE` `GUESTCODE` `SPLITJOIN` `BIND` `OPEN` `REJOIN` |
| [`coop_split.cpp`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L882) | `SPLITCACHE` `SPLITBANNER` `SPLITEMBED` `SPLIT4` `SPLITSETTINGS` | — | `SPLIT_BANNER` `SPLIT_CHILD` `SPLIT_CONTROL` `SPLIT_PORT` `SPLIT_SLOT` `SPLIT_PARENT` `SPLITAUDIOLIVE` `SPLITAUDIO` |
| [`coop_split_linux.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L897) | `MACSPLIT` `SPLITBOOT` `LINUXSPLIT` | — | — |
| [`coop_steam.c`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L902) | — | — | `STEAM` |
| [`coop_steam_proc.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L905) | `STEAMPROC` | — | — |
| [`coop_upnp.cpp`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L908) | `LINUX_UPNP` `UPNP` `LINUX_LAN` | — | `UPNP_DRYRUN` |
| [`coop_voice.c`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L914) | — | — | `VOICE_AGC` `VOICE` |
| [`hle/input.c`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L918) | — | — | `PADMAP` `PADVIRT` |
| [`mods.c`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L922) | — | — | `MODSTAB` |
| [`nvn/hud_scale.h`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L925) | — | — | `HUDELEM` |
| [`nvn/vulkan/exec.c`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L928) | `OUTLINE_GPU` | — | `OUTLINE_DEBUG` `OUTLINE_TOL` |
| [`paths.c`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L933) | — | — | `UPSCALERS` |
| [`services/fs.c`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L936) | — | — | `LOOK` `ANIMLOOK` |
| [`split_player.h`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L940) | — | — | `SPLITAUDIO34` `SPLITNAMES` |
| [`ui/coop_banner.mm`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L944) | — | — | `SPLITPANEL` `MAPLABELSTACK` |
| [`ui/coop_mac.mm`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L948) | — | — | `MACFULL` `NOTCH` |
| [`ui/coop_menu.mm`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L952) | — | — | `LOOKAPPLY` `COPYCODE` `SAVES` `LEAVEKEEP` `MENUSTOP` `SPLITMENU` |
| [`ui/launcher.mm`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L960) | — | — | `SWMMPLUS_UI` `SWMM_YML` |
| [`ui/menu.mm`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L964) | `MINIFOLLOW` | — | — |
| [`coop/beast.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L966) | `BEASTASLEEP` | — | — |
| [`coop/fairy.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L968) | `FAIRYSHARE` | — | — |
| [`coop/gate.inc, sword.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L970) | `SWORDOWN` | — | — |
| [`coop/sharedinv.inc`](https://github.com/Jaumjvrs/SavageWind-Coop/blob/7f05b79b961f969de8baf21cb751ddd09622430c/runtime/coop_switches.def#L972) | `HESTUPRICE` | — | — |

</details>
