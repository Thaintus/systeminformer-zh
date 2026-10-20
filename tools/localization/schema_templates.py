"""Explicitly reviewed settings-help sentence templates and object labels."""
import re

WINDOWS = {
    "'Run As Package'": '运行程序包身份', "'Run As'": '运行身份', 'Big Pool': '大池',
    'Device Properties': '设备属性', 'Disk Devices': '磁盘设备', 'Find Handles/DLLs': '查找句柄/DLL',
    'Firmware': '固件', 'GPU details': 'GPU 详情', 'GPU nodes': 'GPU 节点',
    'Graphics Details': '图形详情', 'Graphics Nodes': '图形节点', 'NPU nodes': 'NPU 节点',
    'Network Devices': '网络设备', 'Object Manager': '对象管理器', 'Object Manager Properties': '对象管理器属性',
    'Ping': 'Ping', 'Pipe Enumeration': '管道枚举', 'Pool': '池', 'Reparse Points': '重解析点',
    'SMBIOS': 'SMBIOS', 'TPM': 'TPM', 'Traceroute': '路由跟踪', 'Wait Chain': '等待链',
    'Whois': 'Whois', 'Windows': '窗口', 'Working Set Watch': '工作集监视',
    'changelog': '变更日志', 'handle properties': '句柄属性', 'handle statistics': '句柄统计',
    'log': '日志', 'main': '主', 'memory editor': '内存编辑器', 'memory lists': '内存列表',
    'memory search results': '内存搜索结果', 'memory strings': '内存字符串', 'mini info': '迷你信息',
    'modified memory': '已修改内存', 'module service': '模块服务', 'options': '选项',
    'page file information': '分页文件信息', 'process properties': '进程属性',
    'segment heap': '段堆', 'segment locks': '段锁', 'service properties': '服务属性',
    'system information': '系统信息', 'thread stack': '线程堆栈', 'thread stacks': '线程堆栈',
    'token properties': '令牌属性', 'unloaded modules': '已卸载模块', 'user list': '用户列表',
    'window properties': '窗口属性', 'zombie processes': '僵尸进程',
}
LISTS = {
    'the disk tree list': '磁盘树列表',
    'the .NET assembly tree list': '.NET 程序集树列表', 'the .NET list': '.NET 列表',
    'the Find Handles/DLLs list': '查找句柄/DLL 列表', 'the VDM host list': 'VDM 宿主列表',
    'the WMI provider list': 'WMI 提供程序列表', 'the advanced options list': '高级选项列表',
    'the changelog list': '变更日志列表', 'the environment variable list': '环境变量列表',
    'the handle list': '句柄列表', 'the handle statistics list': '句柄统计列表',
    'the job list view': '作业列表', 'the log list view': '日志列表', 'the memory list': '内存列表',
    'the memory strings list': '内存字符串列表', 'the memory tree list': '内存树列表',
    'the modified memory list': '已修改内存列表', 'the module list': '模块列表',
    'the network list': '网络列表', 'the page file list': '分页文件列表',
    'the plugin manager list': '插件管理器列表', 'the process services list': '进程服务列表',
    'the process statistics groups': '进程统计分组', 'the process tree list': '进程树列表',
    'the segment heap list': '段堆列表', 'the segment locks list': '段锁列表',
    'the service list': '服务列表', 'the service tree list': '服务树列表', 'the thread list': '线程列表',
    'the thread stack list': '线程堆栈列表', 'the thread stacks list': '线程堆栈列表',
    'the token groups list': '令牌组列表', 'the token privileges list': '令牌权限列表',
    'the user list': '用户列表', 'the user notes database list': '用户备注数据库列表',
    'the window property list': '窗口属性列表', 'the window tree list': '窗口树列表',
    'the zombie processes list': '僵尸进程列表', 'memory search results': '内存搜索结果',
    'window properties': '窗口属性', 'window property storage': '窗口属性存储',
}
SEARCH = {
    'search boxes': '搜索框', 'the column chooser search boxes': '列选择器搜索框',
    'the Find Handles or DLLs search box': '查找句柄或 DLL 搜索框',
    'the monitor search box': '监视搜索框', 'the memory strings search box': '内存字符串搜索框',
    'the options search box': '选项搜索框', 'the environment search box': '环境变量搜索框',
    'the handles search box': '句柄搜索框', 'the memory search box': '内存搜索框',
    'the modules search box': '模块搜索框', 'the threads search box': '线程搜索框',
    'the WMI providers search box': 'WMI 提供程序搜索框', 'the packages search box': '程序包搜索框',
    'the thread stacks search box': '线程堆栈搜索框', 'the users search box': '用户搜索框',
}
COLORS = {
    'processes belonging to the current user': '当前用户的进程', 'system processes': '系统进程',
    'service processes': '服务进程', 'background processes': '后台进程',
    'processes that are part of a job': '作业中的进程', 'WOW64 (32-bit on 64-bit) processes': 'WOW64（64 位系统上的 32 位）进程',
    'WOW64 processes': 'WOW64 进程', 'processes being debugged': '正在调试的进程',
    'elevated (admin) processes': '已提升权限（管理员）的进程', 'elevated processes': '已提升权限的进程',
    'filtered handles': '已筛选句柄', 'immersive (UWP) processes': '沉浸式（UWP）进程',
    'UIAccess processes': 'UIAccess 进程', 'Pico (WSL) processes': 'Pico（WSL）进程',
    'suspended processes': '已挂起进程', '.NET processes': '.NET 进程',
    'packed/compressed images': '加壳/压缩映像', 'processes with low image coherency': '映像一致性较低的进程',
    'partially suspended processes': '部分挂起的进程', 'GUI threads': 'GUI 线程',
    'relocated modules': '已重定位模块', 'protected handles': '受保护句柄',
    'protected inheritable handles': '受保护的可继承句柄', 'protected processes': '受保护进程',
    'inheritable handles': '可继承句柄', 'processes in Efficiency Mode': '效率模式中的进程',
    'disabled services': '已禁用服务', 'stopped services': '已停止服务', 'unknown items': '未知项目',
    'system frames in thread stacks': '线程堆栈中的系统帧', 'user frames in thread stacks': '线程堆栈中的用户帧',
    'inline frames in thread stacks': '线程堆栈中的内联帧',
    'Kernel CPU usage in graphs': '图表中的内核 CPU 使用率', 'User CPU usage in graphs': '图表中的用户 CPU 使用率',
    'I/O Read/Other usage in graphs': '图表中的 I/O 读取/其他使用量', 'I/O Write usage in graphs': '图表中的 I/O 写入使用量',
    'Private Bytes in graphs': '图表中的私有字节', 'Physical Memory in graphs': '图表中的物理内存',
    'Power Usage in graphs': '图表中的功耗', 'Temperature in graphs': '图表中的温度', 'Fan RPM in graphs': '图表中的风扇转速',
}


