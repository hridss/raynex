// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
//
// 合成 main 先核对站点，再用独立进程核对安装路径。配置缓存与网络均不跨用例共享。
// 用法：sites_verify_fixture <botw_coop.dylib> <manifest.json>
// 退出 0 = 全部符合预期；任何一条不符以非零退出并打印 FAIL 行。
#include <arpa/inet.h>
#include <unistd.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#if defined(__APPLE__)
#include <dlfcn.h>
#endif

#include "s2a_mod_host.h"
#include "sites.h"

#define MAIN_SPAN 0x6000000ull
#define WIN_PAD 0x2000000ull
#define WIN_OFF 0x200000ull

static unsigned char *g_map;   // 窗口起点：win_base
static uint64_t g_win;         // win_base
static s2a_mod_mem g_mem;

static int fill(void *dst, size_t n) { memset(dst, 0x5a, n); return 1; }

// 站点偏移是相对 main 的：main 段从窗口偏移 WIN_OFF 起
static void put32(uint64_t a, uint32_t w) { memcpy((void *)(uintptr_t)(g_win + WIN_OFF + a), &w, 4); }
static void put64(uint64_t a, uint64_t v) { memcpy((void *)(uintptr_t)(g_win + WIN_OFF + a), &v, 8); }

// 按 adapter.c 的 g_botw_sites 同口径填：有参考首字的写字、只核可读的填任意可执行/可读字节、数据槽填 0、
// 字符串写原文。表在 adapter.c 内（static），这里按 sites.h 逐个填，两边一致性由 sites 覆盖单测核。
static void seed_sites(void) {
    put32(BOTW_VFR_OFF, BOTW_VFR_ORIG);
    put32(A_CREATE_NOW, 0xa9be7bfdu);
    put32(A_PARAMS_INIT, 0x52801882u);
    put32(A_PARAMS_ADD, 0x79c00408u);
    put32(A_MATERIAL_GROUPS, 0xb9403828u);
    put32(A_PLAY_AS, 0xf9406c08u);
    put32(A_DELETE_ACTOR, 0xa9bb7bfdu);
    put32(A_EQUIP_GET, 0xa9bd7bfdu);
    put32(A_BYML_GET_U32, 0xd10103ffu);
    put32(A_ACTOR_TYPE, 0xa9bf7bfdu);
    // 只核可读的函数站点：一句 ret 足够
    const uint64_t fns[] = {A_CURRENT_AS, A_FIRE_IGNITE, A_FIRE_EXTINGUISH, A_SET_OUT_SIGNAL, A_RB_SET_LINVEL,
                            A_RB_SET_FIXED, A_ELEMARROW_START, A_ELEMARROW_DAMAGE, A_HANDLE_RELEASE, A_POUCH_ADD,
                            A_POUCH_REMOVE1, A_TREE_AI, A_TREE_FELL, A_BONE_MTX, A_AS_RES_CTX, A_STOP_AS, A_AS_SYNC_LAYER,
                            A_AS_SET_FRAME, A_XLINK_EVENT, A_FX_KILL, A_RB_SET_TRANSFORM, A_GDT_SET_BOOL,
                            A_EVT_META_CTOR, A_EVT_META_NAMES, A_EVT_META_DTOR, A_EVT_CALL, A_EVT_PARAM_STR,
                            A_EVT_PARAM_BOOL, A_MAP_PANE, A_RAY_CTOR, A_RAY_LAYERS_WORLD, A_RAY_SET_SEG,
                            A_RAY_CAST, A_RAY_HIT_POS, A_RAY_DTOR, A_WARP_EVENT};
    for (unsigned i = 0; i < sizeof fns / sizeof fns[0]; i++) put32(fns[i], 0xd65f03c0u);
    // 数据槽：creator / heap / vtable / 管理器指针——值落窗口内，指针槽指向 main 段内
    put64(BOTW_PINFO_OFF, g_win + WIN_OFF + 0x1000);
    const uint64_t slots[] = {A_CREATOR_SLOT, A_HEAPS_SLOT, A_PARAMS_VT_SLOT, A_SAFESTRING_VT_SLOT,
                             A_MATERIAL_GROUPS_ARG, A_AS_SET_FRAME_ARG, A_MAPICON_MGR, A_MAP_TYPE, A_MAP_NAME, A_EVENT_MGR,
                             A_GDT_MGR, A_SCREEN_MGR, A_APP_MAP_VT};
    for (unsigned i = 0; i < sizeof slots / sizeof slots[0]; i++) put64(slots[i], g_win + WIN_OFF + 0x2000 + 8 * i);
    put64(A_SAFESTRING_VT, g_win + WIN_OFF + 0x3000);
    put32(A_PAUSE_STATE, 0);
    memcpy((void *)(uintptr_t)(g_win + WIN_OFF + A_KEY_POS), "@P", 2);
    memcpy((void *)(uintptr_t)(g_win + WIN_OFF + A_STR_HASHID), "HashId", 6);
    memcpy((void *)(uintptr_t)(g_win + WIN_OFF + A_EMPTY_STR), "\0", 1);
}

