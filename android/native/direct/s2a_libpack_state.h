// 公开图形接口（平台壳可包含，tools/layer_edge.py PUBLIC_GFX）：资源根（<revision>）下出包预编库和本版合不合。
//   App 扫库（bridge.cpp NativeBridge.libraryState → GameLibrary 标「需更新」）只要这一个判断，不碰库内部结构；
//   判据与引擎开库同一处（libpack_vk.c s2a_libpack_open_root），不各写一份。
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

enum {
    S2A_LIBPACK_ROOT_BAD = -1,   // 本版目录里的容器坏（lp_open 已报红）
    S2A_LIBPACK_ROOT_NONE = 0,   // 包里没有任何预编库（包本来就不带这一层）
    S2A_LIBPACK_ROOT_OPEN = 1,   // 本版链号的库开着
    S2A_LIBPACK_ROOT_STALE = 2,  // 本版的不在，但有别的链号的库：包要重新出（不阻断，照样能现编着玩）
};
// 返回上面的 S2A_LIBPACK_ROOT_*；只判不留句柄
int s2a_libpack_root_state(const char *root);

#ifdef __cplusplus
}
#endif