def translate(text):
    for pattern, names, template in (
        (r'Setting: Stores the position of the (.+) window\.', WINDOWS, '设置：保存{}窗口的位置。'),
        (r'Setting: Stores the size of the (.+) window\.', WINDOWS, '设置：保存{}窗口的大小。'),
        (r'Setting: Stores (?:the )?column configuration for (.+)\.', LISTS, '设置：保存{}的列配置。'),
        (r'Setting: Stores (?:the )?sorting configuration for (.+)\.', LISTS, '设置：保存{}的排序配置。'),
        (r'Setting: Stores (?:the )?group expansion states for (.+)\.', LISTS, '设置：保存{}的分组展开状态。'),
        (r'Setting: Stores flags for (.+)\.', LISTS, '设置：保存{}的标志。'),
        (r'Setting: Stores flags controlling the display of (.+)\.', LISTS, '设置：保存控制{}显示的标志。'),
        (r'Setting: Enables regular expression support in (.+)\.', SEARCH, '设置：在{}中启用正则表达式。'),
        (r'Setting: Enables case-sensitive matching in (.+)\.', SEARCH, '设置：在{}中启用区分大小写的匹配。'),
        (r'Setting: Enables highlighting of (.+)\.', COLORS, '设置：启用{}高亮。'),
        (r'Setting: Color used for (.+)\.', COLORS, '设置：{}使用的颜色。'),
    ):
        match = re.fullmatch(pattern, text)
        if match:
            name = names.get(match[1]) or names.get('the ' + match[1])
            if name:
                return template.format(name)
    return None
