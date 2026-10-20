# 开发约定

本说明对应 [HACKING.md](HACKING.md)。本地化专用流程见 [localization/README.md](localization/README.md)。

## 命名

函数、参数和全局变量使用 CamelCase，局部变量使用 lowerCamelCase，结构、枚举和联合体使用大写字母加下划线。名称通常使用合适的前缀：公共函数为 `Ph`，公共结构为 `PH_`，私有名称为 `Php`，也有 `Pha` 等变体。私有前缀通常在公共前缀末尾加 `p`。

不带前缀的函数和全局变量必须声明为 `static`；`static` 名称不要使用公共前缀。私有前缀不意味着必须声明为 `static`。在 C/C++ 实现文件内部声明的结构不必使用前缀。

## 类型与注解

除直接调用 Win32 API 外，优先使用项目类型：`BOOLEAN` 为 1 字节布尔值，`LOGICAL` 为 4 字节布尔值；`UCHAR`、`SHORT`/`USHORT`、`LONG`/`ULONG`、`LONG64`/`ULONG64` 分别表示 1、2、4、8 字节整数。字符使用 `CHAR`/`WCHAR`，字符串指针使用 `PSTR`/`PWSTR`。

布尔条件直接写 `if (booleanVariable)`，不与 `TRUE` 或 `FALSE` 比较。必要时用 `!!` 将值规范化为布尔值。函数和参数使用 SAL 注解，例如 `_In_`、`_Inout_`、`_Out_`。

不要声明 `volatile` 变量或参数；确有需要时，将指针转换为指向 `volatile` 的指针。

## 返回值与失败

常见成功判定包括返回 `TRUE` 的 `BOOLEAN`、通过 `NT_SUCCESS` 判定的 `NTSTATUS` 和通过 `HR_SUCCESS` 判定的 `HRESULT`。不要使用 `SUCCEEDED`，因为第三方可能用 `S_FALSE` 表示错误，项目需要与之区分。有些函数直接返回结果指针，失败时返回 `NULL`。

除特别说明外，函数失败时不修改 `_Out_` 输出参数。传入回调的函数即使最终失败，也可能已经调用回调，调用者不能假设失败意味着没有产生回调效果。

## 线程与同步

线程入口使用以下签名，通过 `PhCreateThread` 或 `PhCreateThreadEx` 创建：

```c
_Function_class_(USER_THREAD_START_ROUTINE)
NTSTATUS NTAPI NameOfRoutine(
    _In_ PVOID Parameter
    );
```

优先使用 queued lock。它体积小、性能高，支持读写锁，也可只使用独占获取/释放作为互斥锁。`PH_EVENT` 在实际需要等待时才创建内核事件。需要关闭期间的访问保护时使用 `PH_RUNDOWN_PROTECT`。条件变量可组合 queued lock 与 `PhPulseCondition`、`PhPulseAllCondition`、`PhWaitForCondition` 使用。

自定义低开销等待可使用 wake event：在循环中检查条件，必要时调用 `PhQueueWakeEvent` 并等待；条件变化时调用 `PhSetWakeEvent`。排队后若判断无需等待，也要设置 wake event，以保持状态一致。

## 集合

非侵入式容器包括 `PH_ARRAY`、`PH_LIST`、`PH_POINTER_LIST`、`PH_HASHTABLE`、`PH_CIRCULAR_BUFFER`、`RTL_AVL_TABLE` 和 `RTL_GENERIC_TABLE`。侵入式结构包括 `LIST_ENTRY`、`SINGLE_LIST_ENTRY`、`PH_AVL_LINKS` 和 `PH_HASH_ENTRY`。按顺序访问、链表、树或哈希查找需求选择容器，注意侵入式结构的节点属于调用者对象。

## 异常与内存

一般错误通过返回值表示；异常用于难以恢复的情况，例如无法获取锁或对象引用计数为负。`PhAllocate` 分配失败会抛出异常，通常不逐次检查返回值。`PhProbeAddress` 用异常报告无效地址，便于在单个 SEH 块中完成多项检查。仅表示程序逻辑错误的分支可使用 `STATUS_NOT_IMPLEMENTED` 异常或断言。

使用 `PhAllocate`/`PhFree` 分配和释放内存，复杂对象使用引用计数。自动释放池会在未来某个时刻解引用池内对象；可以保证当前函数执行期间对象有效，但不能把这个保证延伸到其他线程或任意全局状态。存入全局状态或传给其他线程前需要取得独立引用。

窗口过程或模态对话框可能重入消息循环；若回调期间对象可能被其他窗口过程释放，应在操作开始时取得引用，并在结束时释放。

`Allocate`/`Free` 用于分配和释放；`Create`/`Destroy` 通常用于创建和销毁对象；`Initialize`/`Delete` 通常用于调用者提供的存储。引用计数对象一般通过 `Create` 创建，最后通过解引用释放。

## 长度与字符串

`Length` 表示字节数；`Count` 表示元素数；`Index` 表示元素位置。向输出缓冲区返回以 NUL 结尾的字符串长度时，如无另行约定，应包含终止符。不要把 UTF-16 字节数误当成字符数。

字符串使用带引用计数的 `PH_STRING`，其内部同时保存字节长度和 NUL 终止符。创建示例：

```c
PPH_STRING myString = PhCreateString(L"My string");
```

字符串通常不可变；使用 `PhCreateString`/`PhCreateStringEx` 创建后，在指针尚未共享给其他函数或保存到全局状态之前，可以对新对象进行初始化修改。

`PhConcatStrings` 接受字符串数量和对应指针；`PhConcatStrings2` 用于拼接两个字符串；`PhFormatString` 接受格式与参数，例如：

```c
PPH_STRING newString = PhFormatString(L"%d: %s, %#x", 100, L"test", 0xff);
```

本地化时保留格式参数类型、顺序、字节/字符长度约定。不要把运行时本地化函数放进要求编译期常量的初始化器，也不要翻译内部名称、协议字段或真实系统数据。
