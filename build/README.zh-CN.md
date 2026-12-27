# 构建与验证

**1.7.3** 修复在线检查自动上传授权、悬浮球和托盘菜单的多屏交互问题，减少列表刷新时的内存开销。主程序、辅助工具和随包插件的 Windows 文件版本为 `1.7.3.0`。

**1.7.2** 精简进程和网络统计缓存，减少刷新时的重复查询。主程序、辅助工具和随包插件的 Windows 文件版本为 `1.7.2.0`。

**1.7.1** 更新主程序、静态托盘、通知和安装器图标。主程序、辅助工具和随包插件使用 Windows 文件版本 `1.7.1.0`。本地构建将通知图标复制到 `Resources\icon.png`，即使禁用 MSBuild 后置事件也会执行。

**1.7.0** 新增设置页搜索、页签移动快捷键和进程记录的命令行详情入口，调整系统信息、工具栏与插件布局。主程序、辅助工具和随包插件的 Windows 文件版本为 `1.7.0.0`。

**1.6.1** 包含监控性能与内存优化、编译和链接告警修复，以及个人桌面快捷方式的权限修复。随包主程序、辅助工具和插件均使用 1.6.1.0 版本号。

此前 **1.6.0** 整合上游 `d6fcff543`，加入托盘悬浮球开关。上次 1.5.14 的验证结果仅适用于旧包。1.6.0 随包组件和文件哈希以本次生成的发行清单为准。

此前的 **1.5.14** 包含 Ponytail 精简：移除无调用代码，合并 Token 配色、图表布局和工具脚本的重复逻辑。构建与安装包校验范围见 [1.5.14 打包记录](../localization/validation/release-1.5.14-20261125/release-summary.json)。

此前 **1.5.13** 包含共享指标配色、主窗口与悬浮详情的键盘焦点、高对比显示、窄窗状态栏、尺寸滑条及输入反馈优化，保留悬浮球排版、`#FFA500` 和逐像素抗锯齿。该轮构建与安装包校验结果见 [1.5.13 打包记录](../localization/validation/release-1.5.13-20261109/release-summary.json)，未运行逻辑回归、安装或实窗测试。

此前 **1.5.12** 将悬浮球橙色警戒色统一为 `#FFA500`，构建与安装包校验结果见 [1.5.12 打包记录](../localization/validation/release-1.5.12-20261109/release-summary.json)。

此前 **1.5.11** 包含悬浮球 56–84px 滑动调节、瓷白／墨蓝渐变，以及四倍超采样和逐像素透明圆边。构建、像素与逻辑回归、插件导入及安装包校验结果见 [1.5.11 打包记录](../localization/validation/release-1.5.11-20261108/release-summary.json)；桌面实窗、多显示器和真实 DPI 切换不属于无界面测试的覆盖范围。

此前 **1.5.10** 扩大悬浮球数字占位并独立放置百分号，优化详情卡片数值层级、主页签宽度和状态栏指标配色。7 步 Release 构建及 13 个插件的 3,024 项主程序导入静态匹配通过；未进行安装、实窗或回归测试。产物路径、哈希及载荷校验范围见 [1.5.10 打包记录](../localization/validation/release-1.5.10-20261108/release-summary.json)。

此前 **1.5.9** 压缩百分号占位，保留太极式标签布局和阿里巴巴普惠体 3.0。构建及载荷校验结果见 [1.5.9 打包记录](../localization/validation/release-1.5.9-20261108/release-summary.json)，未进行安装或实窗回归。

上一版 **1.5.8** 将悬浮球 CPU 标签调整到左上、内存标签置于右下，两者绕圆心形成 180° 对位。构建与载荷校验结果见 [1.5.8 打包记录](../localization/validation/release-1.5.8-20261108/release-summary.json)，未运行安装、实窗或回归测试。

此前 **1.5.7** 统一使用随程序携带的阿里巴巴普惠体 3.0；7 步 Release 构建及 13 个插件的 3,024 项主程序导入静态匹配通过。ExtendedTools 两种架构保留既有 LNK4199 链接警告，未运行安装、实窗或回归测试。产物路径、哈希、字体载荷及验证范围见 [1.5.7 打包记录](../localization/validation/release-1.5.7-20261108/release-summary.json)。此前主题、圆角和信息界面升级的历史验证见 [1.5.0 发行报告](../localization/validation/release-1.5.0-20261106/REPORT.md)，下文 1.4.0 及更早记录保留为历史证据。

