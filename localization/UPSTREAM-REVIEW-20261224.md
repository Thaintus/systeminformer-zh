# 2026-12-24 官方代码合并评估

**综合评价 7.5 / 10，建议继续跟进官方，按风险和收益选择性合并。** 官方在 Windows 底层兼容、诊断与缺陷修复方面价值高。中文版已有独立的界面、性能优化和发行体系。今后执行[上游合并策略](UPSTREAM-POLICY.md)，每轮更新[同步记录](UPSTREAM-SYNC.md)。

## 评估范围

| 维度 | 记录 |
| --- | --- |
| 官方增量 | [`d6fcff543` 至 `165802f83`](https://github.com/winsiderss/systeminformer/compare/d6fcff543b6401fa6f788717306018b0628fef18...165802f83583b1378a5c6e0bc370a8ef8415504d)，2026-12-10 至 2026-12-18 |
| 官方变化 | 63 个提交、90 个文件，新增 3,907 行、删除 1,323 行。此前推送的 521 个提交还包含更早的历史及本地提交。 |
| 中文版整合 | [`faa2a65e2`](https://github.com/Thaintus/systeminformer-zh/commit/faa2a65e2fd3125014c5f6edbbd512e0f5c88985) 的第一父提交为本地 `7ac2cac66`，第二父提交为官方 `165802f83`。相对本地起点共涉及 127 个文件，含中文资源和清单。 |
| 重叠与冲突 | 以 `d6fcff543` 为基线，90 个文件中有 61 个也被中文版修改过，占 67.8%。只读三方模拟在 11 个文件出现冲突，集中于搜索、授权、窗口布局和插件筛选。重叠文件数与冲突文件数分开统计。 |
| 评估时的版本 | [`d699be875`](https://github.com/Thaintus/systeminformer-zh/commit/d699be875afcedee1adf9806c2a714b6e3f7f3b0) 与官方 `165802f83` 相差 612 个文件，增加 110,263 行、删除 23,133 行，含资源、清单、文档和测试。 |

历史同步曾采用移植方式，整合前两端的 Git 共同祖先为 `8df4ab655`，晚于该祖先的部分修改早已进入中文版。本次依据上轮同步记录和本地提交 `21a8a16ec` 确定实际基线。此次双父合并后，下一轮从官方 `165802f83583b1378a5c6e0bc370a8ef8415504d` 开始核对增量。以后以最新记录为准。

## 官方修改及价值

按提交的主要目的分类，每个提交只计一次。

| 方向 | 提交数 | 实现与判断 |
| --- | ---: | --- |
| AgentTools 与 simcp | 36 | 31 个 AgentTools 提交、5 个 simcp 提交，占总提交数 57.1%。两个模块共涉及 26 个文件，增删行占 54.1%。授权和正确性修复优先，新工具按需评估。 |
| 搜索及配套布局 | 15 | 新增“排除匹配项”，主程序、插件、PE 查看器统一处理多字段筛选。加宽搜索框，更新伸缩、对齐和线程状态区。用户可见收益高。 |
| 正确性与稳定性 | 5 | 修复服务搜索引用释放、网络端点复制、ARM64 无符号提供器时的回溯、缓存图初始化和新增内存字符串的类型筛选。优先吸收。 |
| 其余界面与主题 | 5 | 调整属性窗口初始最小尺寸、选项卡背景、分组框绘制及令牌属性页缩放。绘制缺陷修复优先，布局按中文版适配。 |
| 内核兼容性 | 2 | `kphlib/kphdyn.xml` 新增 164 条数据记录和 10 组字段定义，覆盖 AMD64、ARM64 等场景。保留签名验证，驱动运行兼容性需另行验证。 |

### 关键实现

- **搜索。** [PhSearchMatchResult](https://github.com/Thaintus/systeminformer-zh/blob/d699be875afcedee1adf9806c2a714b6e3f7f3b0/phlib/searchmatch.c#L292) 汇总整条记录的匹配结果后进行一次取反。只要名称、路径或其他任一搜索字段命中，就可以排除整条记录。空查询保留所有符合其他条件的行。中文版保留应用分组名、原始名称及中文名称的匹配能力。
- **工具能力。** 工具定义由 119 个增至 121 个。`find_files` 按名称和通配符广度优先查找，跳过遍历过程中遇到的目录重解析点。`find_registry_keys` 查找键名、值名和字符串数据。两者支持分页、超时和访问失败计数。其他修复涉及路径、PE 导入导出、任务筛选、Hyper-V、仅消息窗口、WMI 参数和 simcp 取消读取。
- **授权。** [工具分发](https://github.com/Thaintus/systeminformer-zh/blob/d699be875afcedee1adf9806c2a714b6e3f7f3b0/plugins/AgentTools/mcp.c#L886) 先校验参数，再为需要的操作解析目标、请求授权。[会话授权](https://github.com/Thaintus/systeminformer-zh/blob/d699be875afcedee1adf9806c2a714b6e3f7f3b0/plugins/AgentTools/consent.c#L1493) 按适用目标区分进程 ID 与进程序列号、服务名或设备实例。连接确认复用受发起进程身份和启动时间约束。客户端提示确认不会自动变成长期授权。文件和注册表查找属于普通读取，未按各自路径划分授权范围。安装清单含插件与 simcp，[监听服务默认关闭](https://github.com/Thaintus/systeminformer-zh/blob/d699be875afcedee1adf9806c2a714b6e3f7f3b0/plugins/AgentTools/main.c#L122)。
- **底层修复。** [网络工具](https://github.com/winsiderss/systeminformer/commit/41d83d9c33bf75414ef621a476855a0c8266f76f) 改为复制完整网络端点结构。[服务筛选](https://github.com/winsiderss/systeminformer/commit/f660b20e293a679f53ef1dda453743e449d364c7) 使提前命中也能走到引用释放逻辑。[ARM64 回溯](https://github.com/winsiderss/systeminformer/commit/a92eaaa99678c63dd49e6738acdc7477bb8911f4) 处理符号提供器为空的情况。
- **中文版独立改动。** `6b5f50af6` 整理界面、托盘与图标，`7cdefe6e7` 优化全零采样历史、网络枚举、图标刷新和共享通知线程，`d699be875` 保护生成清单换行。三者均在本次官方整合之后提交。

## 质量评价

| 维度 | 分数（满分 10） | 依据 |
| --- | ---: | --- |
| 功能设计 | 8.5 | 搜索排除和工具筛选解决了具体需求。 |
| 底层实现 | 9.0 | 对进程身份、系统架构和内核数据的处理较细致。 |
| 代码复用 | 8.0 | 统一处理整条记录的搜索结果，避免各界面重复取反。 |
| 权限设计 | 8.0 | 授权范围更精确，异常处理仍需改进。 |
| 性能与内存 | 7.0 | 修复了引用释放问题，大范围查找仍可能创建较多临时对象。 |
| 界面交互 | 7.5 | 修复实际绘制问题，部分布局需要与中文版协调。 |
| 可维护性 | 6.5 | 参数定义与执行逻辑分散，手写 JSON 定义较多。 |
| 回归保障 | 5.5 | 本次官方增量未见对应测试文件变更。仓库差异无法证明官方在其他环境执行过哪些验证。 |

7.5 分是本次增量的工程判断。评估依据为提交历史、源码和只读三方对比。此次合并仅做静态检查，未执行编译、运行测试、性能实测、安装或驱动加载。

## 下次合并优先复核

以下事项在 `d699be875` 仍存在。先检查新上游和本地是否已修复，记录采纳或暂缓的原因与证据。

1. **参数定义解析失败。** [AtValidateToolArguments](https://github.com/Thaintus/systeminformer-zh/blob/d699be875afcedee1adf9806c2a714b6e3f7f3b0/plugins/AgentTools/tools.c#L1883) 在内置定义解析失败后断言并返回通过。建议明确返回校验失败和可诊断错误，避免继续调用。该路径与正常用户输入错误不同，目前没有实际越权证据。
2. **查找完成状态。** [文件查找](https://github.com/Thaintus/systeminformer-zh/blob/d699be875afcedee1adf9806c2a714b6e3f7f3b0/plugins/AgentTools/toolfind.c#L1959) 和 [注册表查找](https://github.com/Thaintus/systeminformer-zh/blob/d699be875afcedee1adf9806c2a714b6e3f7f3b0/plugins/AgentTools/toolfind.c#L2233) 仅根据队列是否耗尽设置 `complete`。例如单个目录含 1,000 个匹配项，默认页长为 200，回调取得第 201 条后即可提前停止，此时队列可能已经为空。应区分完整遍历、分页提前停止及超时，连同 `truncated`、`total_count` 核对。
3. **查找开销。** 关注大目录、深分页和单个大注册表项下的超时粒度，减少无用路径字符串、跳过页的结果对象和重复解析工具定义的开销。以实测支持性能结论。
4. **回归覆盖。** 优先检查多字段排除、类型过滤、目标切换、PID 复用、客户端确认、分页和超时。验证结果与下一轮合并记录一起保存。
