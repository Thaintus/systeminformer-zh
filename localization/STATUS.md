# 简体中文本地化工作状态

2026-10-19 Round8：插件加载错误固定标题/NULL 默认提示两处受控文本已连接本地化；DLL/系统错误/状态码保留。93项回归通过（203.613秒），定向2项、三配置主构建、两架构生产消息捕获测试通过。未打开错误窗口/加载故障插件/改真实配置。当前入口 validation/CHECKPOINT.md 与 round8-plugin-error/ACCEPTANCE-MATRIX.md，等待独立复核，原 DPI/PE/设备资源页/PrintWindow/驱动及完整矩阵边界保留。以下为历史。

2026-10-19 Round7：本轮仅两项布局已修复并做中英144DPI最小/常规验证；91项通过（211.091秒），六项插件构建退出0。当前入口validation/CHECKPOINT.md及round7-layout/ACCEPTANCE-MATRIX.md。宿主最小PrintWindow关闭按钮呈现观察、PE/资源页/DPI/驱动等原边界保留；等待独立复核，不宣称全产品终验。以下为历史。

2026-10-19 Round6：紧凑搜索提示及通知中心Pause/Resume修复；89项通过（193.601秒）；固定36项/语言中29项取证，PE六页受限、设备资源页样本缺失。当前入口validation/CHECKPOINT.md和round6-fixed/ACCEPTANCE-MATRIX.md。静态标签及窄按钮布局仍有明确剩余；以下保留历史。

2026-10-19 第五轮更新：I/O侧栏布局已修复，有限自有进程/窗口只读页双语取证，统计标题及优先级漏译已修复。87项回归通过（191.973秒）；当前三项主程序构建、两项原生构建及双架构原生执行退出0。当前入口为 validation/CHECKPOINT.md 与 validation/round5-sidebar/ACCEPTANCE-MATRIX.md。仍有当前环境安全可做但未验收的页面，不能称全部完成或仅余用户条件；以下前轮叙述保留历史。

2026-10-19 第四轮最新：有界覆盖盘点已完成，修复系统内存页“无驱动/无符号”两个回退状态；完整 85 项回归通过（185.686 秒），三项主解决方案构建退出 0。当前入口为 validation/CHECKPOINT.md 和 validation/round4-coverage/ACCEPTANCE-MATRIX.md。I/O 窄侧栏动态值裁切及仍有安全只读页未验收，尚不能说只剩用户环境条件；下面早先轮次数字/哈希按其历史范围保留。

2026-10-19 有限收尾已完成并重新冻结；KSI/内存命令/ALPC 与队列修复由 review-* 日志记录。本次只改取证脚本和报告，当前入口为 validation/CHECKPOINT.md、closeout-provenance.json 和新 checkpoint-sha256.json；旧检查点归档于 validation/checkpoint-before-closeout/。历史运行缺少当时哈希绑定，专项补验证及边界见检查点。**不声明全部界面已验收完成**。机器清单用于定位与追溯；最终结论同时依赖源代码审查、原生测试和实际界面证据。

## 基线与边界

初始分支 master、HEAD `8df4ab655`；未发现 AGENTS.md。初始仅有用户未跟踪的 `.idea/`，已保留。本任务修改均未提交、未推送；父任务负责监督，没有另一实现者同时覆盖这些文件。第三方源码、许可证、API/协议/配置标识、真实进程/账户/路径/设备名称保持原义。

没有安装或加载驱动，没有更改系统语言、安全设置或 PowerShell 执行策略，没有发布版本或执行实际安装/更新/卸载。发现现有完整 Build Tools 后完成 Debug 构建；Release 缺少 Spectre 库，已按此前授权通过签名有效的微软安装器添加 MSVC x64/x86 Spectre 缓解库，安装退出 0，无重启。

## 可核验工作清单

