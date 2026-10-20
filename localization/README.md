# 本地化维护

`zh-CN.json` 是人工维护的简体中文目录，以英文原文为键。`tools/localization/localize.py` 生成双语 RC 资源、运行时只读查找表和资源清单；普通 C++ 构建不需要安装 Python。原始英文资源保留，未知文本回退到原始指针。

语言在启动时读取持久化设置，在创建窗口、启动后台线程和加载插件之前初始化。设置界面保存新的 LANGID，并提示重启；当前进程保持原有语言。语言状态通过原子读写访问，静态词典在进程生命周期内有效。新增导出追加到导出表末尾，避免重排原有顺序；插件应与本次构建的宿主配套使用。

`PhLocalizeString` 用于经过审查的、以 NUL 结尾的界面文本。`PhLocalizeStringRef` 和 `PhLocalizeStringRefContext` 支持有长度的引用和非 NUL 结尾切片：查找前创建有界副本，命中后返回静态词典引用，未命中保留调用者的原指针和长度。不要对协议、标识符或系统返回的数据统一执行翻译。

`PhLocalizeStringContext` 根据稳定的显示语境区分缩写，例如磁盘 `R:` 是“读”，网络 `R:` 是“收”。`contexts-zh-CN.json` 单独维护这些资源，生成表按 UTF-16 语境/原文排序；未知语境或键继续尝试普通词典，再回退原英文。语境条目不会生成全局别名，避免混用。已审查的语境还覆盖设备节点、GPU/NPU 引擎、设备标志、套接字枚举及智能体确认提示；例如 `DN_DISABLEABLE` 的原英文标签虽为 `Disabled`，其设备语境译为“可禁用”。

TreeNew 空列表通过 `TreeNew_SetLocalizedEmptyText` 接入；控件按值复制引用。静态 `PH_STRINGREF_INIT` 常量仍保留英文。动态错误消息在创建时翻译应用前缀，Windows 错误正文、返回码及对象名称保持原样。`empty-text-inventory.csv` 记录固定提示和动态来源的独立证据，界面布局验收另行记录。

修改文案后执行以下生成和校验步骤：

```powershell
python -X utf8 tools/localization/refresh.py
python -X utf8 tools/localization/validate.py *> localization/validation/python-checks.txt
if ($LASTEXITCODE -eq 0) { python -X utf8 tools/localization/update_status.py }
git diff --check
```

`ui_strings.py --mark` 只修改明确 UI API 参数和字段中已有翻译的字面量；支持追踪已知 UI 接收点中的格式调用、拼接和缺省文本。`PhInitializeStringRef` 仅追踪 TreeNew 的 `getCellText->Text` 显示输出；普通模型引用不进入此范围。列表单元格 `PhSetListViewSubItem` 和原生绘图调用不会由 `--mark` 自动改写，需要人工审查数据回读与文字长度后单独修改。执行后仍需逐个检查上下文。`composed_strings.py --mark-reviewed` 仅处理人工审查过的模块和目录条目。两者都不是全面 C 语义分析器，不能据此断言全部界面完成。`validate.py` 只核对产物，不自动批量改写源码。

资源和菜单翻译保留格式参数顺序、换行、链接目标及快捷键；菜单助记符采用 `(&X)`。绘制调用须使用翻译后缓冲区的长度，不能沿用英文 `sizeof`。长文本、DPI、键盘导航及热键冲突必须在实际窗口检查。静态数组不能调用运行时函数，应在显示消费者处查找或复制描述结构。

各清单用途如下：

