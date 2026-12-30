// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#include "s2a_mod_host.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "s2a_docs.h"
// D1 共享库与 dlopen：Apple / Linux / Android 都可用；其它平台保留空实现，只要求能编译。
// 宏可由构建覆盖（单测用 -DS2A_MOD_HOST_HAVE_DLOPEN=0 编出「非 Apple 空实现」这一支）。
#ifndef S2A_MOD_HOST_HAVE_DLOPEN
#if defined(__APPLE__) || defined(__linux__) || defined(__ANDROID__) || defined(__unix__)
#define S2A_MOD_HOST_HAVE_DLOPEN 1
#include <dlfcn.h>
#else
#define S2A_MOD_HOST_HAVE_DLOPEN 0
#endif
#else
#if S2A_MOD_HOST_HAVE_DLOPEN
#include <dlfcn.h>
#endif
#endif

#ifndef S2A_MOD_LIB_SUFFIX
#if defined(__APPLE__)
#define S2A_MOD_LIB_SUFFIX ".dylib"
#else
#define S2A_MOD_LIB_SUFFIX ".so"
#endif
#endif

const char *s2a_mod_lib_suffix(void) { return S2A_MOD_LIB_SUFFIX; }

int s2a_mod_lib_suffix_ok(const char *name) {
    if (!name) return 0;
    size_t n = strlen(name), m = strlen(S2A_MOD_LIB_SUFFIX);
    return n > m && !strcmp(name + n - m, S2A_MOD_LIB_SUFFIX);
}

// 平台符号弱兜底：单测只链装载器时用；正式宿主提供强定义。
__attribute__((weak)) const char *s2a_main_build_id(void) { return ""; }
__attribute__((weak)) uint64_t s2a_main_size(void) { return 0; }   // 主程序映像大小（loader.c 强定义；只链装载器的单测按 0）
__attribute__((weak)) uint64_t s2a_main_base(void) { return 0; }
__attribute__((weak)) int s2a_window_ok(void) { return 0; }
__attribute__((weak)) void s2a_window_get(uint64_t *base, uint64_t *size) {
    if (base) *base = 0;
    if (size) *size = 0;
}
__attribute__((weak)) uint64_t s2a_npdm_program_id(void) { return 0; }

typedef struct {
    int used;
    const s2a_mod_desc *d;
    uint32_t gen;
} mod_slot;

static mod_slot g_slots[S2A_MOD_MAX];
// 输入采样和模块卸载并发。单独发布回调，不让输入线程读取正在拆除的描述符。
static s2a_mod_button_filter g_buttons[S2A_MOD_MAX];
static uint32_t g_gen;
static uint64_t g_frame_no;
static int g_in_flight;
static char g_why[S2A_MOD_WHY_MAX];
static _Thread_local int g_in_cb;

static int default_in_window(const s2a_mod_mem *m, uint64_t addr, size_t n) {
    if (!m || !n || addr < m->win_base) return 0;
    uint64_t end = addr + n;
    if (end < addr) return 0;
    return end <= m->win_base + m->win_size;
}

static int default_read(const s2a_mod_mem *m, uint64_t addr, void *out, size_t n) {
    if (!m || !out || !default_in_window(m, addr, n)) return 0;
    memcpy(out, (const void *)(uintptr_t)addr, n);
    return 1;
}

static int default_write(const s2a_mod_mem *m, uint64_t addr, const void *in, size_t n) {
    if (!m || !in || !default_in_window(m, addr, n)) return 0;
    memcpy((void *)(uintptr_t)addr, in, n);
    return 1;
}

void s2a_mod_mem_view_init(s2a_mod_mem *m, uint64_t main_base, uint64_t main_size, uint64_t win_base, uint64_t win_size) {
    if (!m) return;
    memset(m, 0, sizeof *m);
    m->main_base = main_base;
    m->main_size = main_size;
    m->win_base = win_base;
    m->win_size = win_size;
    m->in_window = default_in_window;
    m->read = default_read;
    m->write = default_write;
}

void s2a_mod_host_reset(void) {
    for (int i = 0; i < S2A_MOD_MAX; i++) __atomic_store_n(&g_buttons[i], NULL, __ATOMIC_SEQ_CST);
    memset(g_slots, 0, sizeof g_slots);
    g_gen = 0;
    g_frame_no = 0;
    g_in_flight = 0;
    g_in_cb = 0;
    g_why[0] = 0;
}

static void set_why(const char *s) {
    snprintf(g_why, sizeof g_why, "%s", s ? s : "");
}

const char *s2a_mod_host_last_why(void) { return g_why; }

