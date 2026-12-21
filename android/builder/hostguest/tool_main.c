// 出包期工具宿主（builder guest，glibc Linux）：只跑 Oodle / GLSLC 工具模式——装好改写模块、
// 在游戏主栈上起游戏主线程、按 DM_OODLE_SERVE / DM_OODLE_JOB / DM_GLSLC_JOB 协议做完退出。
// 语义参照 runtime/src/host_main.c 的 host_run 工具段（Mac 宿主同一份逻辑的苹果实现）；
// 这里只保留工具模式需要的段：窗口（vawin 构造期已占）→ 崩溃/退出处理 → 能力清单 → 装模块 →
// NPDM 内存布局 → C# 判定（glibc 载荷没有 C# 服务层，LZ5 / GLSLC 款当场拒绝，走直连缺口黄）。
// 不进 nnMain、不起图形、不起前端。
#include "native.h"
#include "guest_main.h"
#include "s2a_boot.h"
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

uint64_t s2a_mem_init(const char *npdm);
void s2a_boot_mark(const char *stage);
void s2a_crash_install(void);

// 宿主收口（guest_main / session 路径引用；host_main.c 的苹果实现等同语义）：工具宿主做完即退
void s2a_host_shutdown(const char *why) { LOG("工具宿主收口：%s", why); _exit(0); }
// SIGTERM：抽取链取消时进程组被杀，缺省处置即可，装个保底记一行
static void on_term(int sig) { (void)sig; _exit(1); }
static void s2a_term_install(void) { signal(SIGTERM, on_term); }

static char *g_argv[64]; static int g_argc;
static uint64_t g_main_stack_top;
static char *g_module_dir, **g_module_names;
static int g_module_count;
static struct s2a_guest_main_args g_guest_args;

// 模块目录里有随行表（<名>.fixups.tsv）的缺省模块名：main subsdk0…subsdk9 sdk（同 host_main.c）
static int discover_modules(const char *dir, const char **names) {
    static char sub[10][16]; static const char *cand[12];
    int k = 0, n = 0; cand[k++] = "main"; for (int s = 0; s < 10; s++) { snprintf(sub[s], sizeof sub[s], "subsdk%d", s); cand[k++] = sub[s]; } cand[k++] = "sdk";
    for (int c = 0; c < k; c++) { char p[1100]; struct stat st; snprintf(p, sizeof p, "%s/%s.fixups.tsv", dir, cand[c]); if (!stat(p, &st)) names[n++] = cand[c]; }
    return n;
}

static void load_session_modules(void) {
    load_modules(g_module_dir, (const char **)g_module_names, g_module_count);
    void s2a_patch_finish(const char *); s2a_patch_finish(s2a_main_build_id());   // 补丁生效结果写 .applied（诊断口径同 Mac 工具模式）
    char npdm[1100]; snprintf(npdm, sizeof npdm, "%s/main.npdm", g_module_dir);
    g_main_stack_top = s2a_mem_init(npdm);
}

// ---- 解码段预检 ----
// android 槽取法的改写代码把「槽表基址」算成 tpidr_el0-8（bionic_tls）：glibc 线程的
// tpidr_el0-8 不是槽表，解码段里只要执行到一条槽取法 / svc 就是野读。桌面宿主由各自
// 平台运行时兜住这些点；本宿主不兜，预检扫到即拒（退出 3，抽取段按直连缺口打黄）。

// oodle_tool.c 同款定位结果（那边 typedef 不进头文件，单测也各自声明）
typedef struct { uint64_t decompress, decsome, msn, create; int n_decompress, n_decsome, n_msn, n_create; } oodle_locs;
void s2a_oodle_locate(const module_t *m, oodle_locs *L);
int s2a_oodle_pick(const module_t *m, const oodle_locs *L, const char **why);

