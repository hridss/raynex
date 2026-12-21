---
name: android-wsl-build
description: 在 Windows 主机上出 Android APK：诊断包（Windows 原生可编）与带 NativeAOT 服务层（在线联机 Nextendo / 游戏）的 game 包（必须 Linux 或 macOS 后端）。涵盖固定工具链安装、离线和源码准备、构建顺序、签名统一与 APK 验证；Windows 主机没有 macOS / Docker、需要 nativeMode=game 或 cs/build.sh 在 Windows 报红时加载。
---

# Android 出包（Windows + WSL）

本 skill 只讲**怎么把 APK 编出来并验证**；改代码前的根修方法走 [raynex-rootfix](../raynex-rootfix/SKILL.md)。固定版本一律从 `android/tools/versions.sh`（解析 `android/docker/Dockerfile` 的 `ARG SDK_PACKAGES`）和 `android/cs/build.sh` 读，不在本 skill 里另立一套。

## 0. 先判断要哪种包、在哪个后端编

| 目标 | 构建模式 | Windows 原生 | Linux / macOS / WSL |
|---|---|---|---|
| 启动器 / 诊断 / 无联机 | `diagnostic`（默认） | 可以，见第 6 节 | 可以 |
| 玩游戏、在线联机（Nextendo / NEX / LDN） | `game` + `S2A_CS_SERVICES=static` | **不行**：CMake 在 `core-link/CoreLink.cmake` 报红，`cs/build.sh` 的平台分支也只认 `Linux-x86_64` / `Darwin-arm64` | 可以，见第 1–5 节 |

判据：联机核心在 `services/S2A.Services/Online` 与 `compat/patches/20261208-2015-nextendo-online.patch`，随 NativeAOT 服务层（`libs2a_cs.a`）静态链接进 `libraynex_android.so`。`S2ARM_ANDROID_CS_SERVICES=0`（默认）时服务层根本不进包，设置页 UI 在、游戏内联机不生效。

## 1. WSL 环境（一次性）

### 1.1 系统包

Ubuntu 24.04 x86_64，root。**先把 apt 源换成国内 http 镜像再装**：`ca-certificates` 尚未安装时 https 源会卡在证书校验，`apt-get update` 看似成功、后续下载停在 0 字节。

```sh
sed -i 's|http[s]?://archive.ubuntu.com/ubuntu/|http://mirrors.aliyun.com/ubuntu/|g;
        s|http[s]?://security.ubuntu.com/ubuntu/|http://mirrors.aliyun.com/ubuntu/|g' \
  /etc/apt/sources.list.d/ubuntu.sources
apt-get update -qq
DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends \
  curl unzip git ca-certificates openjdk-17-jdk-headless \
  build-essential pkg-config autoconf automake libtool m4 \
  meson ninja-build nasm yasm python3-pip python3-venv python3-dev \
  zlib1g-dev libssl-dev libffi-dev
```

### 1.2 Android SDK 固定包

固定版本：`platforms;android-36 build-tools;36.0.0 ndk;29.0.14206865 cmake;3.31.6`（以 `versions.sh` 为准）。只要 `arm64-v8a`。

- 旧 `sdkmanager`（19.0）解不开 NDK r29 的包，会报 `Error on ZipFile unknown archive`；直接下载 Linux zip 手工布局更稳。
- 下载源可用腾讯镜像 `https://mirrors.cloud.tencent.com/AndroidSDK/`。文件名注意：`build-tools_r36_linux.zip` 是下划线，`android-ndk-r29-linux.zip`，`cmake-3.31.6-linux.zip`，`commandlinetools-linux-<build>_latest.zip`，`platform-tools-latest-linux.zip`。
- `platforms/android-36` 与 `licenses/` 与宿主无关，可直接从 Windows SDK 复制。