// 由内核选空闲端口，直接检查插件实际持有的 UDP 套接字以及卸载后的可重绑性。
static uint16_t port;
static int port_available(void) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return 0;
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = port};
    socklen_t n = sizeof addr;
    int ok = !bind(fd, (struct sockaddr *)&addr, n) && !getsockname(fd, (struct sockaddr *)&addr, &n);
    if (ok) port = addr.sin_port;
    close(fd);
    return ok;
}

static int network_instances(void) {
    int count = 0;
    for (int fd = 0; fd < getdtablesize(); ++fd) {
        struct sockaddr_in addr;
        socklen_t n = sizeof addr;
        if (!getsockname(fd, (struct sockaddr *)&addr, &n) && addr.sin_family == AF_INET && addr.sin_port == port)
            count++;
    }
    return count;
}

// 与宿主缺省视图同口径（只在窗口内读写；这里只需要 read）
static int fx_in_window(const s2a_mod_mem *m, uint64_t addr, size_t n) {
    return m && n && addr >= m->win_base && addr + n > addr && addr + n <= m->win_base + m->win_size;
}
static uint64_t unreadable_slot;
static int fx_read(const s2a_mod_mem *m, uint64_t addr, void *out, size_t n) {
    if (!m || !out || !fx_in_window(m, addr, n)) return 0;
    if (unreadable_slot && addr == m->main_base + unreadable_slot && n == sizeof(uint64_t)) return 0;
    memcpy(out, (const void *)(uintptr_t)addr, n);
    return 1;
}

static int fx_write(const s2a_mod_mem *m, uint64_t addr, const void *in, size_t n) {
    if (!fx_in_window(m, addr, n)) return 0;
    memcpy((void *)(uintptr_t)addr, in, n);
    return 1;
}

static const s2a_mod_desc *desc_of(void *h) {
    const s2a_mod_desc *(*f)(void) = (const s2a_mod_desc *(*)(void))dlsym(h, "s2a_mod_module_desc");
    return f ? f() : NULL;
}

static int verify(const s2a_mod_desc *d, char *why) {
    why[0] = 0;
    return d->sites_verify(&g_mem, why, S2A_MOD_WHY_MAX);
}

static char last_why[S2A_MOD_WHY_MAX];
// 核对通过 = 进入 install（未配置联机），why 是「未配置联机」；否则 why 指出站点
static int pass(const s2a_mod_desc *d) {
    if (verify(d, last_why) != 0) return 0;
    return d->install(&g_mem, last_why, S2A_MOD_WHY_MAX) != 0 && strstr(last_why, "未配置联机") != NULL;
}

