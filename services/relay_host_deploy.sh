#!/bin/bash
# 公网 LDN 中继：在 Linux / macOS 服务器上发布并安装成开机自启服务（跨网络玩家接同一个中继）。
#   bash services/relay_host_deploy.sh --out <目录> [--port 30456] [--listen 0.0.0.0] [--rid linux-x64] [--no-service]
#   不装服务时只发布单文件程序：<目录>/S2A.LdnRelayHost
#
# 发布后的玩家侧：所有玩家把 S2A_LDN_SERVER（安卓「本地无线 (LDN)」手动客户端）设成这台服务器的公网 IPv4，端口同 --port。
# 要求：发布机有 .NET 10 SDK；目标机不需要 .NET 运行时（自包含）。端口要在防火墙 / 安全组放行 TCP。
# 中继只转发游戏 socket 数据、按虚拟 IP 在房间内隔离，不解析、不存盘游戏数据。
set -euo pipefail
cd "$(dirname "$0")/.." || exit 2

out="" port=30456 listen=0.0.0.0 rid="" service=1
while [ $# -gt 0 ]; do
  case "$1" in
    --out) out=${2:?--out 缺目录}; shift 2 ;;
    --port) port=${2:?--port 缺端口}; shift 2 ;;
    --listen) listen=${2:?--listen 缺地址}; shift 2 ;;
    --rid) rid=${2:?--rid 缺运行时标识}; shift 2 ;;
    --no-service) service=0; shift ;;
    -h|--help) sed -n '2,9p' "$0"; exit 0 ;;
    *) echo "不认识的参数：$1" >&2; exit 2 ;;
  esac
done
if [ -z "$out" ]; then echo "缺少 --out <发布目录>" >&2; exit 2; fi
case "$port" in ''|*[!0-9]*) echo "端口不是整数：$port" >&2; exit 2 ;; esac
if [ "$port" -lt 1 ] || [ "$port" -gt 65535 ]; then echo "端口越界：$port（1–65535）" >&2; exit 2; fi
if [ -z "$rid" ]; then
  case "$(uname -s)" in
    Linux) case "$(uname -m)" in x86_64|amd64) rid=linux-x64 ;; aarch64|arm64) rid=linux-arm64 ;; *) echo "不认识的架构：$(uname -m)" >&2; exit 2 ;; esac ;;
    Darwin) rid=osx-arm64 ;;
    *) echo "请用 --rid 指定目标运行时（如 linux-x64 / linux-arm64）" >&2; exit 2 ;;
  esac
fi

mkdir -p "$out"
echo "发布 services/S2A.LdnRelayHost → $out（$rid，自包含单文件）"
dotnet publish services/S2A.LdnRelayHost -c Release -r "$rid" --self-contained true \
  -p:PublishSingleFile=true -p:DebugType=None -p:DebugSymbols=false -o "$out" -nologo >/dev/null
chmod +x "$out/S2A.LdnRelayHost"

if [ "$service" = 0 ] || [ "$(uname -s)" != Linux ]; then
  echo "完成：$out/S2A.LdnRelayHost --listen $listen --port $port"
  exit 0
fi

# systemd：Restart=always；收到 SIGTERM 时宿主会断开全部连接再退出（见 Program.cs）
unit=/etc/systemd/system/s2a-ldn-relay.service
exec_start="$out/S2A.LdnRelayHost --listen $listen --port $port"
if [ "$(id -u)" -ne 0 ]; then
  echo "写 $unit 需要 root：请用 sudo 重跑，或复制下面的单元手动安装：" >&2
  printf '%s\n' "[Unit]" "Description=S2Arm LDN relay" "After=network-online.target" "Wants=network-online.target" "" \
    "[Service]" "ExecStart=$exec_start" "DynamicUser=yes" "Restart=always" "RestartSec=3" "NoNewPrivileges=yes" "ProtectSystem=strict" "PrivateTmp=yes" "" \
    "[Install]" "WantedBy=multi-user.target" >&2
  exit 3
fi
cat > "$unit" <<EOF
[Unit]
Description=S2Arm LDN relay
After=network-online.target
Wants=network-online.target

[Service]
ExecStart=$exec_start
DynamicUser=yes
Restart=always
RestartSec=3
NoNewPrivileges=yes
ProtectSystem=strict
PrivateTmp=yes

[Install]
WantedBy=multi-user.target
EOF
systemctl daemon-reload
systemctl enable --now s2a-ldn-relay.service
sleep 1
state=$(systemctl is-active s2a-ldn-relay.service || true)
echo "服务 s2a-ldn-relay：期望 active → 真结果 $state"
[ "$state" = active ] || { journalctl -u s2a-ldn-relay -n 20 --no-pager; exit 1; }
echo "放行 TCP $port 后，玩家把 S2A_LDN_SERVER 设成本机公网 IPv4"
