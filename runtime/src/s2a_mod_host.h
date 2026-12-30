// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// B1 通用宿主模块装载器（与游戏无关）：只负责模块描述符校验、站点核对/安装调用、运行态下的帧通知与受控纯函数调用、
// 卸装（停新回调、等在途退出、调用模块卸载）与代次计数。宿主不含任何游戏偏移、标题或调用表；
// 没有登记且通过匹配/站点核对/模块自身安装的模块时，帧通知与调用都不产生回调（由模块在 install 里自行检查配置/补丁）。
#ifndef S2A_MOD_HOST_H
#define S2A_MOD_HOST_H

#include <stddef.h>
#include <stdint.h>

#define S2A_MOD_API_VERSION 2u
#define S2A_MOD_MAX 4
#define S2A_MOD_ID_MAX 48
#define S2A_MOD_WHY_MAX 160

typedef struct s2a_mod_mem {
    uint64_t main_base, main_size;
    uint64_t win_base, win_size;
    // 仅启动期显式申请的模块持有两页独占空间。入口改写限主程序代码段封为 RX 之前。
    uint64_t workspace, workspace_size, text_size;
    int (*in_window)(const struct s2a_mod_mem *m, uint64_t addr, size_t n);
    int (*read)(const struct s2a_mod_mem *m, uint64_t addr, void *out, size_t n);
    int (*write)(const struct s2a_mod_mem *m, uint64_t addr, const void *in, size_t n);
} s2a_mod_mem;

typedef struct s2a_mod_desc {
    uint32_t api_version;
    const char *id;             // 模块标识
    const char *program_id;     // 目标程序号（仅描述）
    const char *game_version;   // 目标版本（仅描述）
    const char *build_id;       // 目标构建 ID（仅描述）
    const char *platform;       // 平台（仅描述）
    int (*match)(const char *build_id, const char *program_id, const char *version);   // 1 = 匹配
    int (*sites_verify)(const s2a_mod_mem *mem, char *why, size_t cap);   // 只读核对，0 = 通过
    int (*install)(const s2a_mod_mem *mem, char *why, size_t cap);        // 0 = 已安装运行
    void (*uninstall)(void);
    void (*frame)(uint64_t frame_no);
    uint64_t (*call3)(uint64_t a, uint64_t b, uint64_t c);
} s2a_mod_desc;

// 默认内存视图：读写只在 [win_base, win_base+win_size) 内，越界返回 0（读指针安全）。
void s2a_mod_mem_view_init(s2a_mod_mem *m, uint64_t main_base, uint64_t main_size, uint64_t win_base, uint64_t win_size);

void s2a_mod_host_reset(void);
// 装载：描述符 → 匹配 → 站点只读核对（一次）→ install。why 填失败原因。返回 1 = 已进入运行态。
int s2a_mod_host_load(const s2a_mod_desc *d, const char *build_id, const char *program_id, const char *version,
                      const s2a_mod_mem *mem, char *why, size_t cap);
// 卸载：先拒绝新回调（回调内重入调用返回 0），等在途回调退出，再调模块卸载。返回 1 成功，0 未装/在回调内。
int s2a_mod_host_unload(const char *id);
int s2a_mod_host_installed_count(void);
int s2a_mod_host_is_installed(const char *id);
uint32_t s2a_mod_host_generation(void);        // 每次成功装载递增
uint64_t s2a_mod_host_frame_no(void);          // 实际派发的帧通知计数（没有模块时为 0）
void s2a_mod_host_frame(void);                 // 帧通知：只派发给当前运行态模块
uint64_t s2a_mod_host_call3(const char *id, uint64_t a, uint64_t b, uint64_t c);
// API v2 的可选扩展。动态模块可导出 s2a_mod_filter_buttons_v1，输入线程在
// 一号手柄合并后调用。仅处理 ControllerKeys 位图，不能从这里访问游戏对象。
typedef uint64_t (*s2a_mod_button_filter)(uint64_t buttons);
uint64_t s2a_mod_host_buttons(uint64_t buttons);
const char *s2a_mod_host_last_why(void);

// D1 平台库后缀：Apple 用 .dylib，其余 POSIX（Linux / Android）用 .so；测试可用 -DS2A_MOD_LIB_SUFFIX 覆盖。
// 返回 1 = 文件名带本平台的共享库后缀。
int s2a_mod_lib_suffix_ok(const char *name);
const char *s2a_mod_lib_suffix(void);

// 宿主启动入口：按 S2A_MOD_PATH / S2A_MOD_DIR（缺省扫 docs/mods/ 下本平台后缀的库）发现并装载模块；
// 无模块/路径无效时零装载、零回调。Apple / Linux / Android 都走 dlopen；其它平台是空实现（可编译）。
void s2a_mod_host_boot(void);
void s2a_mod_host_preseal(uint64_t main_base, uint64_t main_size, uint64_t text_size,
                          uint64_t workspace, uint64_t size);

#endif
