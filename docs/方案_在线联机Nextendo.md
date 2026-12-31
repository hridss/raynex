# 方案：在线联机（Nextendo）

> 状态：PR 1（核心 + HLE 接线）待评审；PR 2（安卓启动器 UI）已实现，基于 PR 1 的分支。
> 当前基线 9b5ba3c18 的实现与多端验收缺口见 [Nextendo 实现审核与多端验收报告](Nextendo在线联机审核报告.md)；本方案保留原始范围和设计依据。
> 集成依据：Nextendo 开发者文档 `https://wiki.nextendo.network/developers` 与 `/integration`。
> 许可证边界：只按公开文档实现，不复制 Nextendo 源码（PolyForm Shield 1.0.0，见 `compat/nextendo/README.md`）。

## 1. 目标与非目标

**目标**：让 Switch 游戏的**在线对战**能连上 Nextendo Network（账号登录、NEX 登录、匹配、好友、在线状态）。

**非目标（本线不做）**：
- 不实现 / 运营 NEX 服务端（不重写 nextendo-nex）。
- 不做 NPLN 签名补丁、BCAT、云存档、News（后续线，见 §7）。
- 不改本地无线联机（`docs/公网LDN中继.md` 是另一条线）。

## 2. 架构

```
启动器（Mac / Windows / 安卓 / iOS / 鸿蒙）
  │  S2A_Nextendo* 导出（状态 / 登录 / 退出 / 账号）
  ▼
services/S2A.Services/Online
  ├─ NextendoConfig        配置 nextendo.json（0600）+ 环境变量覆盖
  ├─ NextendoSession       OAuth 2.0 PKCE、refresh、nx2、心跳
  ├─ NextendoIdToken       BAAS id_token（RS256，nnex 声明）
  ├─ NextendoDns           内置重定向规则 + 服务器地址解析
  ├─ NextendoCertificates  被重定向主机的根证书校验
  └─ NextendoHooks         往 HLE 的 S2AHooks 登记
        │
        ▼
compat/tree（补丁 20261208-1907-nextendo-online.patch）
  ├─ sfdnsres  DnsMitmResolver / IResolver   解析顺序 + 反向 SNI 表
  ├─ ssl       SslManagedSocketConnection    SNI / ALPN / 证书回调
  ├─ acc       ManagerServer                 id_token、账号 id、可用性
  └─ nsd       FqdnResolver                  环境标识 lp1
```

### 数据流

1. **登录（启动器）**：`S2A_NextendoSignInStart` → PKCE（S256）+ `state` → 系统浏览器打开 `https://nextendo.network/api/oauth/authorize` → 回调 `http://127.0.0.1:<临时端口>/callback` → `POST /api/oauth/token` 换 access（1 小时）+ refresh（30 天）→ `GET /api/me` 取身份 → `GET /api/nex-token` 取 nx2（24 小时）。
2. **游戏登录（模拟器）**：
   - 游戏 `getaddrinfo` 任天堂主机名 → 内置规则 → `nex.nextendo.network` 地址（SNI 仍是原主机名）。
   - 游戏开 TLS → 重定向主机按 Nextendo 根证书 + 主机名校验；NEX 走 `http/1.1`，NPLN 走 `h2`。
   - 游戏向 acc 要 id_token → 模拟器现签 RS256 JWT（`nnex` = nx2，`tv` = 版本）→ 游戏放进 NEX LoginEx → 服务端按 nx2 认账号。
3. **心跳**：90 秒 `POST /api/nex-session`；快过期先 refresh；10 分钟查 `session-status` / `online-status`。

## 3. 配置

数据目录（启动器传入的 `StateDirectory`；缺省 `~/Documents/S2A/ryujinx`）下 `nextendo.json`：

```json
{
  "enabled": true,
  "clientId": "nxc_...",
  "apiBase": "https://nextendo.network",
  "serverHost": "nex.nextendo.network",
  "natHost": "nat.nextendo.network"
}
```