- `resource-inventory.csv`：RC 菜单、对话框和字符串。
- `dynamic-inventory.csv`：已知 UI API 参数与字段。
- `composed-inventory.csv`：格式/拼接文本，包含仍待区分的界面、路径、协议和日志。
- `reviewed-tables.csv`、`smbios-inventory.csv`、`plugin-column-inventory.csv`：逐项审查的固定表、固件标签及插件表头；原始枚举、ID、排序回调保持不变。
- `drawn-inventory.csv`：自绘消费者、上游来源证据与独立的运行时布局状态。
- `device-caption-inventory.csv`：设备树、属性页与接口属性共用的 224 个列名；属性枚举、DEVPROPKEY 和缓存原值不变。
- `column-source-inventory.csv`：TreeNew 的直接列名、动态描述结构、插件显示副本以及仅改变宽度/可见性的调用；不把布局操作当成文字生产者。
- `graph-axis-inventory.csv`：纵轴回调绑定；`graph-axis-reviews.json` 保存人工审查过的数值/单位回调的函数体哈希，变动后须重新审查。
- `format-data-reviews.json`：路径、协议、技术标识和兼容输出的逐组保留依据；生成器拒绝重复或失效的审查项。
- `file-filter-inventory.csv`：文件类型说明与匹配模式分别列出；61 行静态过滤器的 18 个独立说明在现代/旧式显示路径查找译文，匹配模式及调用者描述不变。COM 描述和字符串由不透明对话框对象持有并释放；失败替换保留旧存储，需实际文件对话框验收。
- `group-source-inventory.csv`：分组标题、显示格式、硬件实际描述与保留的技术标识；`acpi-inventory.csv` 单独覆盖 ACPI 宏、字段说明和私有显示类型，原始固件数据不翻译。
- `choice-source-inventory.csv`：选择窗口的数据来源。编辑/密码/历史是用户值；两组固定列表分别为 LSA 特权标识与 EnumDesktops 的真实名称，不能翻译后再用于查询或配置。
- `tab-source-inventory.csv`：主程序、内置插件、进程属性资源、WindowExplorer、缓存页签及兼容转发路径。显示名称查字典，英文名称、稳定 Id、数值页号和回调保持原值；测量/绘制使用实际长度，运行时布局与恢复顺序尚待验证。
- `access-label-inventory.csv`：权限表中 423 行、208 个不同的权限名称，在 ACL 编辑器的 `SI_ACCESS` 显示副本与 GUI 权限摘要中按 `security-access` 语境翻译。SDK 权限表、ShortName、访问掩码、继承标志和对象类型标识保留原值；6 个继承范围说明存放在各编辑器自己的数组中。没有打开编辑器或应用权限变更；Windows 自有 ACLUI 页面、按钮与消息的语言仍取决于系统支持，需原生运行检查。
- `graph-text-source-inventory.csv`：图表覆盖文字、状态栏输入和直接赋值的来源；`graph-text-reviews.json` 保存人工审查后的生产源文件和依赖哈希，变动即重新进入待审。固定标签使用字典，数字、技术单位与驱动 FriendlyName 保留；托盘绘制、系统信息和浮动窗口回调保持独立审查。清单再生成不会自动更新审查哈希，也不替代实际布局测试。
- `combo-source-inventory.csv`：79 个来源及初始化/读回/保存路径；`combo-label-inventory.csv` 覆盖 99 条固定标签。原文 item data 保持身份，编辑/外部数据不套用此适配器；原生行为未验证。
- `menu-source-inventory.csv`：1,075 个菜单和显示注册来源；命令 ID/私有上下文负责身份，标题只作显示。
- `control-caption-inventory.csv`：628 个资源、工厂、设置与工具栏标题来源，包含消费者与依赖哈希。
- `callback-text-inventory.csv`：35 个面板、迷你窗口与数值托盘来源及逐项审查哈希。
- `tree-cell-source-inventory.csv`：44 个单元格回调与辅助函数依赖；`typed-value-label-inventory.csv` 记录 295 条显示标签。共享句柄的 23 处缺口保持开放，来源清单不代替运行验收。
- `file-inventory.csv`：帮助逐文件人工审查的候选索引，不代表覆盖完成。
- `documentation-inventory.csv`：中文伴随文档、原始许可/技术数据、待审的历史变更日志和 schema 帮助说明。
- `schema-inventory.csv`：独立中文设置 schema 的标题/说明覆盖。`schema-zh-CN.json` 保存原句翻译，`schema-overrides.zh-CN.json` 保存按设置键审查的用途说明，`schema_templates.py` 仅展开明确句型和人工列出的界面对象名称。
- `display-value-inventory.csv`：列表单元格字面量和 TreeNew 显示回调输出，记录连接方式或技术值保留理由。变量和模型缓存来源不因这个清单的状态而自动完成。
- `catalog-inventory.csv`：区分实际中文、技术原文保留和仅格式/标点调整，原文回退不计为汉化；复用生成器的 printf 与 `%1%` 扩展占位符校验。`context-inventory.csv` 独立列出语境资源。

内存用途和 AgentTools 目标文本有独立显示分支，机器输出和审计保持英文及原有结构。API、设置键、命令行选项、JSON/MCP 字段、正则、文件模式、URL、协议、芯片型号、单位、第三方源码和许可证不得随界面全局替换。用户或系统返回的进程、服务、设备及文件名称保持原文。

