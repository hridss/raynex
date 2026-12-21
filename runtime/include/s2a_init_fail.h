// 初启失败的出口（审计 #1534 P1-4，做法 B，11-05 维护者定案）。实现 runtime/src/init_fail.c，调用方 runtime/src/host_main.c failed_session，iOS 页面 ios/app.m。
// 契约：初启失败 = 本进程终局。托管层（Exports.cs InitSession 进 try 前即标 Failed）、图形装配（Compose.cs 先标 Active 再建渲染器）、
//   原生会话（session.c 的 FAILED 是终态，prepare / restart 都拒）三层都按这一条设计，失败后不在同一进程里回收半建资源、不再起第二局；
//   新进程由系统整体收回内存、地址窗口、线程、GPU 对象，是唯一干净的重置。这里只决定「终局之后怎么让玩家知道」，不改任何生命周期状态。
// 出口分两种：
//   iOS 且不是自动化局（s2a_unattended.h）→ 停在提示页：按错误码映射的玩家话术一句 + 请从后台划掉再打开（原先 _exit，玩家只看到 App 自己消失）；
//   Mac，或自动化 / 开发工具起的局 → 照旧失败退出（退出码 1）：执行器靠退出码收局，Mac 进 UIKit / 永久 pause 会让定时收局走不完（#902）。
// 上屏与诊断分开（11-02 维护者「内部词不上屏」）：本文件只管错误码、码 id、内部摘要与诊断文本，不放任何上屏文案。
//   上屏文案（标题、按码的一句原因、下一步）只有一份：iOS 字符串表 ios/l10n/<语言>.lproj/RaynexHost.strings 的 initFail.* 键，六种界面语言齐；
//   C 层只交码 id（s2a_init_fail_code_id）和「这款要多少、这次给了多少」两个数（地址空间不够那类，MB；没有给 0），ios/app.m 按码 id 取键、拼数字。
//   码 id → 键的归类登记在 launchers/shared/experience.v1.json 的 init_fail_page，launchers/shared/check_experience.py 核码表、键在各语言表、app.m 用到；
//   内部摘要（「服务会话初始化失败」这类）、错误码 id、构建号、翻译链、红行只进诊断文本（s2a_init_fail_diag，随诊断包、同时写进 host.log）。
#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { S2A_INIT_FAIL_EXIT = 1, S2A_INIT_FAIL_PAGE = 2 };
#define S2A_INIT_FAIL_RED_LINES 8          // 诊断里带 host.log 最近几条红行
#define S2A_INIT_FAIL_LOG_TAIL (64 << 10)  // 只读 host.log 末尾这么多字节找红行
// 错误码：由失败出口显式指定（host_main.c failed_session 的调用点一处一个），不从摘要文本猜。
//   X(枚举名, 码 id, 内部摘要（只进诊断）)；码 id → 上屏原因键的归类登记在 experience.v1.json 的 init_fail_page.codes。
//   码表外的值按 S2A_INIT_FAIL_E_UNKNOWN（码 id unknown、通用句）处理
#define S2A_INIT_FAIL_CODES(X) \
    X(S2A_INIT_FAIL_E_SESSION_CTRL,  "session_ctrl",  "会话控制线程不可用") \
    X(S2A_INIT_FAIL_E_SERVICE_INIT,  "service_init",  "服务会话初始化失败") \
    X(S2A_INIT_FAIL_E_GAME_THREAD,   "game_thread",   "游戏主线程启动失败或会话已失败") \
    X(S2A_INIT_FAIL_E_SERVICE_EARLY, "service_early", "服务失败早于初启成功发布") \
    X(S2A_INIT_FAIL_E_DGUARD_LIMIT,  "dguard_limit",  "直连安全网：此前已连续失败满 3 次，自动化局不停在提示页，收局（重新出包后从 0 数）") \
    X(S2A_INIT_FAIL_E_GAME_FILES,    "game_files_missing", "服务会话初始化失败：资源包里没有 exefs/main.npdm（游戏文件不在机上 / 没导完）") \
    X(S2A_INIT_FAIL_E_DIRECT_LIB,    "direct_lib_missing", "设备跑不了直连（无 Metal 4 / Metal 3 路径）；包里没带直连库不再停在这里（11-13 起现编）") \
    X(S2A_INIT_FAIL_E_DEVICE_ADDRESS, "device_address_space", "设备地址空间不够跑这款：地址窗口连模块段、栈、堆前段都放不下（#446，原先 abort 静默闪退），或游戏要的堆超出本机给得出的窗口（#01b36b，原先写进宿主映像 SIGBUS）") \
    X(S2A_INIT_FAIL_E_DEVICE_ADDRESS_IML, "device_address_space_iml", "设备地址空间不够跑这款，且首启复核确定这次安装没带「提高内存上限」权限（系统只给小地址档）：先补权限再判设备") \
    X(S2A_INIT_FAIL_E_HEAP_LEARNED, "heap_learned", "普通堆超出堆区、游戏随后中止：已记下本款要的堆（wire/<程序号>/heap_need），下一局堆区按它给（D-NGH9）") \
    X(S2A_INIT_FAIL_E_IMAGE_EXEC,   "image_exec_denied", "外置镜像代码段映射被系统拒（errno=EPERM）：签名已注册但不许可执行映射（本进程带 get-task-allow、不在 LiveContainer 里）") \
    X(S2A_INIT_FAIL_E_IMAGE_EXEC_CERT, "image_exec_cert", "外置镜像代码段映射被系统拒（errno=EPERM），且本进程签名没有 get-task-allow（分发 / ad hoc / 企业证书签的 App）：iOS 只给带它的进程映射 App 外的代码（#1760 单变量复现）") \
    X(S2A_INIT_FAIL_E_IMAGE_EXEC_LC, "image_exec_lc", "外置镜像代码段映射被系统拒（errno=EPERM），本进程在 LiveContainer 里（有环境变量 LC_HOME_PATH）：起局没能用 LiveContainer 的证书重签程序库（#63639b）")