```sh
SDK=/opt/android-sdk
mkdir -p "$SDK"/{cmdline-tools,ndk,build-tools,cmake,platforms}
# 各 zip 顶层目录不同：cmdline-tools/、android-ndk-r29/、android-16/、bin+share/、platform-tools/
unzip -q commandlinetools-linux-*_latest.zip -d /tmp/x && mv /tmp/x/cmdline-tools "$SDK/cmdline-tools/latest"
unzip -q android-ndk-r29-linux.zip -d /tmp/x && mv /tmp/x/android-ndk-r29 "$SDK/ndk/29.0.14206865"
unzip -q build-tools_r36_linux.zip -d /tmp/x && mv /tmp/x/android-16 "$SDK/build-tools/36.0.0"
unzip -q cmake-3.31.6-linux.zip -d "$SDK/cmake/3.31.6"
unzip -q platform-tools-latest-linux.zip -d "$SDK"
cp -a /mnt/d/.../Sdk/platforms/android-36 "$SDK/platforms/"
cp -a /mnt/d/.../Sdk/licenses "$SDK/"
grep Pkg.Revision "$SDK/ndk/29.0.14206865/source.properties"    # 必须等于固定版本
"$SDK/cmake/3.31.6/bin/cmake" --version
"$SDK/build-tools/36.0.0/aapt2" version
```

### 1.3 .NET SDK 10.0.403

`android/cs/build.sh` 的 `sdk_version=10.0.403` 与固定 SHA-512 是唯一真值。可以让脚本自己引导（下载到 `$S2A_BUILD_CACHE/dotnet/10.0.403`），也可以手动装好再用 `S2A_ANDROID_DOTNET` 指向它；脚本会核对版本，不符报红。

- `builds.dotnet.microsoft.com` 国内直连约 130–200 KB/s，240 MB 需要 20–40 分钟；期间不要与其他大下载并行。
- 国内镜像（清华 / 中科大 / 上交 / 华为）当前对 `Sdk/10.0.403` 均不可用（403/404 或返回错误页）；不要凭镜像路径假设可用，先 `curl -sI` 看 `Content-Length`。
- 下完必须 `sha512sum` 对上固定值再解压。

```sh
tar -xzf dotnet-sdk-10.0.403-linux-x64.tar.gz -C /opt/dotnet-10.0.403
export DOTNET_ROOT=/opt/dotnet-10.0.403
export S2A_ANDROID_DOTNET=/opt/dotnet-10.0.403/dotnet
export DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1   # WSL 没装 ICU；直接跑 dotnet 会 ctor 崩
"$S2A_ANDROID_DOTNET" --version                    # 应为 10.0.403
```

### 1.4 源码与缓存放进 ext4

在 9p（`/mnt/d`）上直接编 Gradle + CMake 很慢；把源码复制进 WSL 根分区。排除 `.git`、`build`、`.vscode`、`android/.gradle`、`android/.cxx`。

```sh
tar -C /d/gameproject/S2Arm --exclude=.git --exclude=build --exclude=.vscode \
    --exclude=android/.gradle --exclude=android/.cxx -cf - . \
  | wsl.exe -d <distro> -- tar -C /root/S2Arm -xf -
```

缓存可以跨平台复用：

- NuGet：`~/.nuget/packages`（约 3.5 GB）内容与平台无关，直接 tar 管道复制到 WSL 的 `~/.nuget/packages`。`dotnet publish` 仍可能访问 `api.nuget.org` 补包，首次构建预留几分钟。
- Gradle 发行包：Windows `~/.gradle/wrapper/dists/gradle-<ver>-bin/<hash>/gradle-<ver>` 解压目录可直接复制到 WSL 同路径，并 `touch gradle-<ver>-bin.zip.ok`；否则 wrapper 会重新下载。
- Maven：国内访问 Google Maven 常卡死。用本地 init 脚本把仓库整体换成阿里云镜像（仅本地文件，不入仓库）：

```groovy
// build/init-mirror.gradle
settingsEvaluated { settings ->
    def mirror = { repos ->
        repos.clear()
        repos.maven { url = uri('https://maven.aliyun.com/repository/google') }
        repos.maven { url = uri('https://maven.aliyun.com/repository/central') }
        repos.maven { url = uri('https://maven.aliyun.com/repository/gradle-plugin') }
    }
    mirror(settings.pluginManagement.repositories)
    mirror(settings.dependencyResolutionManagement.repositories)
}
```

`android/local.properties` 用 `sdk.dir=/opt/android-sdk`。Windows 原生构建时冒号要转义（lint `PropertyEscape`）：`sdk.dir=D\:/env/android/Sdk`。

## 2. 构建前必须显式准备的三类源码