int s2a_mod_host_load(const s2a_mod_desc *d, const char *build_id, const char *program_id, const char *version,
                      const s2a_mod_mem *mem, char *why, size_t cap) {
    char local[S2A_MOD_WHY_MAX];
    local[0] = 0;
    if (!d || !d->id || !*d->id || strlen(d->id) >= S2A_MOD_ID_MAX || d->api_version != S2A_MOD_API_VERSION || !mem ||
        !mem->in_window || !mem->read || !mem->write) {
        set_why("模块描述符不完整或 API 版本不符");
        goto fail;
    }
    if (s2a_mod_host_is_installed(d->id)) {
        set_why("模块已装载");
        goto fail;
    }
    int slot = -1;
    for (int i = 0; i < S2A_MOD_MAX; i++)
        if (!g_slots[i].used) { slot = i; break; }
    if (slot < 0) {
        set_why("模块槽已满");
        goto fail;
    }
    if (!d->match || !d->match(build_id ? build_id : "", program_id ? program_id : "", version ? version : "")) {
        set_why("构建或程序号不匹配");
        goto fail;
    }
    if (!d->sites_verify || !d->install) {
        set_why("模块缺少站点核对或安装入口");
        goto fail;
    }
    if (d->sites_verify(mem, local, sizeof local) != 0) {
        if (!local[0]) snprintf(local, sizeof local, "站点核对失败");
        goto fail;
    }
    if (d->install(mem, local, sizeof local) != 0) {
        if (!local[0]) snprintf(local, sizeof local, "模块安装失败");
        goto fail;
    }
    g_slots[slot].used = 1;
    g_slots[slot].d = d;
    g_slots[slot].gen = ++g_gen;
    set_why("");
    if (why && cap) why[0] = 0;
    return 1;
fail:
    set_why(local[0] ? local : g_why);
    if (why && cap) snprintf(why, cap, "%s", g_why);
    return 0;
}

static mod_slot *find_slot(const char *id) {
    if (!id) return NULL;
    for (int i = 0; i < S2A_MOD_MAX; i++)
        if (g_slots[i].used && !strcmp(g_slots[i].d->id, id)) return &g_slots[i];
    return NULL;
}

int s2a_mod_host_unload(const char *id) {
    if (g_in_cb) {   // 回调里不能同步卸装自己（拒绝新回调后在途会互相等待）
        set_why("回调中不能卸载模块");
        return 0;
    }
    mod_slot *s = find_slot(id);
    if (!s) {
        set_why("模块未装载");
        return 0;
    }
    const s2a_mod_desc *d = s->d;
    __atomic_store_n(&g_buttons[s - g_slots], NULL, __ATOMIC_SEQ_CST);
    s->used = 2;   // 停止新回调，等待在途
    while (__atomic_load_n(&g_in_flight, __ATOMIC_SEQ_CST) > 0) {
    }
    if (d->uninstall) d->uninstall();
    memset(s, 0, sizeof *s);
    g_gen++;
    set_why("");
    return 1;
}

int s2a_mod_host_installed_count(void) {
    int n = 0;
    for (int i = 0; i < S2A_MOD_MAX; i++)
        if (g_slots[i].used == 1) n++;
    return n;
}

int s2a_mod_host_is_installed(const char *id) {
    mod_slot *s = find_slot(id);
    return s && s->used == 1;
}

uint32_t s2a_mod_host_generation(void) { return g_gen; }
uint64_t s2a_mod_host_frame_no(void) { return g_frame_no; }

__attribute__((visibility("default"), used))
uint64_t s2a_mod_host_buttons(uint64_t buttons) {
    for (int i = 0; i < S2A_MOD_MAX; ++i) {
        if (!__atomic_load_n(&g_buttons[i], __ATOMIC_RELAXED)) continue;
        __atomic_add_fetch(&g_in_flight, 1, __ATOMIC_SEQ_CST);
        s2a_mod_button_filter filter = __atomic_load_n(&g_buttons[i], __ATOMIC_SEQ_CST);
        if (filter) {
            g_in_cb++;
            buttons = filter(buttons);
            g_in_cb--;
        }
        __atomic_sub_fetch(&g_in_flight, 1, __ATOMIC_SEQ_CST);
    }
    return buttons;
}

void s2a_mod_host_frame(void) {
    for (int i = 0; i < S2A_MOD_MAX; i++) {
        mod_slot *s = &g_slots[i];
        if (s->used != 1) continue;
        __atomic_add_fetch(&g_in_flight, 1, __ATOMIC_ACQ_REL);
        g_in_cb++;
        if (s->used == 1 && s->d->frame) {
            g_frame_no++;
            s->d->frame(g_frame_no);
        }
        g_in_cb--;
        __atomic_sub_fetch(&g_in_flight, 1, __ATOMIC_ACQ_REL);
    }
}