| 范围 | 已实现 | 验证与剩余 |
|---|---|---|
| 主程序、菜单、对话框 | 原始英文资源保留，生成简体中文资源；运行时显示文本查表；命令 ID 与页面查找标识保留 | Debug x64/Win32、Release x64 均构建成功；主界面、中文/英文菜单、选项、进程常规/句柄页已实测，其他页面逐项验收仍开放 |
| 设置与语言切换 | 主程序和 PE 选项提供简体中文/English，JSON/XML 持久化；重启后统一生效；缺失翻译/资源回退英文 | 原生 JSON/XML 往返通过；中文选择 English 保存 `409`，拒绝立即重启保留中文，新进程读取同一文件显示英文；PE 正反切换和 Cancel 不保存已实测，同一 portable 文件重开显示中文/英文 |
| 动态字符串、提示与错误 | 格式占位符、计数字符串、日志、相对时间、保护级别、ACL、类型/优先级、文件过滤器等显示边界已接入 | 原生格式、计数长度、过滤器 COM 生命周期、菜单重复标题等测试通过；系统自带错误和外部返回内容按来源保留 |
| 共享句柄名称 | 同一次查询产生原始/显示双通道；Job、Token、ALPC、Socket、进程/线程名称；私有扩展缓存与私有 UI 节点持有引用 | 真实 Job/Process/Token 与未知插件回调隔离通过；ALPC 捕获数据各角色/状态通过；真实句柄页和中文名称搜索通过；ALPC 驱动查询不执行，见 SHARED-NAMES.md |
| 12 个内置插件 | 资源、菜单、列、选项、设备/固件/SMBIOS 等受控显示文本；SDK/插件身份保持原值 | 12 个 DLL 在 Debug x64/Win32、Release x64 均构建成功，Release 进程中实际加载 12 个模块；启用插件后的主窗口/选项/进程页实测；所有插件页面和第三方插件二进制兼容矩阵仍开放 |
| 选项和 PE 侧栏 | 新增专项 section-source-inventory.csv；修复实际界面发现的通知/设备/插件侧栏、Load Config、Manifest 等遗漏标题 | 原始 Name 仍作为查找/恢复标识，只翻译标题；Release 新进程已复查修复标题和“最大单位”标签，截图见 gui-release-options.png |
| 安装与更新 | 双语资源与主要对话框；安装器 `-language zh-CN/en-US`，更新器传递语言 | Setup Debug Win32 已完整链接，退出 0；实际安装、更新、卸载未运行；远程端点内容未用未授权请求模拟 |
| PE 查看器 | 资源、主要页面、列、菜单和格式说明显示文本 | Debug x64/Win32、Release x64 构建成功；中文与英文 PE 常规页及切换均已截图；更多 PE/CLR/ARM64X 文件类型及英语切换矩阵仍开放 |
| 帮助与项目自有文档 | 21 份中文帮助/项目文档及 600 个 schema 说明；英文原件保留 | 生成与结构校验已执行；外部网站、第三方原件、许可证及历史会话记录不属于本地翻译目标 |
| 布局、快捷键、编码 | 保留加速键和占位符，修复固定长度绘制、页签/组标题计数长度及已发现的 PE 查看器标签截断 | 真实 144 DPI 窗口已观察；96 DPI 大面积黑边已确认为取证坐标混用，目标上下文原始图和坐标已复核；实际 96/192 DPI 显示器及完整字体/主题矩阵仍未验收 |

## 架构与兼容性

`phlib/localization.c` 使用不可变 UTF-16 精确查找表与上下文表，原子保存当前 LANGID。`804` 为简体中文，`409` 为英文；未知语言、缺失项和 NULL 回退原始英文/输入。计数字符串接口支持非 NUL 切片。初始化位于设置读取后、窗口与插件创建前，只改变本进程 UI 偏好。

`InterfaceLanguage` 保存选择但不热切换现有窗口，避免长期持有字符串指针和插件缓存混用语言。语言 API 追加导出。组合框按原始文本/原始 item data 读回，页面、列和菜单按稳定 ID 或原始 Name 操作。

句柄的公开 `PH_HANDLE_ITEM` 不增加字段；成对显示缓存注册在私有扩展中，读者持有独立引用，发布/清空在锁下完成，释放在锁外。后台结果只会应用到同一 item；查找结果转交/取消及节点删除释放各自通道。未知插件名称回调输出不被翻译。无名 Job 的对象名查询失败现在允许继续生成进程摘要，原生测试覆盖此修复。

## 已执行的原生与界面证据

