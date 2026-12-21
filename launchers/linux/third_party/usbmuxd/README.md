# 随包的 usbmuxd（Linux 装机用）

- 上游：https://github.com/libimobiledevice/usbmuxd
- 版本：1.1.1（release 资产 `usbmuxd-1.1.1.tar.bz2`，SHA-256 `c0ec9700172bf635ccb5bed98daae607d2925c2bc3597f25706ecd9dfbfd2d9e`）
- 许可：GPL-2.0 / GPL-3.0（见上游 `COPYING.GPLv2` / `COPYING.GPLv3`；随包时把对应原文放到 `licenses/`）
- 改动：`usbmuxd-1.1.1-socket-path-env.patch` 一处——socket 与 pid 文件改由 `USBMUXD_SOCKET_PATH` 决定，
  这样启动器可以把随包那份起在 `$XDG_RUNTIME_DIR/s2a-usbmuxd/usbmuxd.sock`，不碰系统 `/var/run/usbmuxd`，
  也不和系统自带的 `extra/usbmuxd` 服务打架。客户端由 `USBMUXD_SOCKET_ADDRESS=<socket 路径>` 指过来
  （`s2a-devpush` 经 `idevice::usbmuxd::UsbmuxdAddr::from_env_var` 读这一条）。

## 构建（`launchers/linux/build_portable.sh` 里自动做）

```sh
curl -LO https://github.com/libimobiledevice/usbmuxd/releases/download/1.1.1/usbmuxd-1.1.1.tar.bz2
tar xjf usbmuxd-1.1.1.tar.bz2
patch -d usbmuxd-1.1.1 -p1 < usbmuxd-1.1.1-socket-path-env.patch
cd usbmuxd-1.1.1
./autogen.sh && ./configure --disable-static --without-udev --without-preflight CFLAGS=-O2
make -j"$(nproc)"
```

产物：`bin/usbmuxd` + `lib/libplist-2.0.so.3` + `lib/libusb-1.0.so.0`（Alma 9 构建，glibc 2.34，和整个随包宿主同一门槛）。

## 运行时

- 启动器检测 `/var/run/usbmuxd` 可用就用系统的；否则用随包这份在私有目录起（`-f`，日志进 `<私有目录>/logs/usbmuxd.log`，
  libusb hotplug 自动发现之后插上的手机）。
- 首次装机若因权限看不到设备：用 `pkexec` 把 `99-raynex-usbmuxd.rules` 装到 `/etc/udev/rules.d/` 并
  `udevadm control --reload-rules && udevadm trigger`（一次管理员授权；之后不再要）。
- 不需要发行版的 `usbmuxd` 包；出包本身完全用不到它。