2026-11-04 源码整合目标已更新为上游 `ec8a7e3a1`，累计 193 个提交，本地发行版本更新为 1.4.0。相较此前 `c7ba14cd2` 追加网络接口头文件的类型及 SAL 参数注解修正，以及动态内核数据更新。1.4.0 的构建、打包结果、产物哈希和实际验证范围以 [发行验证报告](../localization/validation/release-1.4.0-20261104/REPORT.md) 为准，原 1.3.0 安装包保留且不覆盖。同步范围见 [同步记录](../localization/UPSTREAM-SYNC.md)。

以下为此前 `c7ba14cd2` 整合版的既有证据：Release x64/Win32 主程序、PE 查看器、simcp 及依赖库构建成功，11 个 x64 插件和两个 x86 辅助插件也构建成功；六套逻辑回归完成 12/12 次双架构运行；本地化测试通过 90/97，7 项因源码变化触发的人工审核门禁仍未通过；32 项生成一致性检查及 30 次双语资源编译通过。日志见 [该轮验证报告](../localization/validation/upstream-sync-20261104/REPORT.md)。该轮结果不能替代 1.4.0 最终产物的完整界面验收，下文的 1.3.0 打包结果也仍属于历史发行版。

该轮使用 MSBuild 17.14.60.43110 的 AMD64 宿主、MSVC 14.44.35207、.NET SDK 10.0.400 和 Windows SDK 10.0.26100.0。先用同一工具链重建两种架构的第三方库，再构建用户态目标，并重新构建、发布 CustomBuildTool 和生成两种架构的 SDK。构建禁用项目的后置事件（`/p:PostBuildEventUseInBuild=false`），不执行驱动签名或安装。ARM64、内核目标及 UBSan 不在该轮验证范围内。日志仍含 ExtendedTools 的 `LNK4199`、迷你监控逻辑回归的 `C4706`/`C4389` 等警告；SDK 生成还报告既有缺失头文件清单，具体见验证报告，不能将成功构建表述为零警告。

该轮兼容性检查对 x64/Win32 主程序与配套插件进行 PE 静态解析：3,025 项插件主程序导入全部匹配；使用 `dumpbin` 复核的 15 个二进制，其架构与符号映射一致。独立 x64 实例实际加载全部 11 个随包插件，并已验证中文启动、暂停/恢复、服务和网络页、应用分组及排序、悬浮球显示与 CPU 面板、悬浮球设置保存及正常退出重启。拖动操作两次被工具的非目标窗口保护拦截，不能判定通过；磁盘和设备页尚未补查。后续恢复最小化窗口时工具持续报告检测到用户输入，已停止电脑控制，测试实例保留运行；未操作已安装版本。详细证据见 [兼容性检查](../localization/validation/upstream-sync-20261104/compatibility/summary.json)、[实际加载模块](../localization/validation/upstream-sync-20261104/gui/loaded-modules.json) 和 [验证报告](../localization/validation/upstream-sync-20261104/REPORT.md)。

上游基本流程是在仓库根目录运行 `build\build_init.cmd`，然后运行 `build\build_release.cmd`；也可以在 Visual Studio 中打开 `SystemInformer.sln` 和 `plugins\Plugins.sln`。初始化脚本会构建工具与第三方库，并可能需要恢复依赖，因此应先检查本机环境及脚本。不要为了验证汉化安装内核驱动或更改系统安全设置。

上游 README 标注 Visual Studio 2022 或更高版本；项目使用 `$(DefaultPlatformToolset)`，没有固定 MSVC 小版本。当前 CI 使用 VS 2026。构建工具需要 .NET 10；仓库固定的 Windows SDK/WDK NuGet 包版本为 `10.0.28000.3231`，见根目录 `packages.config`。

仅验证 x64 用户态主程序时，需要可用的 VS MSBuild、MSVC x86/x64 C++ 工具集及 C++ targets、Windows SDK 和仓库第三方库。完整多架构 Release 还需要 ARM64 工具集、对应 Spectre 运行库等。`.vsconfig` 和 `tools/CustomBuildTool/BuildVisualStudio.cs` 列出了仓库使用的工作负载与组件；其中对 WDK 的要求不等于需要安装或运行本项目驱动。

上游新增 `build\build_ubsan.cmd`，用于 Clang 未定义行为检测的用户态 Debug 构建，需要 CMake、Ninja 和 Visual Studio 中的 `clang-cl`。它使用独立的 `build-debug-ubsan-clang-msvc-64` 目录，输出到 `bin-cmake-ubsan`；`generate` 或 `build` 参数可仅执行对应步骤。内核目标不在此 CMake 构建范围内，检测到违规时通过 trap 停止进程。本地发行工作流保留具名导出，不执行上游将所有导出改为 `NONAME` 的 reflow 步骤；新旧主程序与插件仍须配套构建。