// sites.h 里所有 #define 名字 → 值（只用核对需要的那些：A_* 与 BOTW_* 站点）
static const struct {
    const char *name;
    uint64_t v;
} k_defs[] = {
#define X(n) {#n, (uint64_t)(n)},
    X(A_CREATE_NOW) X(A_PARAMS_INIT) X(A_PARAMS_ADD) X(A_MATERIAL_GROUPS) X(A_PLAY_AS) X(A_DELETE_ACTOR) X(A_EQUIP_GET)
    X(A_BYML_GET_U32) X(A_ACTOR_TYPE) X(A_CURRENT_AS) X(A_HANDLE_RELEASE) X(A_SAFESTRING_VT) X(A_STR_HASHID)
    X(A_PAUSE_STATE) X(A_POUCH_MGR) X(A_POUCH_ADD) X(A_POUCH_REMOVE1) X(A_TREE_AI) X(A_TREE_FELL) X(A_BONE_MTX)
    X(A_AS_RES_CTX) X(A_STOP_AS) X(A_AS_SYNC_LAYER) X(A_AS_SET_FRAME) X(A_AS_SET_FRAME_ARG) X(A_XLINK_EVENT)
    X(A_FX_KILL) X(A_MAPICON_MGR) X(A_MAP_TYPE) X(A_MAP_NAME) X(A_RB_SET_TRANSFORM) X(A_EVENT_MGR) X(A_GDT_MGR) X(A_GDT_SET_BOOL)
    X(A_SCREEN_MGR) X(A_APP_MAP_VT) X(A_MAP_PANE) X(A_WARP_EVENT)
    X(A_RAY_CTOR) X(A_RAY_LAYERS_WORLD) X(A_RAY_SET_SEG) X(A_RAY_CAST) X(A_RAY_HIT_POS) X(A_RAY_DTOR)
    X(A_EVT_META_CTOR) X(A_EVT_META_NAMES) X(A_EVT_META_DTOR) X(A_EVT_CALL) X(A_EVT_PARAM_STR) X(A_EVT_PARAM_BOOL)
    X(A_EMPTY_STR) X(A_PARAMS_VT_SLOT) X(A_SAFESTRING_VT_SLOT) X(A_CREATOR_SLOT) X(A_HEAPS_SLOT)
    X(A_KEY_POS) X(A_MATERIAL_GROUPS_ARG) X(A_FIRE_IGNITE) X(A_FIRE_EXTINGUISH) X(A_SET_OUT_SIGNAL) X(A_RB_SET_LINVEL)
    X(A_RB_SET_FIXED) X(A_ELEMARROW_START) X(A_ELEMARROW_DAMAGE)
#undef X
};

