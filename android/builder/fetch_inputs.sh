#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
# 按 android/builder/inputs.lock 取出包环境的外部原件到 builder-cache，核哈希与大小；sysroot 另解成目录。
#
#   bash android/builder/fetch_inputs.sh [名字…]      不给名字 = 全部
#
# 缓存里已有且哈希对就不下；不对就重下，重下后仍不对报红退出（不退回缓存里的旧文件）。
# nixport-sysroot-arm64 额外解到 <cache>/arm64-sysroot（prebuilt_*.sh / build_payload_bin.sh 的缺省 S2A_DSX_SYSROOT），
#   目录里的 .s2a-input 记着它来自哪个哈希，对不上就重解。
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
CACHE=${S2A_BUILDER_CACHE:-${HOME}/.raynex/android/builder-cache}
mkdir -p "$CACHE"
want=("$@")

hash_of() {   # <算法> <文件>
    case $1 in
        sha256) { sha256sum "$2" 2>/dev/null || shasum -a 256 "$2"; } | cut -d' ' -f1 ;;
        sha512) { sha512sum "$2" 2>/dev/null || shasum -a 512 "$2"; } | cut -d' ' -f1 ;;
        *) echo "【红】inputs.lock 不认识的哈希算法：$1" >&2; exit 1 ;;
    esac
}
size_of() { wc -c < "$1" | tr -d ' '; }

found=0
while IFS=$'\t' read -r name file url hash size _license _source; do
    [[ -z $name || $name = \#* ]] && continue
    if [[ ${#want[@]} -gt 0 ]]; then
        hit=0; for w in "${want[@]}"; do [[ $w = "$name" ]] && hit=1; done
        [[ $hit = 1 ]] || continue
    fi
    found=$((found + 1))
    algo=${hash%%:*}; hex=${hash#*:}; dst=$CACHE/$file
    if [[ -f $dst && $(size_of "$dst") = "$size" && $(hash_of "$algo" "$dst") = "$hex" ]]; then
        echo "   ${name}：缓存已是钉住的那份"
    else
        echo ">> 下载 ${name}：${url}"
        curl -fL --retry 3 --retry-delay 5 -o "$dst.part" "$url" || { echo "【红】${name} 下载失败：${url}" >&2; exit 1; }
        got_size=$(size_of "$dst.part"); got=$(hash_of "$algo" "$dst.part")
        [[ $got_size = "$size" && $got = "$hex" ]] \
            || { echo "【红】${name} 与 inputs.lock 不符：期望 ${size} 字节 ${algo}:${hex}，下到 ${got_size} 字节 ${algo}:${got}" >&2; rm -f "$dst.part"; exit 1; }
        mv "$dst.part" "$dst"
    fi
    if [[ $name = nixport-sysroot-arm64 ]]; then
        root=$CACHE/arm64-sysroot
        if [[ $(cat "$root/.s2a-input" 2>/dev/null) != "$hash" ]]; then
            echo ">> 解 sysroot → $root"
            tmp=$(mktemp -d "$CACHE/.sysroot.XXXXXX")
            # docker 导出的树：dev / proc / sys 只有空目录或设备节点，非 root 解不了也用不到
            tar xzf "$dst" -C "$tmp" --strip-components=1 \
                --exclude 'sysroot-arm64/dev/*' --exclude 'sysroot-arm64/proc/*' --exclude 'sysroot-arm64/sys/*'
            printf '%s\n' "$hash" > "$tmp/.s2a-input"
            if [[ -e $root ]]; then mv "$root" "$root.old.$$"; fi
            mv "$tmp" "$root"
            [[ ! -e $root.old.$$ ]] || rm -rf "$root.old.$$"
        fi
    fi
done < "$here/inputs.lock"
[[ ${#want[@]} -eq 0 || $found = "${#want[@]}" ]] || { echo "【红】inputs.lock 里没有：$*" >&2; exit 1; }
