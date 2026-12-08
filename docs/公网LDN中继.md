# 公网 LDN 中继（跨网络本地无线联机）

本地无线联机在本机同一 Wi-Fi 下已经能玩（iOS / 安卓经局域网发现自动选出中继，见 `services/S2A.Services/Host.cs` 的 `StartLanDiscovery`）。不在同一网络时，靠一台**所有人都连得上、所有人都连同一台**的中继：中继是 `services/S2A.Services/LdnRelay.cs`（RyuLDN 协议，TCP，产品端口 30456），把房间内各玩家游戏 socket 的数据按虚拟 IP 转发。

## 组成

| 组件 | 位置 | 作用 |
|---|---|---|
| 中继 | `services/S2A.Services/LdnRelay.cs` | 建房 / 扫描 / 进房 / 锁房 / 按虚拟 IP 转发，协议与 Ryujinx 客户端同一份 |
| 独立宿主 | `services/S2A.LdnRelayHost/` | 无界面的中继进程：公网服务器上只跑它，不启动模拟器、不读游戏 |
| 部署脚本 | `services/relay_host_deploy.sh` | 发布自包含单文件；Linux 上装成 systemd 服务 |

玩家 App 里已有的同款中继在局域网模式上来托管（每个 App 都托管、按规则选举同一台）。独立宿主的区别只有一个：它**只托管、不当客户端**，监听 `0.0.0.0`，任何网络上的玩家都能连它。

## 服务器上部署

```bash
sudo bash services/relay_host_deploy.sh --out /opt/s2a-ldn-relay            # 缺省端口 30456、监听 0.0.0.0
sudo bash services/relay_host_deploy.sh --out /opt/s2a-ldn-relay --no-service   # 只发布，不装服务
```

- 发布机要有 .NET 10 SDK；目标机不需要 .NET（自包含单文件）。`--rid` 缺省按发布机取（linux-x64 / linux-arm64 / osx-arm64）。
- 防火墙 / 云安全组放行 **TCP 30456**（与 `--port` 一致）。
- 服务名 `s2a-ldn-relay`，`Restart=always`；`SIGTERM` 时宿主断开全部连接再退出。
- 端口已被别的进程占用时宿主打印原因、退出码 1（参数 / 地址不合法是退出码 2）；systemd 会反复重启并在 `journalctl -u s2a-ldn-relay` 里看到「托管失败」。

## 玩家怎么连

1. 服务器管理员把公网 IPv4 发给玩家。
2. 玩家在 App 的「本地无线 (LDN)」里选**手动客户端**，填这台服务器的公网 IPv4（端口固定 30456，见 `android/README.md` 的 Local wireless 章节）。
3. 所有要一起玩的玩家填同一个地址，进游戏后一个人建房、其他人扫描加入。

## 范围与限制

- 服务器只转发游戏 socket 数据、按虚拟 IP 在房间内隔离；不解析、不存盘游戏数据。协议本身是明文 TCP，公网上能被同一路径上的人看到内容，只想和自己人玩时优先在可信网络或 VPN 里用。
- 只覆盖游戏内的**本地无线联机**。在线对战（走 NEX / 官方服务器的那一类，包括 NAT 穿透与中继）是另一套机制，不走这台服务器。
- 客户端与中继之间是一条 TCP 长连接；游戏 socket 的数据装在 `ProxyData` 报文里，按报文头里的源 / 目的虚拟 IP 与端口在房间内转发。
- 中继不做鉴权：知道地址、进同一个房间的机器都算玩家。房间之间互不可见（虚拟 IP 只在房间内路由）。