普通构建**不联网**，缺源码会红；不要指望构建自己下载。

### 2.1 改写器依赖（Capstone 5.0.7 / LZ4 4.4.5）

```sh
cd /root/S2Arm
python3 runtime/rewriter/prepare_deps.py build/rewriter-deps
```

PyPI 直连慢时可先在别处下载 sdist，文件名保持 `capstone-5.0.7.tar.gz`、`lz4-4.4.5.tar.gz` 放进 `build/rewriter-deps`；脚本发现归档已存在就只校验 SHA-256，不再联网。固定 SHA-256 在 `prepare_deps.py` 的 `SOURCES`。

### 2.2 编解码器源码（Opus / libvpx / dav1d / libavc）

```sh
bash android/codecs/build.sh --prepare-sources [本地目录]
```

不带目录会联网下载；带目录要求文件名：`opus-1.6.1.tar.gz`、`libvpx-1.17.0.tar.gz`、`dav1d-1.5.4.tar.xz`、`libavc-<commit>.tar.gz`（版本/SHA 以 `services/{opus,vpx,dav1d}/build.sh` 与 `android/codecs/avc-build.sh` 为准）。libavc 的 Gitiles 包字节不固定，由 `avc_source.py` 按内容 SHA 校验。

随后先离线编译一次，产物进缓存，`cs/build.sh` 会命中：

```sh
bash android/codecs/build.sh
```

Windows 上 `curl` 对 videolan 可能报 `CRYPT_E_REVOCATION_OFFLINE`（schannel 吊销检查离线）；换 WSL 下载，或给 curl 加 `--ssl-no-revoke`。

### 2.3 OpenSSL 源码

`android/openssl/build.sh` 需要 OpenSSL 3.5.9 源码。把 tarball 放到共用源码缓存，按内容寻址：

```sh
mkdir -p "$S2A_BUILD_CACHE/sources/603f5602e2eef00d77fbd429d34dcd5822bb301757a1bc9cdb24c670f1eb859a"
cp openssl-3.5.9.tar.gz "$S2A_BUILD_CACHE/sources/603f.../"
```

## 3. 构建顺序（game 包）

顺序不能反：`cs/build.sh` 会 `rm -rf build/android-cs/jniLibs assets`，OpenSSL 必须排在它之后。

```sh
cd /root/S2Arm
export ANDROID_HOME=/opt/android-sdk ANDROID_SDK_ROOT=/opt/android-sdk
export S2A_BUILD_CACHE=/root/.cache/raynex-build
export S2A_ANDROID_DOTNET=/opt/dotnet-10.0.403/dotnet
export DOTNET_ROOT=/opt/dotnet-10.0.403
export DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1
export S2ARM_ANDROID_CS_SERVICES=static

# 1) NativeAOT 静态服务层：build/android-cs/static/libs2a_cs.a + link.txt
bash android/cs/build.sh

# 2) OpenSSL 运行时库：build/android-cs/jniLibs/arm64-v8a/libssl.so / libcrypto.so
bash android/openssl/build.sh

# 3) game 模式 APK
cd android
./gradlew -I /root/S2Arm/build/init-mirror.gradle :app:assembleDebug \
  -Ps2arm.nativeMode=game --console=plain
```

`cs/build.sh` 成功时应当出现：NuGet 固定核对通过、`libs2a_cs.a` 归档全为 ELF64/AArch64、libunwind 符号私有化、4 个 codec 归档链接。CMake 自动在这些位置找依赖，无需额外传参：

- 改写器：`<repo>/build/rewriter-deps`
- 编解码：`$S2A_BUILD_CACHE/codecs`（`core-link/CodecArchives.cmake`）

## 4. 签名：覆盖安装前先统一 keystore

Gradle 在新机器上会自动生成一把新的 debug keystore，和 Windows 上已有的不是同一把；不同签名的 APK 不能覆盖安装（只能先卸载，丢应用私有数据）。

```sh
# WSL 构建前，把 Windows 的调试密钥复制过去
mkdir -p ~/.android
cp /mnt/c/Users/<用户>/.android/debug.keystore ~/.android/debug.keystore
chmod 600 ~/.android/debug.keystore
```

然后重跑一次 `assembleDebug`（增量约 1 秒）即可重新签名。核对：

