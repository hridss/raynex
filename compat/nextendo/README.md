# 在线联机（NEX）参考：nextendo-nex

**这里只有许可证副本和阅读笔记，不含对方源码。** 原因：nextendo-nex 是 PolyForm Shield 1.0.0（副本见
[LICENSE-nextendo-nex.md](LICENSE-nextendo-nex.md)）：可读、可用、可改、可自托管，但**不得提供与 Nextendo Network 竞争的产品**
（竞品即使免费也算），且分发时要带许可证与对方要求的署名。S2Arm 主体是 Apache-2.0、兼容层是 Ryujinx 的 MIT，
把这份代码拷进来再分发会与上面的限制冲突。用它时只在本地克隆、只读参考协议，结论写进这里的笔记和 PR 正文。

## 它是什么（2026-12 读过一遍的结论，证据路径相对对方仓库根）

Switch 的在线对战走 NEX：PRUDP 可靠 UDP 传输 + RMC 请求层，服务端有 auth（登录换 Kerberos 票据）和 secure（游戏逻辑）两个端点，
对局里用 Pia 的 UDP 打洞 / 中继。Nextendo 是这套服务的社区替代实现（Go），逐款游戏另有服务端仓库，客户端是预埋好的模拟器分叉。

- 控制面在 WebSocket + TLS（`settings.go:106-110`、`server.go:100-109`），部署端口 443（`proxyproto.go:14-22`）；
  **只改 socket / DNS 改道不够**，客户端要说 WebSocket、接受替代服务器的证书。
- auth 服务器把 secure 服务器地址放在票据应答里告诉客户端（`ticketgranting.go:222`、`327`、`404-409`），所以替代服务器要同时提供两个端点。
- NAT：客户端往同机部署的 nncs 响应器发 UDP，由它把观测到的公网端点写文件、服务器再换进 StationURL（`natbridge.go:12-28`、`104-140`）。
  Pia 打洞包 16 字节、没有标识（`relaypair.go:14-17`），探测由服务器主动推给对端（`nattraversal.go:112-200`）——
  模拟器的 UDP 层要能接受**任意来源**的入站包，并能按对端地址做一对一映射。
- 中继：每对玩家一个 UDP 端口，按两个 PID 哈希到 `portBase..portBase+span`（`relaypair.go:173-197`、`300`）；
  双方都授权且至少一方连续失败两次才开（`relayvolontaires.go:56-61`、`relaybesoin.go:26-33`）。
  匹配结果里的对端地址是 `[lan, public]`，开了中继就把 public 改写成中继（`matchmaking_handlers.go:1087-1129`、`1167-1179`）。
- 这一套与 LDN（本地无线，见 `docs/公网LDN中继.md`）是两套机制，对方仓库里没有 LDN 代码。

## 和 S2Arm 的关系

在线联机与 LDN 中继是两条路，互不替代：

- 允许客户端改道（控制面走 WebSocket + TLS、入站 UDP 任意来源）是模拟器通用层要补的能力，按「外部配置驱动、不写死地址」做，
  不把 Nextendo 的地址、证书打进产品。
- 改道本身可以先用 hosts 文件（`sdcard/atmosphere/hosts/default.txt`；兼容层在建 sfdnsres 服务时读一次，`compat/tree/src/Ryujinx.HLE/HOS/Services/Sockets/Sfdnsres/IResolver.cs:22-25`）把域名指到替代服务器，
  这一条不依赖 Nextendo，任何同类服务都适用。
- 出包要不要带证书信任、要不要默认打开，是安全与运营决定，需要维护者拍板。