// 宿主启动：从 S2A_MOD_PATH 或 docs/mods/<id>.dylib 装载独立社区 Mod 共享库；没有库/不匹配/未启用时零回调。
// 模块自带站点、适配与配置检查，通用宿主只提供内存视图并派发帧通知/受控调用。
#if S2A_MOD_HOST_HAVE_DLOPEN
static int mod_boot_try(const char *path, const char *build_id, const char *prog, const s2a_mod_mem *mem) {
    void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        const char *le = dlerror();
        set_why(le ? le : "dlopen 失败");   // 模块本身缺符号 / 架构不符：起点就在这一行
        return 0;
    }
    const s2a_mod_desc *(*get)(void) = (const s2a_mod_desc *(*)(void))dlsym(h, "s2a_mod_module_desc");
    if (!get) {
        dlclose(h);
        return 0;
    }
    const s2a_mod_desc *d = get();
    char why[S2A_MOD_WHY_MAX] = {0};
    if (!d || !s2a_mod_host_load(d, build_id, prog, "", mem, why, sizeof why)) {
        if (why[0]) set_why(why);
        dlclose(h);
        return 0;
    }
    s2a_mod_button_filter filter = (s2a_mod_button_filter)dlsym(h, "s2a_mod_filter_buttons_v1");
    if (filter) __atomic_store_n(&g_buttons[find_slot(d->id) - g_slots], filter, __ATOMIC_SEQ_CST);
    return 1;   // 模块已进入运行态：保留 handle
}

static int mod_boot_scan_dir(const char *dir, const char *build_id, const char *prog, const s2a_mod_mem *mem) {
    DIR *dp = opendir(dir);
    if (!dp) return 0;
    int ok = 0;
    struct dirent *de;
    while (!ok && (de = readdir(dp))) {
        const char *nm = de->d_name;
        if (!s2a_mod_lib_suffix_ok(nm)) continue;
        char path[1600];
        if (snprintf(path, sizeof path, "%s/%s", dir, nm) >= (int)sizeof path) continue;
        ok = mod_boot_try(path, build_id, prog, mem);
    }
    closedir(dp);
    return ok;
}
#endif

// 仅处理显式指定的模块。此时 main 尚未计入 g_nmod，必须使用装载器交付的实际地址。
void s2a_mod_host_preseal(uint64_t main_base, uint64_t main_size, uint64_t text_size,
                          uint64_t workspace, uint64_t size) {
#if S2A_MOD_HOST_HAVE_DLOPEN
    const char *path = getenv("S2A_MOD_PATH");
    if (!path || !*path) return;
    uint64_t wb, ws;
    s2a_window_get(&wb, &ws);
    s2a_mod_mem mem;
    s2a_mod_mem_view_init(&mem, main_base, main_size, wb, ws);
    mem.workspace = workspace;
    mem.workspace_size = size;
    mem.text_size = text_size;
    char prog[32];
    snprintf(prog, sizeof prog, "%016llX", (unsigned long long)s2a_npdm_program_id());
    if (mod_boot_try(path, s2a_main_build_id(), prog, &mem))
        fprintf(stderr, "[s2a] Mod 已装载（gen %u），等待帧回调\n", g_gen);
    else fprintf(stderr, "[s2a] Mod 没装上：%s\n", g_why);
#endif
}

// 宿主启动：按环境/目录发现独立社区 Mod 共享库（通用装载器不认识任何具体 Mod 文件名）。
void s2a_mod_host_boot(void) {
#if S2A_MOD_HOST_HAVE_DLOPEN
    if (!s2a_window_ok()) return;
    uint64_t wb = 0, ws = 0;
    s2a_window_get(&wb, &ws);
    s2a_mod_mem mem;
    s2a_mod_mem_view_init(&mem, s2a_main_base(), s2a_main_size(), wb, ws);   // 主程序映像大小交给模块做结构核对
    char prog[32];
    snprintf(prog, sizeof prog, "%016llX", (unsigned long long)s2a_npdm_program_id());
    const char *build_id = s2a_main_build_id();
    const char *path = getenv("S2A_MOD_PATH");
    if (path && *path) {
        if (getenv("S2A_MOD_PRESEAL")) return;   // 不在只读代码页上重试
        mod_boot_try(path, build_id, prog, &mem);
        return;
    }
    const char *dir = getenv("S2A_MOD_DIR");
    char docs_dir[1200];
    if (!dir || !*dir) {
        char docs[1200];
        docs[0] = 0;
        if (s2a_docs_path(docs, sizeof docs, "mods") >= (int)sizeof docs || !docs[0]) return;
        snprintf(docs_dir, sizeof docs_dir, "%s", docs);
        dir = docs_dir;
    }
    mod_boot_scan_dir(dir, build_id, prog, &mem);
#else
    (void)0;
#endif
}

uint64_t s2a_mod_host_call3(const char *id, uint64_t a, uint64_t b, uint64_t c) {
    mod_slot *s = find_slot(id);
    if (!s || s->used != 1 || !s->d->call3) return 0;
    __atomic_add_fetch(&g_in_flight, 1, __ATOMIC_ACQ_REL);
    g_in_cb++;
    uint64_t r = s->d->call3(a, b, c);
    g_in_cb--;
    __atomic_sub_fetch(&g_in_flight, 1, __ATOMIC_ACQ_REL);
    return r;
}