#define S2A_INIT_FAIL_ENUM_(e, id, summary) e,
enum { S2A_INIT_FAIL_E_UNKNOWN = 0, S2A_INIT_FAIL_CODES(S2A_INIT_FAIL_ENUM_) S2A_INIT_FAIL_E_COUNT };
#undef S2A_INIT_FAIL_ENUM_
// 服务会话初始化失败时归哪个码（11-07 Duo：资源包不在机上，服务层读 资源包/exefs/main.npdm 抛 DirectoryNotFound，原先一律 service_init「系统功能没能准备好」，
//   玩家不知道该重新导入）：按事实判、不解析异常文本——game_data/exefs/main.npdm 不在 → S2A_INIT_FAIL_E_GAME_FILES，否则 S2A_INIT_FAIL_E_SERVICE_INIT
int s2a_init_fail_service_code(const char *game_data);
// 地址空间不够停局时按首启复核细分：code 是 device_address_space 且 iml_lost = 1（确定丢了权限）→ device_address_space_iml；
//   iml_lost 0（带着）/ -1（读不到，不判）或别的码原样返回。host_main.c s2a_init_failed 调，iml_lost 取 ios/iml_probe.m s2a_iml_lost（Mac / 单测没有按 0）
int s2a_init_fail_refine(int code, int iml_lost);
// 宿主的初启失败出口（runtime/src/host_main.c，不返回）：地址空间不够那类（svc_mem.c）带上「这款要多少、这次给了多少」（MB，不知道给 0），
//   iOS 提示页把两个数拼进原因句（「只有 X MB、这款要 Y MB」，ios/app.m）；s2a_init_failed(code) 等于两个数都给 0
void s2a_init_failed_mem(int code, unsigned long long need_mb, unsigned long long have_mb);
// 失败后怎么收：is_ios = 本构建是 iOS；unattended = s2a_unattended()
int s2a_init_fail_action(int is_ios, int unattended);
// 错误码 → 码 id / 内部摘要（码表外 → "unknown" / "未登记的初启失败"）
const char *s2a_init_fail_code_id(int code);
const char *s2a_init_fail_summary(int code);
// 诊断文本（「复制诊断」放进剪贴板的那份，同时写进 host.log）：内部摘要 + 错误码 id、主程序构建号、翻译链，加 log[0, len) 里最近 S2A_INIT_FAIL_RED_LINES 条含「【红】」的行（按出现先后）。
//   总是以 0 结尾，返回写入长度（不含结尾 0）；放不下就截断
size_t s2a_init_fail_diag(char *out, size_t n, int code, const char *build_id, const char *chain, const char *log, size_t len);
// 同上，红行取自日志文件 path 的末尾 S2A_INIT_FAIL_LOG_TAIL 字节（从中间截开的第一行丢掉）；文件读不到按没有红行写
size_t s2a_init_fail_diag_file(char *out, size_t n, int code, const char *build_id, const char *chain, const char *path);
#ifdef __cplusplus
}
#endif
