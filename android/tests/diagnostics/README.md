// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors

# 诊断会话记录（仅合成测试）

运行：

```sh
bash android/tests/diagnostics/run.sh
```

- `LastSessionTest`：上一局异常结束提示用的会话标记（`LastSession`、`DiagnosticExits` 的退出原因表）。
- `GuestDiskTest`：游戏内存后备选择（上一局前台被低内存结束时改用文件后备，并沿用）。

两组都是纯 Java，只操作临时目录，不接触真实日志。