使用 VS 开发者命令环境验证用户态构建：

```powershell
MSBuild.exe SystemInformer.sln /p:Configuration=Debug /p:Platform=x64 /m
MSBuild.exe plugins\Plugins.sln /p:Configuration=Debug /p:Platform=x64 /m
```

早期环境的完整构建曾在加载工程时因 `MSB4278` 失败，缺少 `Microsoft.Cpp.Default.props`。1.3.0 发行时已使用完整 Visual C++ 工具链构建 Release x64/Win32 主程序和所需插件；`dotnet msbuild` 仍无法替代完整 Visual C++ 构建环境。历史记录见 [验证记录](../localization/STATUS.md)。编译通过不等于新增功能已通过实际界面验收。

## Inno Setup 6.7.3 安装包

先构建当前源码的 Release x64 主程序、11 个 x64 插件（不含 Updater）、x64 PE 查看器与 simcp，以及 Win32 主程序、DotNetTools 和 ExtendedTools 插件。单独构建 `.vcxproj` 时必须将 `SolutionDir` 设为对应解决方案目录；主程序和工具使用仓库根目录，插件使用 `plugins` 目录。

安装 Inno Setup **6.7.3** 后，在仓库根目录执行：

```powershell
.\build\package_inno.ps1 -BuildVersion 1.7.3
# 若编译器未安装在默认位置，追加 -CompilerPath '完整路径\ISCC.exe'
# 若需逐文件核对暂存载荷，追加 -KeepStaging
```

该脚本只封装已有 Release 文件，不会自动编译源码、运行测试或启动安装程序。`systeminformer.iss` 会拒绝 6.7.3 以外的编译器版本。输出位于 `build\output`，包含安装包、SHA-256、逐文件清单、体积报告和编译日志；暂存目录每次独立创建，不读取已安装程序的配置。打包完整成功后默认清理本次暂存目录，失败时保留现场；使用 `-KeepStaging` 可保留成功载荷用于核对。清理前检查目录为本次创建且直接位于输出目录内，不含重解析点；历史暂存目录和已发布安装包不会自动删除。

