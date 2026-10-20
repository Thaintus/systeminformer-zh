# System Informer 内核组件

- 优化系统信息获取。
- 支持更深入的系统检查。
- 实时报告系统活动。
- 协助清除恶意软件。

## 安全

参阅[安全策略与流程](../SECURITY.zh-CN.md)。本文翻译对应 [README.md](README.md)。

驱动提供更广泛的系统访问能力，因此严格限制经过验证的调用方。访问权限取决于调用进程的状态，包括签名、权限及其他检查；不满足要求的客户端会被拒绝访问。

拟加载到 System Informer 中的二进制文件，需要使用构建流程与驱动内置密钥对生成的 `.sig`，或由 Microsoft、反恶意软件厂商签名。加载未签名模块会限制驱动访问。第三方插件受支持，但其签名不满足要求时，加载它们也会限制驱动访问。

驱动跟踪经过验证的客户端，限制系统中其他参与方的访问，并在进程遭到篡改时拒绝访问。这些机制旨在降低驱动启用时客户端被利用的风险。检测到篡改或利用行为后，客户端将被拒绝访问。

## 开发

原文介绍了开发环境中关闭安全启动（如适用）、启用调试和测试签名模式的方法，使客户端进程可调试，并允许使用测试签名密钥。原文命令如下：

```text
bcdedit /debug on
bcdedit /set testsigning on
```

开发者可为自己的环境生成密钥对。原文流程为：

1. 运行 `tools\CustomSignTool\bin\Release64\CustomSignTool.exe createkeypair kph.key public.key`。
2. 将 `kph.key` 复制到 `tools\CustomSignTool\resources`。
3. 将 `public.key` 的字节放入 [verify.c](verify.c) 的 `KphpPublicKeys` 数组。`KphKeyTypeProd` 不要求启用调试和测试签名；`KphKeyTypeTest` 要求启用这两项。
4. 使用 `tools\CustomBuildTool\bin\Release\amd64\CustomBuildTool.exe -dyndata` 重新生成动态数据。
5. 重新构建内核组件及用户模式组件。

放置新密钥后，必须重新生成动态数据并重新构建内核和用户模式组件。驱动使用公钥验证动态数据及用户模式二进制文件；遗漏这些步骤会导致驱动无法加载或连接。

完成上述流程后，构建会在输出二进制旁生成 `.sig`，开发者构建的驱动使用指定密钥进行验证。未通过常规构建流程生成的插件也需要自己的 `.sig`。

本次本地化工作仅补充文档，未执行上述命令，未安装驱动或变更系统安全设置。