Nextendo Developers 上注册**公开应用**（Public，无 secret）：
- Redirect URI：`http://127.0.0.1/callback`（回环端口不比对）。
- Scope：`game.matchmaking`（必须）+ 可选 `identity`。
- 客户端 ID 公开，不是密钥；`refresh_token` / `nx2` 按密码对待，只落本机。

## 4. PR 拆分（每个可独立验收）

| # | 内容 | 验收 |
|---|---|---|
| 1 | 核心 + HLE 接线：配置 + OAuth PKCE + nx2 + id_token + DNS 重定向 + TLS 根证书 + `compat` 补丁 + 单测 + 文档 | 5 组单测全绿；`compat/verify.sh` 绿；真实登录与 nx2 通过；未启用时 HLE 行为不变 |
| 2 | 启动器 UI：先安卓（已实现：设置页 + PKCE + 回环回调 + `NEXTENDO_CONFIG`），再 Mac / iOS / 鸿蒙 | 登录 / 退出 / 账号展示；真机联机 |
| 3 | 账号资料缓存 / NPLN 补丁 / BCAT（后续线） | 逐款验收 |

说明：核心与 HLE 接线有编译依赖（`S2AHooks` 字段、DNS/TLS 调用点），硬拆会互相等，合并为一个 PR；启动器 UI 单独一个 PR。

## 5. 开放决策（需要维护方拍板）

1. ~~**应用 ID 归属**~~：已定 —— 内置公开应用 `nxc_j007IruuShJL` 作缺省（已勾 `game.matchmaking` + `identity`），配置可覆盖；玩家不用注册。2026-12-08 真实登录与 nx2 已跑通。
2. **BAAS 签名私钥**：01003BC0000A0000 本地会拉 `jku` 的 JWKS 验签。没有官方私钥时退到本机生成的一次性钥匙（NEX 登录可用，01003BC0000A0000 在线会员不过）。要不要向 Nextendo 申请？
3. **自签证书逃生口**：`NEXTENDO_INSECURE_TLS=1` 只给本地自建服务器调试；**不要**进玩家默认配置。
4. **启动器首平台**：Mac 最容易（系统浏览器 + 回环）；安卓要处理 Custom Tab 与 `INTERNET` 权限；iOS 要处理 ATS 的 `NSAllowsLocalNetworking`。
5. **域名硬编码**：服务器名是公开 DNS 名、可配置、运行期解析；不写死 IP，符合「通用层零专用配置」。

## 6. 风险

- **许可证**：不复制 Nextendo 源码；只按文档实现，证据用行号引用（`compat/nextendo/README.md`）。
- **账号 / 运营**：在线联机连的是第三方服务，账号封禁、服务可用性、隐私政策由玩家与 Nextendo 之间处理；本线不代运营。
- **版本**：服务端校验 `tv`，游戏必须与 Nextendo 支持的版本完全一致。
- **证书**：只锁根不锁叶；根证书指纹 2026-12-08 核对过（见 `services/S2A.Services/Online/certs/`）。
- **未实现**：`GetNintendoAccountUserResourceCacheForApplication`、NPLN 补丁、BCAT、云存档。

## 7. 后续线

- 账号资料缓存（0x68 字节：生日 / 国家，0100152000022000 国旗）。
- NPLN 签名补丁与 BCAT（0100C2500FC20000 / 0100A3D008C5C000）。
- 启动器「在线联机」设置页与登录按钮（四个平台）。
- 真机跨网络联机验收（两台设备 + 一款 NEX 游戏）。

## 8. 已验证 / 未验证

**已验证（Windows 抽独立程序，服务层整套只能在 macOS 跑）**：5 组 —— DNS 规则与优先级、id_token 声明与 RS256 验签、TLS 自签根与通配符单标签、配置环境变量、未启用时登录不启动。**真实登录**：PKCE 授权 → 回调 → access/refresh → nx2；`session-status` / `online-status` / `nex-session` 均 200。

**未验证**：两台真机跨网络联机、NPLN 游戏、启动器 UI。
