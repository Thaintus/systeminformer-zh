# 阿里巴巴普惠体界面字体

- 字体：阿里巴巴普惠体 3.0，55 Regular，内部版本 3.01。
- 官方网站：https://www.alibabafonts.com/
- 原始下载：https://fonts.alibabadesign.com/AlibabaPuHuiTi-3/AlibabaPuHuiTi-3-55-Regular.zip
- 官方法律声明：https://www.yuque.com/yiguang-wkqc2/hgpff0/nus9wiinq4aeiegy
- TTF SHA-256：`be33bc8d45ced30fa5c542f6f056565baf85003d4e079522110d76016f8a04e2`

TTF 从官方压缩包原样提取，未裁剪、转换或重命名字体内部信息；适用声明见同目录 `LICENSE.txt`。

Windows GDI 使用 name ID 1：`Alibaba PuHuiTi 3.0 55 Regular`；DirectWrite 使用 name ID 16：`Alibaba PuHuiTi 3.0`。以 Windows 平台 name 记录为准，不能使用 Mac 平台的同编号记录替代。

主程序和 peview 在创建窗口前使用 `FR_PRIVATE` 加载字体；DirectWrite 菜单单独建立私有字体集合。字体不安装到 Windows，程序退出后由系统释放。运行时先查找程序同级 `Resources/Fonts`，再查找父目录中的相同路径，以支持安装包内的 x86 辅助程序。

MSBuild、CMake、CustomBuildTool 和 Inno 打包白名单复制字体及本目录说明文件。安装包只在根目录保存一份 `Resources/Fonts`。

普通界面统一字体家族，保留原有字号、字重和 DPI 缩放；旧 `Font` 配置保留尺寸和样式但采用新家族。等宽数据视图与图标专用字体保留原用途；Windows 管理的标题栏、公共对话框和原生菜单回退仍遵循系统字体。1.5.7 已通过 Release 构建及插件导入静态匹配，尚未进行实窗验收。
