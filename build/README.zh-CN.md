# 构建与验证

上游基本流程是在仓库根目录运行 `build\build_init.cmd`，然后运行 `build\build_release.cmd`；也可以在 Visual Studio 中打开 `SystemInformer.sln` 和 `plugins\Plugins.sln`。初始化脚本会构建工具与第三方库，并可能需要恢复依赖，因此应先检查本机环境及脚本。不要为了验证汉化安装内核驱动或更改系统安全设置。

上游 README 标注 Visual Studio 2022 或更高版本；项目使用 `$(DefaultPlatformToolset)`，没有固定 MSVC 小版本。当前 CI 使用 VS 2026。构建工具需要 .NET 10；仓库固定的 Windows SDK/WDK NuGet 包版本为 `10.0.28000.2526`，见根目录 `packages.config`。

仅验证 x64 用户态主程序时，需要可用的 VS MSBuild、MSVC x86/x64 C++ 工具集及 C++ targets、Windows SDK 和仓库第三方库。完整多架构 Release 还需要 ARM64 工具集、对应 Spectre 运行库等。`.vsconfig` 和 `tools/CustomBuildTool/BuildVisualStudio.cs` 列出了仓库使用的工作负载与组件；其中对 WDK 的要求不等于需要安装或运行本项目驱动。

使用 VS 开发者命令环境验证用户态构建：

```powershell
MSBuild.exe SystemInformer.sln /p:Configuration=Debug /p:Platform=x64 /m
MSBuild.exe plugins\Plugins.sln /p:Configuration=Debug /p:Platform=x64 /m
```

本次环境的完整构建在加载工程时因 `MSB4278` 失败，缺少 `Microsoft.Cpp.Default.props`。`dotnet msbuild` 无法替代完整 Visual C++ 构建环境。安装登记存在但目标工具目录为空，详见 [验证记录](../localization/STATUS.md)。尚不能保证当前全部 C/C++ 修改可编译。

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

恢复 C++ 工具链后，还需构建并运行现有 `tools/tests/phlib-test`。新增的 `t_localization.c` 覆盖英文原文回退、简体中文查找、未知字符串、无效语言、菜单快捷键，以及在临时文件中往返保存 JSON/XML 语言设置。该原生测试当前**尚未编译或运行**。

若出现 `thirdparty.lib` 的 `C1047` 错误，需要用同一工具链重建第三方库。有关其他构建问题，参阅 [上游构建说明](README.md)。