压缩保留 `lzma2/ultra64` 与 solid 模式，按扩展名、文件名、路径排列载荷，使同类和跨架构同名组件相邻。脚本按载荷总量选择 8、16、32 或 64 MiB 字典，达到 64 MiB 后沿用原有上限；当前约 24.88 MiB 的载荷对应 32 MiB 字典，避免固定使用 64 MiB 字典。直接调用 `.iss` 时仍以 64 MiB 为后备值。排序和字典配置依据 [Inno 文件排序说明](https://jrsoftware.org/ishelp/topic_filessection.htm)及[字典大小说明](https://jrsoftware.org/ishelp/topic_setup_lzmadictionarysize.htm)。`.payload.json` 记录实际字典与载荷总量，`.size.json` 记录安装包字节数及体积最大的十个文件。

作为对照，1.2.0 安装包为 8,149,697 字节，34 项载荷合计 26,089,269 字节，没有内容完全相同的重复文件或 PDB。体积主要来自两种架构的主程序、PE 查看器及 ExtendedTools；1.3.0 保留全部功能、32 位辅助组件与许可证，包含暂停刷新及运行开销优化。1.3.0 发行源码通过了 Release 双架构构建和六套双架构逻辑回归；打包后的实际字节数及压缩字典以对应 `.size.json` 为准，安装/卸载结果以对应发行验证记录为准。编译和逻辑回归不代表已实测运行内存或功耗降幅。

安装包仅支持 Windows 10 或更高版本的 x64 系统，安装和卸载界面使用编译器自带的简体中文语言文件，自定义选项也使用中文。产品名、安装界面、卸载列表和快捷方式统一为 `SystemInformer`，安装包命名为 `SystemInformer-zh 1.0.0.exe`；首次安装的默认目录为 `Program Files\SystemInformer`。

发行版本从 `1.0.0` 开始，采用“主版本.次版本.修订号”：普通修复、优化或资源调整递增修订号（如 `1.0.1`），新增功能递增次版本（如 `1.1.0`），重大不兼容改动递增主版本（如 `2.0.0`）。每次发布传入递增后的 `-BuildVersion`，并同步更新 `package_inno.ps1` 和 `systeminformer.iss` 的默认版本；打包已有版本时脚本会拒绝覆盖，避免同名包混淆。文件名、安装界面和载荷清单使用三段版本，Windows 文件版本补末位 `0`（如 `1.0.0.0`）。

为兼容已安装的旧 Inno 包，内部卸载标识仍保留 `SystemInformer-zh-CN-Inno`，它不作为显示名称。覆盖安装时沿用之前选择的目录，更新卸载显示名称并清理旧名称快捷方式；不会自动移动现有安装目录或迁移原生安装器的卸载登记。

本地定制版移除官方更新插件：Visual Studio/CMake 默认构建和安装包清单不再包含 Updater，主程序在默认插件及目录扫描加载模式下均阻止旧 Updater.dll 加载。覆盖安装仅清理安装目录 plugins/Updater.dll 与 x86/plugins/Updater.dll，不清理用户配置，也不触及其他插件；隔离测试模式不执行该清理。更新检查、下载、提示和设置均由这个插件提供，移除后改用本地完整安装包手动升级。保留的 plugins/Updater 源码仅用于上游参考，不参与默认发行。

安装向导参照 GitBand 的 build/installer.iss：选择安装目录 → 选择开始菜单文件夹 → 选择附加任务 → 确认安装 → 安装 → 完成页可立即启动。首次安装和覆盖安装均显示目录与开始菜单选择页，默认填入先前选择的路径；已有目录不额外显示目录存在警告。与 GitBand 一致，不单独显示许可证页面，许可证文件仍随程序安装。安装界面继续使用简体中文。

附加任务提供“创建桌面快捷方式”，下面互斥选择“仅当前用户”或“所有用户”；首次默认选中创建快捷方式和“仅当前用户”，升级沿用此前保存的任务选择。“仅当前用户”使用当前 Windows 桌面会话的用户身份，即使提权时使用其他管理员账号，也不会改写管理员的个人桌面。“所有用户”使用公共桌面。切换范围、取消创建或卸载时，个人桌面仅清理指向本安装目录且不带启动参数的程序快捷方式。没有桌面会话时会跳过个人快捷方式并记入日志，换账号卸载时不会遍历其他用户的桌面。开始菜单使用用户选择的文件夹，包含主程序、PE 查看器和卸载入口。GitBand 当前脚本虽然显示用户范围选项，实际只使用 autodesktop；本项目将选项分别绑定到真实路径。

完成页默认勾选“立即启动 SystemInformer”，点击“完成”后启动，也可以取消勾选。静默安装和隔离测试不会自动启动程序；安装脚本没有额外的驱动安装步骤。`Install-SystemInformer.cmd` 指向本次包并将安装日志保存到 `%TEMP%\SystemInformer-Inno-install.log`。三段版本标识本地发行包，不代表上游程序版本；未配置发布签名。

无需 Visual Studio 的本地化校验（Python 3.11 或更高版本）：

```powershell
python -X utf8 tools\localization\localize.py --check
python -X utf8 tools\localization\ui_strings.py --check
python -X utf8 tools\localization\test_localization.py
```

使用已安装的 Windows SDK 编译双语 UI 资源并检查语言配对：

```powershell
python -X utf8 tools\localization\compile_resources.py `
  --sdk 'C:\Program Files (x86)\Windows Kits\10' `
  --version 10.0.26100.0 --output "$env:TEMP\systeminformer-localization-resources"
```

这里的 SDK 版本只是本次资源探针使用的可用版本，不替代工程固定的 SDK/WDK 包。探针只编译对话框、菜单和字符串资源，不包含尚未由构建工具生成的图像，不生成可运行程序。

`tools/tests/phlib-test` 的 Debug 原生测试覆盖英文回退、简体中文查找、菜单快捷键，以及临时 JSON/XML 语言设置往返。悬浮球共享生产逻辑回归入口为 `tools/tests/floatingball-test/run.ps1`；详情窗源码提取回归入口为 `tools/tests/miniinfo-logic/run.py`。后者 mock 桌面和进程操作端点，不能替代真实界面验收。

安装器可通过 `/ISOLATEDTEST /DIR="独立空目录" /NOCLOSEAPPLICATIONS /NORESTART` 进行隔离回归。该模式使用独立内部身份，不登记卸载项、不创建或清理快捷方式、不启动程序，仍生成本目录的卸载程序；拒绝复用已有安装目录。普通安装的升级身份保持不变。被占用的文件可在重启时替换，安装器需要重启时不会执行安装后启动项。该行为依据 [Inno Setup 官方说明](https://jrsoftware.org/ishelp/topic_runsection.htm)。

若出现 `thirdparty.lib` 的 `C1047` 错误，需要用同一工具链重建第三方库。有关其他构建问题，参阅 [上游构建说明](README.md)。
