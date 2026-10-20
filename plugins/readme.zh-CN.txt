编译这些插件之前，需要先生成与当前 System Informer 配套的 SDK。

当前源码通过 CustomBuildTool 生成 SDK；相关脚本位于 build 目录，
构建说明见 build/README.zh-CN.md。旧英文说明中的 Process Hacker
名称和 build/sdk/makesdk.cmd 路径属于历史构建流程。

请使用匹配的宿主、SDK 头文件和导入库。新构建的插件若使用本地化
导出接口，也需要包含这些导出的宿主；不要直接搭配旧版宿主。

插件 SDK 的中文说明见 SystemInformer/sdk/readme.zh-CN.txt。
