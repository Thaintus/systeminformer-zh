本 SDK 用于创建 System Informer 插件。

Doxygen 输出位于 doc\doxygen，头文件位于 include，导入库位于 lib，
示例位于 samples。实际生成内容以当前构建配置为准。

构建插件需要 Windows SDK。将 include 加入编译器的包含目录，
将 lib\<platform> 加入库目录。插件必须是 DLL，至少应使用
SystemInformer.lib 和 ntdll.lib。包含 <phdk.h> 后可访问：

* phlib 函数
* System Informer 应用程序函数
* Native API

部分函数未由 System Informer 导出。如遇链接错误，请检查函数声明
是否带有 PHLIBAPI 或 PHAPPAPI；未导出的函数不能供插件调用。

如需选择 Native API 声明版本，可在包含 <phdk.h> 前定义 PHNT_VERSION：

    #define PHNT_VERSION PHNT_WINDOWS_8 // 或 PHNT_WINDOWS_10
    #include <phdk.h>

此宏选择头文件声明范围，不表示当前 System Informer 支持旧版 Windows。
程序的系统要求请参阅源码根目录 README.md。

加载插件时，在 SystemInformer.exe 同目录创建 plugins 文件夹，
将插件 DLL 放入其中，在选项中启用插件后重新启动。主程序文件名
应保持为 SystemInformer.exe。

本地化接口

插件应使用与宿主相同构建生成的头文件和导入库。界面文本可通过
PhLocalizeString 查找译文；有长度的文本引用使用 PhLocalizeStringRef。
返回译文为只读静态数据，未知文本回退到原始文本。请勿释放或修改译文。
PhFormatTimeSpanRelativeForDisplay 用于界面；原始相对时间格式化函数
继续返回英文。内部名称、设置键、协议数据和外部对象名称不应翻译。

语言在进程启动时选择，保存新的语言后需重启。仅有英文资源的外部
插件仍可显示英文。使用新增导出的插件需要配套的宿主版本。