日志、DIA 属性、设备电源/标志和套接字属性也区分显示与原始输出。`PhGetDevicePropertyStringForDisplay` 返回调用者拥有的字符串；设备树仅在私有节点缓存八类说明，并在节点释放时清理，公共结构布局和属性原值不变。套接字显示方法不增加查询；未知枚举值使用原参数及原英文格式作精确匹配后格式化译文，地址不进入该适配器。查询超时和原始 SDK 接口保留。

更新 Toast 的文字先本地化、格式化再 XML 转义；XML 标签、动作值及进度绑定键属于协议，不翻译。模板回归不发送系统通知。原生格式器和实际通知仍需完整 C/C++ 构建后验证。

可用 `python -X utf8 tools/localization/refresh.py` 统一重建全部生成清单；它与 `validate.py` 共享步骤列表，既不自动标记 C/C++ 源码，也不替代验证。条件表达式逐分支入表；参数解析在调用结束处停止，不跨到后续语句。增加接收点或词典条目后须重建并审查新候选，数量变化不是覆盖率结论。

相对时间使用 `PhFormatTimeSpanRelativeForDisplay` 的界面分支；SDK 的 `PhFormatTimeSpanRelative` 保留英文。中文分支翻译时间单位并跳过英文冠词处理。命令行帮助单独读取所选语言，在正常插件和驱动初始化之前退出；帮助不会询问重置损坏的配置文件。消息扫描支持明确的 `L"%s"` 正文传递形式，其他格式的实参仍需结合上下文判断。

`STATUS.md` 记录覆盖、剩余工作、验证日志及阻塞。Python 校验、SDK RC 资源探针、完整 C/C++ 构建和 GUI 验收是不同层次的证据。零待审只能说明某个明确清单内的状态，不能代替完整覆盖结论。

发布输出的文本复制清单包含 `README.zh-CN.txt`，与原始英文入门说明并存。中文版依据当前源码 README.md 说明 Windows 10 要求，并明确旧 README.txt 的 Windows 7 说法已过时；版权与许可文件保持原始内容。本次未生成、推送或发布分发包。

构建输出同时复制 `settings.schema.json` 与 `settings.schema.zh-CN.json`；编辑器可通过 `$schema` 选择后者查看中文说明。中文副本保持所有设置键、验证条件、枚举和示例，仅翻译注解并使用独立的 `$id`。生成器对未知说明回退英文，对重复键或未知设置覆盖项报错；原始英文 schema 不被替换。


## 本轮验收和维护约束

当前结果、限制和证据分别见 STATUS.md、REMAINING.md、SHARED-NAMES.md 与 validation/。`section-source-inventory.csv` 专门追踪选项和 PE 的页面构造入口：原始 Name 保持查找/恢复身份，选项树在 options-section 上下文翻译标题，PE 标题在显示边界翻译。

`Max. size unit:` 的简体译文使用“最大单位：”，避免固定标签宽度截断。`localize.py` 的 ASCII_LIST_SUFFIX_KEYS 约束受控列表片段的末尾 `, `；procmtgn 的 ASLR/签名/映像策略和 tokprp 的属性标志需要比较或删除此分隔符，不可改为中文逗号后留下末尾标点。格式占位符、计数切片括号以及原始代码依赖的分隔符属于格式契约。

新增语言函数作为具名导出加入，已有导出名保留。插件通常按名称导入；没有据此声明任意第三方插件或 ordinal 导入兼容。公开 PH_HANDLE_ITEM 未增加字段，私有扩展及节点尾部不进入生成的 SDK。

维护流程：先源审查，再 `python -X utf8 tools/localization/refresh.py`，随后 `python -X utf8 tools/localization/validate.py`。源审查哈希由人工核定，refresh 不会自动认可改变的生产者。`update_status.py` 仅在完整验证日志成功时生成 COVERAGE.md 和 stage-outcome.json，保留人工维护的 STATUS/REMAINING，不再用旧环境失败覆盖当前验收事实。

界面证据使用 Microsoft UI Automation（ui_snapshot.py）和 Win32（ui_native.py），限定独立测试进程 PID/窗口，截图保留原始窗口。例：`python tools/localization/ui_snapshot.py --pid <本次PID> --output <JSON>`。应用的命令与按钮操作只针对已观察到的控制项，并核对 PID。PE 通过本任务创建的 portable 设置文件隔离真实用户设置；主程序始终使用 `-nokph -newinstance -settings <测试文件>`。不改变系统 DPI/语言/安全设置/PowerShell 执行策略。