// 函数 off 所在的 [起点, 终点)：oodle_tool.c func_span 的 .eh_frame_hdr 读法（那边 static）
static void decode_span(const module_t *m, uint64_t off, uint64_t *start, uint64_t *end) {
    const uint8_t *b = m->base; uint32_t m0; int32_t eh; memcpy(&m0, b + 4, 4);
    if (memcmp(b + m0, "MOD0", 4)) die("工具宿主预检：%s 没有 MOD0，读不了解码段", m->name);
    memcpy(&eh, b + m0 + 16, 4);
    uint64_t ehs = m0 + (int64_t)eh, o = ehs + 4; int penc = b[ehs + 1], cenc = b[ehs + 2], tenc = b[ehs + 3];
    uint64_t v, n; uint64_t best = 0, next = m->text_end;
    #define EH_VAL(encvar) ({ int _e = (encvar); uint64_t _v; \
        if (_e == 0x3) { uint32_t x; memcpy(&x, b + o, 4); _v = x; o += 4; } \
        else if (_e == 0xB) { int32_t x; memcpy(&x, b + o, 4); _v = (uint64_t)(int64_t)x; o += 4; } \
        else if (_e == 0x4) { memcpy(&_v, b + o, 8); o += 8; } \
        else die("工具宿主预检：.eh_frame_hdr 编码 %#x 不认识", _e); \
        (_e & 0x70) == 0x10 ? _v + (o - 4) : (_e & 0x70) == 0x30 ? _v + ehs : _v; })
    EH_VAL(penc);   // 个人编码（表头基址），值不用
    n = EH_VAL(cenc);
    for (uint64_t i = 0; i < n && o + 8 <= m->image_size; i++) {
        uint64_t s = EH_VAL(tenc);
        EH_VAL(tenc);
        if (s <= off && s > best) best = s;
        if (s > off && s < next) next = s;
    }
    #undef EH_VAL
    *start = best; *end = next;
}

static int span_has_instr(const module_t *m, uint64_t start, uint64_t end, uint32_t mask, uint32_t want) {
    if (!m || !m->base || end <= start) return 0;
    for (uint64_t pc = start & ~3ull; pc + 4 <= end && pc + 4 <= m->text_end; pc += 4)
        if ((*(const uint32_t *)(m->base + pc) & mask) == want) return 1;
    return 0;
}

static void preflight_decode_span(void) {
    const module_t *main_mod = NULL;
    for (int i = 0; i < g_nmod; i++) if (!strcmp(g_mod[i].name, "main")) { main_mod = &g_mod[i]; break; }
    if (!main_mod) return;   // 工具模式只认 main（oodle_tool.c dec_find 同口径）；没有就交给运行时报
    oodle_locs L; memset(&L, 0, sizeof L);
    s2a_oodle_locate((module_t *)main_mod, &L);
    const char *why = NULL; int pick = s2a_oodle_pick((module_t *)main_mod, &L, &why);
    uint64_t spans[3][2]; int nspan = 0;
    if (pick == 1) decode_span(main_mod, L.decompress, &spans[nspan][0], &spans[nspan][1]), nspan++;
    else if (pick == 2) {
        decode_span(main_mod, L.decsome, &spans[nspan][0], &spans[nspan][1]); nspan++;
        decode_span(main_mod, L.msn, &spans[nspan][0], &spans[nspan][1]); nspan++;
        decode_span(main_mod, L.create, &spans[nspan][0], &spans[nspan][1]); nspan++;
    }
    else { LOG("工具宿主预检：main 里定位不出 Oodle 解码器（%s），由工具模式运行时报红", why ? why : "?"); return; }
    static const struct { uint32_t mask, want; const char *name; } bad[] = {
        {0xFFFFFFE0u, 0xD53BD040u, "mrs tpidr_el0（安卓改写的槽表基址取法）"},
        {0xFFFFFFE0u, 0xD53BD060u, "mrs tpidrro_el0（苹果改写的槽表基址取法）"},
        {0xFFF0001Fu, 0xD4000001u, "svc"},
    };
    for (int i = 0; i < nspan; i++)
        for (unsigned k = 0; k < sizeof bad / sizeof bad[0]; k++)
            if (span_has_instr(main_mod, spans[i][0], spans[i][1], bad[k].mask, bad[k].want)) {
                LOG("【黄】工具宿主预检：解码段 main+%#llx..%#llx 里有 %s——glibc 宿主不能替它兜槽，本款直连抽取降级",
                    (unsigned long long)spans[i][0], (unsigned long long)spans[i][1], bad[k].name);
                _exit(3);
            }
    LOG("工具宿主预检：解码段 %d 个、无槽取法 / svc 指令，放行", nspan);
}