```sh
apksigner verify --print-certs app-debug.apk | grep "certificate SHA-256"
```

## 5. 验证

```sh
python3 android/verify-apk.py <apk>          # arm64-v8a / 16 KB ELF 段与 APK 对齐 / JNI ABI
<sdk>/build-tools/36.0.0/apksigner verify <apk>
```

game 包还要核对「确实是 game + 静态服务层」：

```sh
grep -E "^S2A_ANDROID_NATIVE_MODE|^S2A_CS_SERVICES" \
  android/app/.cxx/Debug/*/arm64-v8a/CMakeCache.txt     # 期望 game / static
unzip -l <apk> | grep -E "libssl.so|libcrypto.so"        # 服务层 crypto 运行时
unzip -p <apk> lib/arm64-v8a/libraynex_android.so | grep -a -c Nextendo   # 非 0
```

参考读数（诊断包 → game 包）：`libraynex_android.so` 从 4.7 MB 变为约 52.9 MB，APK 从 9.2 MB 变为约 63.5 MB。

## 6. Windows 原生诊断包（不带联机）

适合只验证启动器 / 诊断路径。固定版本同上，外加两处仓库脚本修复（否则 `capprobeJniLibs` / `gldbootJniLibs` 必红）：

1. `android/tools/ndk_toolchain.sh` 的 `s2a_ndk_prebuilt_tag` 加 `windows-x86_64`；否则报「NDK clang 解析失败」。
2. `android/builder/execld/package.sh` 的 sha256 用相对文件名计算：Windows 的 `OUT` 含反斜杠，GNU coreutils 会在哈希行首加 `\`，与钉值比较必红。

依赖下载：

- Gradle 发行包：腾讯镜像 `https://mirrors.cloud.tencent.com/gradle/gradle-<ver>-bin.zip`，校验 `gradle-wrapper.properties` 的 SHA-256 后放进 wrapper 的 dist 目录。
- Maven：同第 1.4 节的 init 脚本。
- 构建：`./gradlew -I build/init-mirror.gradle :app:assembleDebug`。

Lint 的唯一 error 通常是 `local.properties` 的 `PropertyEscape`（见 1.4 节转义写法）。

## 7. 红点速查

| 现象 | 原因 | 处理 |
|---|---|---|
| apt 下载停在 0 字节 | https 源证书未装 | 换 http 源，先装 `ca-certificates` |
| `dotnet --version` 抛 `TextInfo..cctor` | 无 ICU | `DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1` |
| `NDK clang 解析失败` | prebuilt 目录不含 `windows-x86_64`（Windows 原生） | 第 6 节修复 1 |
| `sha256 期望 … → 真结果 \8330…` | Windows 反斜杠路径触发 coreutils 转义 | 第 6 节修复 2 |
| CMake：`Android game mode requires … S2A_CS_SERVICES=static` | game 模式缺静态服务层 | 先跑 `cs/build.sh`，环境带 `S2ARM_ANDROID_CS_SERVICES=static` |
| `cs/build.sh` 在 Windows 报「.NET SDK 引导不支持宿主」 | 平台分支只认 Linux/Darwin | 在 WSL/ Linux 里编 |
| `Missing pinned codec source` / 改写器缺依赖 | 普通构建不联网 | 第 2 节显式准备 |
| 链接期缺 codec 符号 | `S2A_BUILD_CACHE` 未传给 Gradle/CMake | 构建环境必须 export，且 codecs 已编译 |
| 覆盖安装报签名冲突 | WSL 新生成了 debug key | 第 4 节复制 Windows keystore 后重新打包 |

## 8. 射程与限制

- 上述流程在 2026-12-08 ~ 12-09 实测：Windows 11 Enterprise + WSL2 Ubuntu 24.04.5 x86_64（16 vCPU / 16 GB），出 game APK 63,495,729 字节，`verify-apk.py` 与 `apksigner` 均通过；未在真机安装运行，联机服务端与账号流程未验证。
- WSL 内未跑 `android/test.sh` / `lintDebug`；这些门禁仍以维护方 macOS / Linux 环境为准。
- Windows 原生只覆盖诊断包；game 包必须 Linux 或 macOS 后端（Docker 路线见 `android/README.md` 的 Linux/WSL 章节）。
