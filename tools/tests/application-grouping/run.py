"""Compile current application grouping C with real phlib objects and fake UI endpoints."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]
TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|L?"(?:[^"\\]|\\.)*"|L?\'(?:[^\'\\]|\\.)*\'|[{}]', re.S)


def function(source, name):
    match = re.search(r'^(?:(?:static|FORCEINLINE) )?(?:VOID|BOOLEAN|FLOAT|ULONG64|ULONG|UCHAR|HANDLE|NTSTATUS|const SYSTEM_PROCESS_INFORMATION\*|PPH_\w+|int __cdecl)\s+(?:NTAPI )?' + name + r'\([^;{}]*\)\s*\{', source, re.M)
    if not match:
        raise ValueError('Missing production definition ' + name)
    depth = 0
    for token in TOKEN.finditer(source, source.index('{', match.start())):
        if token[0] == '{':
            depth += 1
        elif token[0] == '}':
            depth -= 1
            if not depth:
                return source[match.start():token.end()]
    raise ValueError('Unclosed production definition ' + name)


def section(source, first, last):
    start = source.index(first)
    return source[start:source.index(last, start) + len(last)]


def telemetry():
    directory = ROOT / 'plugins/ExtendedTools'
    header = (directory / 'exttools.h').read_text('utf-8-sig')
    tree = (directory / 'treeext.c').read_text('utf-8-sig')
    disk = (directory / 'disktab.c').read_text('utf-8-sig')
    parts = ['\n'.join(re.findall(r'^#define (?:ETPRTNC_|ETNETNC_|ETDSTNC_|HISTORY_SIZE)\w*[^\n]*', header, re.M))]
    counters = (directory / 'counters.c').read_text('utf-8-sig')
    network = (ROOT / 'SystemInformer/netprv.c').read_text('utf-8-sig')
    etw = (directory / 'etwstat.c').read_text('utf-8-sig')
    for source, names in ((header, ('ET_DISK_ITEM', 'ET_DISK_NODE')),
                          ((directory / 'etwmon.h').read_text('utf-8-sig'), ('ET_ETW_NETWORK_EVENT',)),
                          ((directory.parent / 'include/extendedtoolsintf.h').read_text('utf-8-sig'), ('EXTENDEDTOOLS_PROCESS_IO',)),
                          (counters, ('ET_GPU_TOTAL_COUNTER', 'ET_GPU_ENGINE_COUNTER', 'ET_GPU_PROCESS_COUNTER',
                                      'ET_GPU_ADAPTER_COUNTER', 'ET_GPU_ENGINE_PERFCOUNTER', 'ET_GPU_PROCESS_PERFCOUNTER'))):
        for name in names:
            parts.append(re.search(r'typedef struct [^\n{]*_' + name + r'\s*\{.*?\} ' + name + r', \*P' + name + ';', source, re.S)[0])
    # Use the same layouts as the plugin for sampling, cache invalidation and peak queries.
    parts.append(section(header, 'typedef enum _ET_FIREWALL_STATUS', '} ET_NETWORK_BLOCK, *PET_NETWORK_BLOCK;'))
    parts.append('static LIST_ENTRY EtNetworkBlockListHead, EtProcessBlockListHead, EtProcessNodeListHead;')
    parts.append('static PPH_HASH_ENTRY PhNetworkHashSet[256] = PH_HASH_SET_INIT;')
    parts.extend(function(network, name) for name in ('PhpMatchesNetworkItem', 'PhpHashNetworkKey', 'PhpLookupNetworkItem',
                                                          'PhpMatchNetworkConnections'))
    parts.append('#define PhReferenceNetworkItem PhpLookupNetworkItem')
    parts.append(function(etw, 'EtpReferenceNetworkItem'))
    parts.append('#undef PhReferenceNetworkItem')
    parts.append(function(etw, 'EtEtwNetworkItemsUpdatedCallback'))
    parts.append(function(header, 'EtInvalidateProcessTextCache'))
    parts.append(function((directory / 'utils.c').read_text('utf-8-sig'), 'EtFormatCellText'))
    parts.append('''static BOOLEAN EtEtwEnabled, EtDiskCountersEnabled, EtGpuEnabled, EtNpuEnabled, EtFwEnabled;
static ULONG EtEtwStatus, EtRateIntervalMs, EtWindowsVersion;
static volatile LONG EtEtwConsumerActive;
static ET_PROCESS_BLOCK ProcessSamples[2];
static ET_NETWORK_BLOCK NetworkSamples[2];
static PPH_PROCESS_ITEM SampleProcesses[2];
static PET_PROCESS_BLOCK EtGetProcessBlock(PPH_PROCESS_ITEM Item) { return &ProcessSamples[Item == SampleProcesses[0] ? 0 : 1]; }
static PET_NETWORK_BLOCK EtGetNetworkBlock(PPH_NETWORK_ITEM Item) { return &NetworkSamples[Item->ProcessId == UlongToHandle(1) ? 0 : 1]; }
''')
    main = (directory / 'main.c').read_text('utf-8-sig')
    parts.extend(function(main, name) for name in (
        'ProcessItemAddedCallback', 'ProcessItemRemovedCallback', 'ProcessNodeCreateCallback',
        'ProcessNodeDeleteCallback', 'NetworkItemAddedCallback', 'NetworkItemRemovedCallback'))
    parts += [function(etw, 'EtLookupProcessIoStatistics'),
              function((directory / 'utils.c').read_text('utf-8-sig'), 'EtCalculateRate'),
              function(tree, 'EtpQueryNetworkApplicationValue'), function(tree, 'EtApplicationGroupValueCallback'),
              function(disk, 'EtpDiskApplicationIdentity'), function(disk, 'EtpDiskApplicationValue')]
    # Inject sampled values directly, using the real counter tables and aggregation code.
    parts.append('''typedef struct { LUID AdapterLuid; ULONG NodeCount, FirstNodeIndex; } ETP_GPU_ADAPTER, *PETP_GPU_ADAPTER;
typedef ETP_GPU_ADAPTER *PETP_NPU_ADAPTER;
static PPH_LIST EtpGpuAdapterList, EtpNpuAdapterList;''')
    parts.append(function((directory / 'gpumon.c').read_text('utf-8-sig'), 'EtGetGpuAdapterIndexFromNodeIndex'))
    parts.append(function((directory / 'npumon.c').read_text('utf-8-sig'), 'EtGetNpuAdapterIndexFromNodeIndex'))
    parts.extend(re.findall(r'^(?:PPH_HASHTABLE|PH_QUEUED_LOCK) EtGpu\w+ = [^;]+;', counters, re.M))
    parts.extend(function(counters, name) for name in (
        'EtGpuTotalEqualFunction', 'EtGpuTotalHashFunction', 'EtGpuRunningTimeEqualFunction',
        'EtGpuRunningTimeHashFunction', 'EtGpuProcessEqualFunction', 'EtGpuProcessHashFunction',
        'EtGpuAdapterDedicatedEqualFunction', 'EtGpuAdapterDedicatedHashFunction',
        'EtGpuCreatePerfCounterHashTables', 'EtGpuDeletePerfCounterHashTables', 'EtGpuResetHashtables',
        'EtPerfCounterProcessGpuEngineUtilizationCounter', 'EtpSummarizeGpuEngines',
        'EtPerfCounterGpuProcessUtilizationCounter', 'EtpLookupProcessGpuMemoryCounters',
        'EtpLookupProcessGpuUtilization', 'EtpLookupTotalGpuUtilization', 'EtpLookupTotalGpuEngineUtilization',
        'EtLookupTotalGpuEngineUtilization', 'EtLookupTotalNpuEngineUtilization',
        'EtLookupProcessGpuEngineUtilization', 'EtLookupTotalGpuAdapterUtilization', 'EtLookupTotalGpuAdapterEngineUtilization'))
    return '\n\n'.join(parts).encode('utf-8')


def refresh():
    parts = ['static PPH_HASHTABLE PhServiceHashtable;']
    for file, names in (
        ('thrdprv', ('PhpThreadHashtableEqualFunction', 'PhpThreadHashtableHashFunction', 'PhpLookupThreadItem',
                     'PhpMarkSnapshotThreads')),
        ('modprv', ('PhpModuleHashtableEqualFunction', 'PhpModuleHashtableHashFunction', 'PhpLookupModuleItem',
                    'PhpEnumModulesCallback')),
        ('srvprv', ('PhpServiceHashtableEqualFunction', 'PhpServiceHashtableHashFunction', 'PhpLookupServiceItem',
                    'PhpLookupServiceEntry')),
        ('hndlprv', ('PhCompareHandleItem', 'PhHashHandleItem', 'PhpLookupHandleItem', 'PhpAddHandleItem',
                     'PhpMatchesHandleSnapshot')),
    ):
        source = (ROOT / 'SystemInformer' / (file + '.c')).read_text('utf-8-sig')
        parts.extend(function(source, name) for name in names)

    parts.append(function((ROOT / 'SystemInformer/memlist.c').read_text('utf-8-sig'), 'PhpDestroyMemoryNode'))
    parts.append(function((ROOT / 'SystemInformer/modlist.c').read_text('utf-8-sig'), 'PhpDestroyModuleNode'))
    props = (ROOT / 'SystemInformer/procprp.c').read_text('utf-8-sig')
    parts.extend(function(props, name) for name in (
        'PhAddProcessPropPage', 'PhpProcessPropContextDeleteProcedure', 'PhpProcessPropPageContextDeleteProcedure'))
    modal = section(props, '#ifndef PH_PROPSHEET_NEW\n    startPage =', '    PhDereferenceObject(PropContext);')
    parts.append('static VOID TestModalHost(PPH_PROCESS_PROPCONTEXT PropContext)\n{\n' + modal + '\n}')
    tree = (ROOT / 'SystemInformer/memsrcht.c').read_text('utf-8-sig')
    parts.append(next(line for line in tree.splitlines() if line.startswith('#define PH_MEMSTRINGS_FILTER_TIMER ')))
    parts.append(section(tree, 'typedef struct _PH_MEMSTRINGS_SETTINGS', '} PH_MEMSTRINGS_SEARCH_CONTEXT, *PPH_MEMSTRINGS_SEARCH_CONTEXT;'))
    parts.extend(function(tree, name) for name in (
        'PhpAllocateStringNode', 'PhpFlushLocalStringsBatch', 'PhpFreeMemoryStringsStorage',
        'PhpMemoryStringsUpdateInterval', 'PhpAddPendingMemoryStringsNodes', 'PhpCopyFilteredMemoryStringsNodes',
        'PhpClearMemoryStringsNodeList'))
    parts.append(section(tree, '#define SORT_FUNCTION(Column)', function(tree, 'PhpSortMemoryStrings')))
    return '\n\n'.join(parts).encode('utf-8')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--arch', choices=('x64', 'x86'), default='x64')
    parser.add_argument('--configuration', choices=('Debug', 'Release'), default='Release')
    parser.add_argument('--vcvars', type=Path, default=Path('C:/BuildTools/ScrcpyGUI/VC/Auxiliary/Build/vcvarsall.bat'))
    args = parser.parse_args()
    captures = {name: (ROOT / 'SystemInformer' / name).read_bytes() for name in ('procgrp.c', 'appgroup.c')}
    captures['telemetry'] = telemetry()
    captures['refresh'] = refresh()
    strings = (ROOT / 'SystemInformer/memsrcht.c').read_text('utf-8-sig')
    captures['workers'] = '\n\n'.join((
        section(strings, 'typedef struct _PH_MEMSTRINGS_WORKER_CONTEXT', '} PH_MEMSTRINGS_WORKER_CONTEXT, *PPH_MEMSTRINGS_WORKER_CONTEXT;'),
        function(strings, 'PhpMemoryStringSearchTreeCallback'),
        function(strings, 'PhpMemoryStringSearchTreeNextBufferParallel'),
        function(strings, 'PhpMemoryStringsWorkerThread'),
        function(strings, 'PhpMemorySearchStringsThread'),
    )).encode('utf-8')
    support = (ROOT / 'SystemInformer/appsup.c').read_text('utf-8-sig')
    captures['filters'] = '\n\n'.join(function(support, name) for name in (
        'PhInitializeTreeNewFilterSupport', 'PhDeleteTreeNewFilterSupport', 'PhAddTreeNewFilter',
        'PhRemoveTreeNewFilter', 'PhApplyTreeNewFiltersToNode', 'PhApplyTreeNewFilters')).encode('utf-8')
    provider = (ROOT / 'SystemInformer/procprv.c').read_text('utf-8-sig')
    captures['native'] = '\n\n'.join(function(provider, name) for name in
        ('PhpUpdateProcessNetworkCounters', 'PhpUpdateProcessControlFlowGuard')).encode('utf-8')
    process_tree = (ROOT / 'SystemInformer/proctree.c').read_text('utf-8-sig')
    captures['displayhash'] = '\n\n'.join(function(process_tree, name) for name in
        ('PhpApplicationDisplayGroupEqual', 'PhpApplicationDisplayGroupHash')).encode('utf-8')
    etw = (ROOT / 'plugins/ExtendedTools/etwstat.c').read_text('utf-8-sig')
    captures['snapshot'] = '\n\n'.join((function(provider, 'PhGetProcessProviderSnapshot'),
                                        function(etw, 'EtpUpdateProcessInformation'),
                                        function(etw, 'EtThreadIdToProcessId'))).encode('utf-8')
    stats = (ROOT / 'SystemInformer/prpgstat.c').read_text('utf-8-sig')
    context = (ROOT / 'SystemInformer/include/procprpp.h').read_text('utf-8-sig')
    captures['energy'] = '\n\n'.join((
        section(context, '#define PH_PROCESS_STATISTICS_SAMPLE_LIMIT', '} PH_STATISTICS_CONTEXT, *PPH_STATISTICS_CONTEXT;'),
        function(provider, 'PhGetProcessSnapshotNetworkBytes'),
        function(stats, 'PhpEnergyStateDurationToTicks'), function(stats, 'PhpEnergyTimelineActiveTimeToTicks'),
        function(stats, 'PrintProcessExtendedEnergyValues'), function(stats, 'PhpUpdateProcessEnergyStatistics'),
    )).encode('utf-8')
    network = ROOT / 'plugins/NetworkTools'
    tools = (network / 'main.c').read_text('utf-8-sig')
    header = (network / 'nettools.h').read_text('utf-8-sig')
    captures['tcp'] = '\n\n'.join((
        section(header, 'typedef enum _NETWORK_COLUMN_ID', '} NETWORK_EXTENSION, *PNETWORK_EXTENSION;'),
        'static NETWORK_EXTENSION TestExtension;',
        '#define GetNetworkItemExtension(Item) (&TestExtension)',
        function(tools, 'NetworkItemAddedCallback'), function(tools, 'NetworkItemRemovedCallback'),
        function(tools, 'NetworkGetStatsText'), function(tools, 'NetworkItemDeleteCallback'),
    )).encode('utf-8')
    country = (network / 'country.c').read_text('utf-8-sig')
    captures['geocache'] = '\n\n'.join((
        section(country, 'static PPH_HASHTABLE NetworkToolsGeoDbCacheHashtable',
                '} GEODB_IPADDR_CACHE_ENTRY, *PGEODB_IPADDR_CACHE_ENTRY;'),
        function(country, 'NetworkToolsGeoDbCacheHashtableEqualFunction'),
        function(country, 'NetworkToolsGeoDbCacheHashtableHashFunction'),
        function(country, 'LookupCountryCodeEx'), function(country, 'NetworkToolsGeoDbFlushCache'),
    )).encode('utf-8')
    captures['etw'] = function((ROOT / 'plugins/ExtendedTools/etwmon.c').read_text('utf-8-sig'), 'EtpEtwMonitorThreadStart').encode('utf-8')
    mini = (ROOT / 'SystemInformer/miniinfo.c').read_text('utf-8-sig')
    assign = mini[mini.index('case MiListSectionAssignSortData:', mini.index('BOOLEAN PhMipCpuListSectionCallback')):]
    assign = assign[assign.index('{'):assign.index('\n        return TRUE;')]
    captures['mini'] = ('static VOID TestCpuAssign(PVOID Parameter1) { do ' + assign + ' while (0); }\n' + '\n'.join(function(mini, name) for name in ('PhMipCpuListSectionProcessCompareFunction', 'PhMipCpuListSectionNodeCompareFunction'))).encode('utf-8')
    with tempfile.TemporaryDirectory(prefix='si-application-groups-', ignore_cleanup_errors=True) as directory:
        work = Path(directory)
        for name, contents in captures.items():
            (work / (name + '.inc')).write_bytes(contents)
        (work / 'fixture.c').write_bytes((Path(__file__).parent / 'test_application_groups.c').read_bytes())
        suffix = '64' if args.arch == 'x64' else '32'
        command = ['cl', '/nologo', '/W3', '/std:clatest', '/utf-8', '/Gz', '/D_PHLIB_', '/DUNICODE', '/D_UNICODE']
        command += ['/MTd', '/DDEBUG', '/D_DEBUG'] if args.configuration == 'Debug' else ['/MT']
        command += ['/I' + str(ROOT / path) for path in ('SystemInformer/include', 'phlib/include', 'phnt/include', 'kphlib/include')]
        command += ['fixture.c', '/link', '/LIBPATH:' + str(ROOT / ('phlib/bin/' + args.configuration + suffix))]
        command += ['phlib.lib', 'winhttp.lib', 'ntdll.lib', 'kernel32.lib', 'user32.lib', 'gdi32.lib', 'gdiplus.lib', 'winspool.lib', 'comdlg32.lib', 'advapi32.lib', 'shell32.lib', 'ole32.lib', 'oleaut32.lib', 'uuid.lib', 'odbc32.lib', 'odbccp32.lib', '/out:fixture.exe']
        script = '@echo off\ncall "' + str(args.vcvars) + '" ' + args.arch + ' >nul\nif errorlevel 1 exit /b %errorlevel%\n'
        script += subprocess.list2cmdline(command) + '\nexit /b %errorlevel%\n'
        (work / 'compile.cmd').write_text(script, encoding='utf-8')
        subprocess.run([os.environ.get('ComSpec', 'cmd'), '/d', '/c', str(work / 'compile.cmd')], cwd=work, check=True)
        subprocess.run([str(work / 'fixture.exe')], cwd=work, check=True)
    for name, contents in captures.items():
        print(name, 'SHA256:', hashlib.sha256(contents).hexdigest())
    print('Scope: production classifier and detail grouping adapter; real phlib objects, fake UI, no application launch')


if __name__ == '__main__':
    main()

