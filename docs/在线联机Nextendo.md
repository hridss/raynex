# 在线联机（Nextendo）

把 Switch 游戏的**在线对战**接到 [Nextendo Network](https://nextendo.network)（社区运营的任天堂在线服务替代实现）。和本地无线的「公网 LDN 中继」（`docs/公网LDN中继.md`，`feat/ldn-mitm-relay` 分支）是两条独立的线：本地无线是同一个房间里的几台机器，在线联机是游戏自己的 NEX / NPLN 登录、匹配、好友与排行榜。

集成依据是 Nextendo 的开发者文档（`https://wiki.nextendo.network/developers` 与 `/integration`）。所有协议细节、域名、证书指纹都按那份文档实现；**没有把 Nextendo 的源码拷进仓库**（PolyForm Shield 1.0.0，见 `compat/nextendo/README.md`）。

## 组成

| 层 | 位置 | 作用 |
|---|---|---|
| 账号会话 | `services/S2A.Services/Online/NextendoSession.cs` | OAuth 2.0 PKCE（公开客户端，无 secret）、刷新令牌、nx2 游戏令牌、心跳 |
| BAAS id_token | `services/S2A.Services/Online/NextendoIdToken.cs` | 游戏要的 RS256 JWT，`nnex` 声明带 nx2 |
| DNS 重定向 | `services/S2A.Services/Online/NextendoDns.cs`、`NextendoServerAddress.cs` | 任天堂（及少数第三方）主机名指向 Nextendo 服务器 |
| TLS 信任 | `services/S2A.Services/Online/NextendoCertificates.cs`、`Online/certs/*.pem` | 被重定向主机名只信 Nextendo 根证书 |
| HLE 接线 | `compat/tree/src/Ryujinx.HLE/...`（补丁 `20261208-1907-nextendo-online.patch`） | sfdnsres 解析顺序、SSL 的 SNI / ALPN / 证书校验、acc 的 id_token 与账号 id、nsd 的 `lp1` |
| 启动器接口 | `services/S2A.Services/Online/NextendoExports.cs` | `S2A_Nextendo*` 导出：状态、登录、退出、账号 JSON |

## 配置

数据目录下的 `nextendo.json`（Unix 上 0600；令牌按密码对待，不进日志）：

```json
{
  "enabled": true,
  "clientId": "nxc_j007IruuShJL",
  "apiBase": "https://nextendo.network",
  "serverHost": "nex.nextendo.network",
  "natHost": "nat.nextendo.network"
}
```

- `enabled`：关掉（缺省）时 HLE 完全保持上游行为，离线机不碰网络。
- `clientId`：缺省用 S2Arm 在 [Nextendo Developers](https://nextendo.network/developers) 注册的公开应用 `nxc_j007IruuShJL`（Public，无 secret，客户端 ID 本来就是公开的），玩家不用自己注册；配置里给了就以配置为准。
- 该应用已勾 `game.matchmaking`（游戏令牌的唯一来源）与 `identity`；回调地址 `http://127.0.0.1/callback`（回环端口不比对）。
- 环境变量优先，便于本地 / 自建服务器：`NEXTENDO_ENABLED`、`NEXTENDO_CLIENT_ID`、`NEXTENDO_API`、`NEXTENDO_SERVER_HOST` / `NEXTENDO_NAT_HOST`、`NEXTENDO_SERVER_IP` / `NEXTENDO_NAT_IP`。
- 服务器地址不写死：缺省按公开 DNS 名 `nex.nextendo.network` / `nat.nextendo.network` 运行期解析并缓存 10 分钟，解析失败保留上次的好地址。

## 登录

| 平台 | 方式 |
|---|---|
| Mac / Windows / Linux 启动器 | `S2A_NextendoSignInStart()`：后台打开系统浏览器 + `127.0.0.1` 回环等回调；界面轮询 `S2A_NextendoStatus()` / `S2A_NextendoLastError()` |
| 安卓 | 游戏库「在线联机（Nextendo）…」页：`AndroidNextendoSettings` 在应用进程里做 PKCE + 回环回调 + 换 nx2，写 `nextendo.json`；登录期间由 `NextendoSignInService` 前台服务保活进程（切到浏览器后不会被缓存冻结器挂起），`:game` 进程起宿主前设 `NEXTENDO_CONFIG` 指向同一份文件。令牌留在应用私有目录 |
| iOS / 鸿蒙 | `S2A_NextendoSignInStartHeadless()` 起监听，`S2A_NextendoSignInUrl()` 取授权地址，用系统浏览器控件（ASWebAuthenticationSession / 鸿蒙浏览器）打开（未接） |

账号信息：`S2A_NextendoAccountJson()`（`pid` / `username` / `friendCode` / `onlineBlocked`）；退出：`S2A_NextendoSignOut()`。

> 启动器 UI：安卓已有「在线联机（Nextendo）…」页（登录 / 退出 / 账号展示）；Mac / iOS / 鸿蒙待接。

> **实现限制：旧版 Mac 回退启动器已有设置面板，默认发版前端未接；共用 HLE 联网、DNS 路由和配置写回存在阻断。** 当前版本与多端验证状态见 [Nextendo 在线联机实现审核与多端验收报告](Nextendo在线联机审核报告.md)，不能据此文中的设计目标或接口存在认定为端到端验收通过。

## 已经实现的行为（对着 wiki 手写）

- **解析顺序**：字面 IP → hosts 精确项 → 内置规则 → hosts 通配项（最具体优先）→ 真实 DNS。
- **内置规则**：`nncs2-*`、0100152000022000 的 NEX、01003BC0000A0000 的 Pia 会合点走 NAT 地址；`*.nintendo.net|com|nintendowifi.net|nintendo.co.jp` 与支持的第三方（Demonware / EA / Ubisoft / brainCloud / UCH）走服务器地址。`accounts.nintendo.com` 仍先被 nsd 改写成 BAAS 主机。
- **SNI**：游戏按 IP 开 TLS 且没设主机名时，用最近一次重定向到该 IP 的主机名补 SNI。
- **ALPN**：NEX 主机默认 `http/1.1`（PRUDP over WebSocket 要 HTTP/1.1 Upgrade）；`npln` / `gs.nintendo.net` 用游戏自己请求的 `h2`。
- **TLS**：重定向主机只信 Nextendo 根（内嵌 5 张，2026-12-08 从 wiki 下载并核对过 SHA-256 指纹）；非重定向主机保持系统信任链。只锁根、不锁叶。
- **BAAS id_token**：RS256、3 小时有效，`iss` / `aud` / `typ` / `sub` / `jti` / `di` / `bs:did` / `sn` / `hm` / `app_id`（NSO 经典款等）/ `tv` / `nnex`；acc 的 `LoadIdTokenCache` 按 `ReceiveBuff` 写回。
- **acc / nsd**：`GetAccountId` 回账号 PID（NEX LoginEx 用户名）、`CheckAvailability` 成功、`LoadNetworkServiceLicenseKindAsync` 回已订阅、nsd 环境标识 `lp1`。
- **心跳**：90 秒 `POST /api/nex-session`；令牌将过期先刷新；每 10 分钟查 `session-status` / `online-status`，网站撤销会话会同步退出。

## 限制 / 未做

- **启动器 UI**：还没有「在线联机」设置页与登录按钮（接口已就绪）。
- **BAAS 签名钥匙**：01003BC0000A0000 本地会拉 `jku` 的 JWKS 验签，需要 Nextendo 下发的 BAAS 私钥（`NEXTENDO_BAAS_SIGNING_KEY` 或数据目录 `nextendo_baas.pem`）。没有时退到本机生成的一次性钥匙：NEX 登录可用，01003BC0000A0000 的在线会员判定不过。
- **`GetNintendoAccountUserResourceCacheForApplication`**（0x68 字节的账号资料缓存，生日 / 国家）：还没实现；需要它的游戏（如0100152000022000 的国旗）下一步补。
- **NPLN 补丁 / BCAT**：0100C2500FC20000、0100A3D008C5C000等需要的签名 NPLN 补丁与 BCAT 数据还没接。
- **版本**：在线联机要求游戏是 Nextendo 支持的**精确版本**（服务端查 `tv` 声明）；不同版本会被拒。
- **自建服务器**：可用 `NEXTENDO_SERVER_IP` / `NEXTENDO_NAT_IP` 指到自己的服务器；自签证书会按 Nextendo 根校验失败，调试时可显式 `NEXTENDO_INSECURE_TLS=1`（**仅本地调试**，不要分发给玩家）。
- 没在两台真机跨网络跑过在线对局（缺 Nextendo 应用 ID 与真机验证）。

## 验证

服务层单测（`services/S2A.Services.Tests/NextendoTest.cs`，5 组）：

| 项 | 期望 → 实测 |
|---|---|
| DNS：0100152000022000 / nncs2 走 NAT，nncs1 / 任天堂命名空间 / 第三方走服务器，未知域名不重定向 | 10.4.5.6 → 10.4.5.6；10.1.2.3 → 10.1.2.3；null → null |
| id_token：三段 JWT、RS256 公钥验签、头与声明、app_id、3 小时 | 全部相符 |
| TLS：自签根 + 通配符只覆盖一个标签、非重定向主机保持系统校验 | True / False 相符 |
| 配置：环境变量优先于文件、自建服务器名 | 相符 |
| 登录：未启用时不开始、不打开浏览器、状态为 Disabled | 相符 |

本机 Windows 抽成独立程序跑（服务层整套只能在 macOS 跑），5 组全过。

**真实登录（2026-12-08，Windows）**：浏览器 PKCE 授权 → 回调 → 换 access / refresh → `/api/nex-token` 拿到 nx2；`/api/session-status` 回 `{email_verified:true,revoked:false}`、`/api/online-status` 回 `{allow:true,reason:""}`、`/api/nex-session` 回 `{ok:true}`（均 200）。账号 PID / 好友码已落盘，令牌未进仓库。