static int manifest_check(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "FAIL: 打不开 %s\n", path);
        return 1;
    }
    static char buf[1 << 20];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    int bad = 0, matched = 0;
    printf("ok   A_EMPTY_STR 是空 cstring 站点（首字节 0，核对在 sites_verify 里单独做）\n");
    if (!strstr(buf, "\"name\": \"A_EMPTY_STR\"") || !strstr(strstr(buf, "\"name\": \"A_EMPTY_STR\""), "\"op\": \"data\"")) {
        printf("FAIL manifest 缺 A_EMPTY_STR 或不是 op=data\n");
        bad++;
    }
    for (unsigned i = 0; i < sizeof k_defs / sizeof k_defs[0]; i++) {
        for (unsigned j = 0; j < i; j++) {
            if (!strcmp(k_defs[i].name, k_defs[j].name)) {
                printf("FAIL 夹具重复站点 %s\n", k_defs[i].name);
                return 1;
            }
        }
        char pat[96];
        snprintf(pat, sizeof pat, "\"name\": \"%s\"", k_defs[i].name);
        char *p = strstr(buf, pat);
        if (!p) {
            printf("FAIL manifest 缺站点 %s\n", k_defs[i].name);
            bad++;
            continue;
        }
        if (strstr(p + strlen(pat), pat)) {
            printf("FAIL manifest 重复站点 %s\n", k_defs[i].name);
            bad++;
            continue;
        }
        char *end = strchr(p, '}');
        char *off = strstr(p, "\"offset\": \"");
        if (!end || !off || off >= end) {
            printf("FAIL %s 没有 offset\n", k_defs[i].name);
            bad++;
            continue;
        }
        if (k_defs[i].v == A_MAPICON_MGR || k_defs[i].v == A_SCREEN_MGR || k_defs[i].v == A_APP_MAP_VT) {
            char *op = strstr(p, "\"op\": \"data-slot\"");
            if (!op || op >= end) {
                printf("FAIL %s 不是 data-slot\n", k_defs[i].name);
                bad++;
                continue;
            }
        }
        unsigned long long v = strtoull(off + strlen("\"offset\": \""), NULL, 16);
        if (v != k_defs[i].v) {
            printf("FAIL %s offset %#llx != sites.h %#llx\n", k_defs[i].name, v, (unsigned long long)k_defs[i].v);
            bad++;
            continue;
        }
        char *line_end = off;
        while (*line_end && *line_end != '\n') line_end++;
        char line[256];
        size_t ln = (size_t)(line_end - off);
        if (ln >= sizeof line) ln = sizeof line - 1;
        memcpy(line, off, ln);
        line[ln] = 0;
        if (strstr(line, "\"op\": \"call\"")) {
            printf("FAIL %s 是函数入口却标成 op=call（应为 exec-readable）\n", k_defs[i].name);
            bad++;
            continue;
        }
        matched++;
    }
    printf(bad ? "FAIL manifest：%d 项不符\n" : "ok   manifest 与 sites.h 一致（%d 个不同的核对站点）\n", bad ? bad : matched);
    return bad ? 1 : 0;
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s <botw_coop.dylib> <manifest.json>\n", argv[0]);
        return 2;
    }
    if (manifest_check(argv[2])) return 1;
    void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        fprintf(stderr, "dlopen: %s\n", dlerror());
        return 2;
    }
    const s2a_mod_desc *d = desc_of(h);
    uint64_t (*buttons)(uint64_t) = dlsym(h, "s2a_mod_filter_buttons_v1");
    if (!buttons || buttons(0x100000001ull) != 0x100000001ull) {
        fprintf(stderr, "FAIL M4 缺少主手柄输入入口或无目标时误吞按键\n");
        return 1;
    }
    if (!d || d->api_version != S2A_MOD_API_VERSION || !d->sites_verify || !d->install || !d->uninstall) {
        fprintf(stderr, "FAIL: module descriptor missing sites_verify/install\n");
        return 1;
    }
    // 「未配置联机」由配置层判定：既有环境变量也有 docs/coop.ini；夹具把两个入口都改成必定「未配置」。
    setenv("S2A_COOP_PEER", "", 1);
    unsetenv("S2A_COOP_ENABLED");
    unsetenv("S2A_COOP_CODE");
    setenv("S2A_COOP_CONFIG", "/nonexistent/fixture", 1);
    setenv("S2A_DOCS", "/nonexistent/sites-verify", 1);
    const uint64_t want = MAIN_SPAN + 2 * WIN_PAD;
    // 「未配置联机」判定：适配层读 docs 目录下的 coop.ini（S2A_DOCS 有就用它）。夹具用空目录，
    // 不从开发机的 ~/Documents 读到真的联机配置。
    setenv("S2A_DOCS", "/nonexistent/s2a-botw-sites", 1);   // docs 根不存在：配置层按「未配置」处理
    g_map = (unsigned char *)mmap(NULL, want, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (g_map == MAP_FAILED) {
        fprintf(stderr, "FAIL: mmap\n");
        return 1;
    }
    memset(g_map, 0xcc, want);
    g_win = (uint64_t)(uintptr_t)g_map + WIN_PAD;
    memset(&g_mem, 0, sizeof g_mem);
    g_mem.main_base = g_win + WIN_OFF;
    g_mem.main_size = MAIN_SPAN;
    g_mem.win_base = g_win;
    g_mem.win_size = want;
    g_mem.in_window = fx_in_window;
    g_mem.read = fx_read;
    seed_sites();
    int bad = 0, checks = 0;
#define CHECK(cond, msg)                                                           \
    do {                                                                           \
        checks++;                                                                  \
        if (cond) printf("ok   %s\n", msg);                                        \
        else printf("FAIL %s（why：%s）\n", msg, last_why), bad++;                  \
    } while (0)
    if (!port_available()) return 1;
    char port_text[8];
    snprintf(port_text, sizeof port_text, "%u", ntohs(port));
    setenv("S2A_COOP_PORT", port_text, 1);
    if (argc == 4) {
        // 与旧 Mac 包相同，入口保留原指令。只允许使用宿主显式交付的页。
        setenv("S2A_COOP_PEER", "127.0.0.1:47000", 1);
        setenv("S2A_COOP_CODE", "fixture", 1);
        g_mem.main_size = 34ull << 20;
        g_mem.win_size = WIN_OFF + (56ull << 20);
        uint32_t *entry = (uint32_t *)(uintptr_t)(g_mem.main_base + BOTW_VFR_OFF);
        CHECK(!verify(d, last_why), "旧包站点通过");
        CHECK(d->install(&g_mem, last_why, sizeof last_why) != 0 && *entry == BOTW_VFR_ORIG, "未分配页不能报告成功");
        g_mem.write = fx_write;
        g_mem.text_size = BOTW_VFR_OFF + 4;
        g_mem.workspace_size = 0x8000;
        g_mem.workspace = g_mem.main_base;
        CHECK(d->install(&g_mem, last_why, sizeof last_why) != 0 && *entry == BOTW_VFR_ORIG, "工作区重叠时保留原入口");
        CHECK(port_available(), "失败的安装未占用端口");
        g_mem.workspace = g_win;
        CHECK(d->install(&g_mem, last_why, sizeof last_why) == 0, "联机入口安装成功");
        CHECK((*entry >> 26) == 5 && (uintptr_t)entry + ((int32_t)(*entry << 6) >> 4) == g_win, "分支指向实际分配的跳板");
        CHECK(network_instances() == 1, "安装后只有一个网络实例");
        d->uninstall();
        CHECK(network_instances() == 0 && port_available(), "卸载后端口可重新绑定");
        munmap(g_map, want);
        return bad != 0;
    }
    CHECK(pass(d), "正例：全部站点核对通过（进入安装判定：未配置联机）");
    {   // 真机主程序映像约 50 MB：跳板 / 临时页在映像之后的保留页里；宿主报这个大小也要通过（按可读核）
        uint64_t keep = g_mem.main_size;
        g_mem.main_size = 0x3200000ull;
        CHECK(pass(d), "正例：主程序映像 50 MB照常通过");
        g_mem.main_size = keep;
    }
    put32(BOTW_VFR_OFF, 0xd503201fu);
    CHECK(!pass(d), "反例：VFR 首字与原指令不符 → 拒绝");
    put32(BOTW_VFR_OFF, BOTW_VFR_ORIG);
    put32(A_CREATE_NOW, 0);
    CHECK(!pass(d), "反例：A_CREATE_NOW 首字不符 → 拒绝");
    put32(A_CREATE_NOW, 0xa9be7bfdu);
    // PlayerInfo 指针值为 0（起局时还没建）也照常通过：这一项不在安装核对里（由运行时核）
    put64(BOTW_PINFO_OFF, 0);
    CHECK(pass(d), "正例：PlayerInfo 还没建（指针 0）照常通过");
    put64(BOTW_PINFO_OFF, g_win + WIN_OFF + 0x1000);
    put64(A_MAPICON_MGR, 0);
    put64(A_SCREEN_MGR, 0);
    CHECK(pass(d), "正例：图标和屏幕管理器未创建（指针 0），数据槽仍可读");
    unreadable_slot = A_MAPICON_MGR;
    CHECK(verify(d, last_why) && strstr(last_why, "A_MAPICON_MGR"), "反例：A_MAPICON_MGR 八字节不可读 → 具名拒绝");
    unreadable_slot = A_SCREEN_MGR;
    CHECK(verify(d, last_why) && strstr(last_why, "A_SCREEN_MGR"), "反例：屏幕管理器槽不可读 → 具名拒绝");
    unreadable_slot = A_APP_MAP_VT;
    CHECK(verify(d, last_why) && strstr(last_why, "A_APP_MAP_VT"), "反例：大地图虚表不可读 → 具名拒绝");
    unreadable_slot = 0;
    uint64_t keep = g_mem.win_size;
    memset((void *)(uintptr_t)(g_win + WIN_OFF + A_STR_HASHID), 0, 6);
    CHECK(!pass(d), "反例：字符串站点 \"HashId\" 内容不符 → 拒绝");
    memcpy((void *)(uintptr_t)(g_win + WIN_OFF + A_STR_HASHID), "HashId", 6);
    g_mem.win_size = WIN_OFF + BOTW_VFR_OFF;
    CHECK(!pass(d), "反例：入口超出窗口 → 拒绝");
    g_mem.win_size = keep;
    CHECK(!network_instances() && port_available(), "未配置联机不占用端口");
    if (bad) printf("FAIL: %d 条不符\n", bad);
    else printf("PASS: 站点核对正例 + 反例共 %d 条\n", checks);
    munmap(g_map, want);
    dlclose(h);
    return bad ? 1 : 0;
}
