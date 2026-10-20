# Native API 头文件

这组 Native API 头文件自 2009 年起为 Process Hacker 项目维护，定义来源包括 Microsoft 官方头文件、符号文件、逆向分析及推断。定义来源与可靠性注解见 [include/phnt.h](include/phnt.h)。原始说明保留在 [README.md](README.md)。

## 使用

使用与项目相符的 Windows SDK。用户模式程序可用以下两行代替直接包含 `<windows.h>`：

```c
#include <phnt_windows.h>
#include <phnt.h>
```

第一行提供 Win32 API 和 `NTSTATUS` 值，第二行提供 Native API 声明。当前源码的 `PHNT_VERSION` 默认值是 `PHNT_WINDOWS_NEW`；原始 README 所述“默认仅包含 Windows XP 定义”已经过时。可在包含头文件之前选择声明版本：

```c
#define PHNT_VERSION PHNT_WINDOWS_XP // Windows XP
#define PHNT_VERSION PHNT_WINDOWS_SERVER_2003 // Windows Server 2003
#define PHNT_VERSION PHNT_WINDOWS_VISTA // Windows Vista
#define PHNT_VERSION PHNT_WINDOWS_7 // Windows 7
#define PHNT_VERSION PHNT_WINDOWS_8 // Windows 8
#define PHNT_VERSION PHNT_WINDOWS_8_1 // Windows 8.1
#define PHNT_VERSION PHNT_WINDOWS_10 // Windows 10
#define PHNT_VERSION PHNT_WINDOWS_11 // Windows 11
```

上面列出的是互斥选项，使用时选择一行。更细的版本常量见 `include/phnt.h`。声明范围不代表应用程序支持的最低 Windows 版本；调用程序仍需处理目标系统中 API 是否可用。