int main(int argc, char **argv) {
    if (argc < 2) die("用法：raynex-host <模块目录> [模块名…] [-- 游戏参数…]");
    const char *dir = argv[1];
    int n = 0, i = 2;
    const char **names = calloc((size_t)argc + 12, sizeof *names);
    if (!names) die("模块名表分配失败");
    for (; i < argc && strcmp(argv[i], "--"); i++) names[n++] = argv[i];
    if (i < argc && !strcmp(argv[i], "--")) for (i++; i < argc && g_argc < 63; i++) g_argv[g_argc++] = argv[i];
    if (!n) n = discover_modules(dir, names);
    LOG("工具宿主：模块 %d 个（%s …）", n, n ? names[0] : "无");

    s2a_boot_mark("工具宿主进入 main");
    s2a_crash_install(); s2a_term_install();
    { void s2a_det_init(void); s2a_det_init(); }
    { void s2a_caps_apply(const char *); s2a_caps_apply(dir); }   // 能力清单（同 Mac 局口径），要在装载前
    { void s2a_module_dir_set(const char *), s2a_npdm_program_id_reload(void); s2a_module_dir_set(dir); s2a_npdm_program_id_reload(); }
    g_module_dir = strdup(dir); g_module_count = n;
    if (!g_module_dir) die("模块路径分配失败");
    if (!(g_module_names = calloc(n > 0 ? (size_t)n : 1, sizeof *g_module_names))) die("模块名表分配失败");
    for (int m = 0; m < n; m++) if (!(g_module_names[m] = strdup(names[m]))) die("模块名分配失败");
    free(names);

    load_session_modules();
    s2a_boot_mark("装载 / 重定位 / 门表 / 内存布局");
    LOG("主程序构建号 %s", s2a_main_build_id());

    // 工具模式判定（同 host_main.c）：Oodle 或 GLSLC。glibc 载荷没有 C# 服务层，
    // LZ5 / GLSLC（要 SDK 初始化连系统服务）当场按缺口拒绝——退出码 3，stage 抽取段转黄。
    { int s2a_oodle_tool_on(void), s2a_oodle_tool_needs_sdk(void), s2a_glslc_tool_on(void);
      int oodle = s2a_oodle_tool_on();
      if (!oodle && !s2a_glslc_tool_on()) die("工具宿主：DM_OODLE_* / DM_GLSLC_* 都没设，无事可做");
      if (oodle) { void s2a_oodle_tool_claim_stdout(void); s2a_oodle_tool_claim_stdout(); }   // 应答管道只给解码结果，日志全进 stderr
      int sdk = !oodle || s2a_oodle_tool_needs_sdk();
      if (sdk) {
          LOG("【黄】工具宿主：%s 工具模式要 C# 服务层（SDK 初始化连系统服务），glibc 载荷没有它——本款在安卓 guest 上出不了直连抽取，运行时兜底",
              oodle ? "LZ5（解码器要游戏 malloc）" : "GLSLC（要游戏自带着色器编译器）");
          return 3;
      }
      preflight_decode_span();
      LOG("出包期工具模式（Oodle）：跳过 C# 初始化，直接起游戏主线程");
      struct s2a_guest_main_args tool_args = {.stack_top = g_main_stack_top, .argc = g_argc, .argv = g_argv};
      pthread_t tth; pthread_attr_t tat; pthread_attr_init(&tat); pthread_attr_setstacksize(&tat, 8 << 20);
      if (pthread_create(&tth, &tat, s2a_guest_main, &tool_args)) die("游戏主线程起不来");
      pthread_join(tth, NULL);
    }
    return 0;
}