- 工具链：`C:\BuildTools\ScrcpyGUI`，Build Tools 2022 17.14.41、MSVC 14.44.35207、SDK 10.0.26100.0；使用 amd64 MSBuild。先前仅检查空 Community 目录得出的缺工具链结论已撤销，旧 native-build.txt 仅保留为历史。
- 最终 9 项构建退出 0：主程序解决方案与 12 插件的 Release x64/Debug x64/Debug Win32、两个 Debug 原生测试项目、Setup Debug Win32 完整链接；见 review-build-results.json。只构建用户态 kphlib_um，没有构建/安装内核驱动。
- 原生 phlib-test：Win32/x64 最新运行均退出 0，包含独立中文 ALPC 类型/旗标/名称预期、真实 Job/Process/Token、模拟内存工作循环及 JSON/XML 夹具；每次具体并发读次数以 validation/round3-repair/native-32.log、native-64.log 为准。旧 review-native-* 的计数属于历史运行。
- SDK rc.exe：15 组资源、289 个双语 ID，`/8` 和 `/c65001` 两种编译路径均检查。最终完整 Python 校验 84 项通过、0 失败，用时 180.905 秒（validation/round3-repair/portable-84.log）；独立双编码资源探针早于最后生成，最终输入专项已在 round2-independent 复验并绑定未变的资源/产品哈希；日志与 stage-outcome.json 记录最终快照。
- GUI 证据在 `validation/gui-*.png` 和对应 UI Automation JSON。语言切换：gui-cn-language-before、gui-cn-restart、gui-en-main。句柄：gui-process-handles、gui-process-handles-search、gui-handles-target-exited。使用独立测试设置；主程序始终 `-nokph`。
- 插件首次运行信誉分析提示已截图但未选择“保持启用”；关闭本次测试进程后，以专用设置明确关闭扫描/查找/自动上传并标记提示已显示，再继续插件界面测试。

## 稳定检查点与剩余

- 精确查找目录：5,764 普通项、589 上下文项，共 6,353 项。63 个选项/PE 页面构造入口：53 个翻译标题、10 个技术标题。数字是清单范围，不代表全量 GUI 已完成。
- 已修复 14 个受控列表片段的 ASCII `, ` 契约，防止 ASLR/签名/映像策略/Token 标志留下末尾逗号；补上旧式消息框入口遗漏的崩溃、CLR 预览、资源读取及 TPM 未实现提示。Release 编译捕获的警告宏格式参数错误已修复，最终编译与完整回归通过。
- 历史失败保留：旧 Community 工具链误判；Release 初次缺 Spectre 库；插件错误 SolutionDir；TPM 宏参数。均已处理，不是当前阻塞。
- 源码停止修改。只读复核从 validation/CHECKPOINT.md、GUI-ACCEPTANCE.md、review-build-results.json、review-native-result-32/64.json、closeout-provenance.json、stage-outcome.json 与 checkpoint-sha256.json 进入。
- 当前无审批拒绝或挂起安装。未执行真实 ALPC 驱动查询、实际安装/更新/卸载、远程信誉/更新内容及完整 provider 压力和 GUI/DPI/样本矩阵；这些范围不得从扫描或测试数推断完成。

详见 [SHARED-NAMES.md](SHARED-NAMES.md)、[REMAINING.md](REMAINING.md)、各 `*-inventory.csv` 和 `validation/` 日志。

本次 AgentTools 真实 Edit 搜索：中文界面中文/英文/MCP 原名各缩为 1 行；英文界面中文 0 行、英文/MCP 原名各 1 行。两种界面基线与清空均 119 行、无匹配均 0 行。旧搜索证据仅保留历史。两种语言各 21 个选项页有快照，但完整窗口矩阵仍未完成。已确认身份的两个隔离进程正常退出，详见 validation/closeout-gui-*-closed.json。

## 第三轮有限修复（2026-10-19）

ALPC 四类型审计已核对实际词条与状态/显示映射；23 个负向子场景、直接删词复现和独立中文原生断言通过。完整回归 84 项（180.905 秒），仅重建两个原生测试目标，EXE/PDB 共四项变化。产品运行源码、主程序、插件及资源未变，第二轮 provider/双编码资源的哈希绑定结论仍适用。96 DPI 捕获黑边已定位，英文列表为原有水平视口；192 DPI 不伪装验收。当前事实以 validation/round3-repair/summary.json、ALPC-REPAIR.md、DPI-DIAGNOSIS.md 和新 CHECKPOINT.md 为准；旧必要复验清单已由第二轮补验及本轮定向重建更新。
