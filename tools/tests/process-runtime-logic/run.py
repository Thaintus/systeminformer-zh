"""Exercise production graph-buffer and SID-cache code with fault/concurrency mocks.

Only the standalone fixture is compiled. No application, plugin, GUI or real
process-control endpoint is built or launched.
"""
import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]
TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|L?"(?:[^"\\]|\\.)*"|'
                   r"L?'(?:[^'\\]|\\.)*'|[{}]", re.S)


def block(source, start):
    depth = 0
    for token in TOKEN.finditer(source, source.index('{', start)):
        if token.group() == '{':
            depth += 1
        elif token.group() == '}':
            depth -= 1
            if not depth:
                return token.end()
    raise ValueError('Unclosed production block')


def function(source, name):
    match = re.search(r'^(?:(?:static|FORCEINLINE) )?(?:VOID|PPH_STRING|BOOLEAN|ULONG)\s+'
                      + name + r'\([^;{}]*\)\s*\{', source, re.M)
    if not match:
        raise ValueError('Missing production function ' + name)
    return source[match.start():block(source, match.start())]


def fixture(source_root):
    tree = (source_root / 'SystemInformer/proctree.c').read_text('utf-8-sig')
    support_header = (source_root / 'SystemInformer/include/appsup.h').read_text('utf-8-sig')
    treenew = (source_root / 'phlib/treenew.c').read_text('utf-8-sig')
    tree_header = (source_root / 'SystemInformer/include/proctree.h').read_text('utf-8-sig')
    provider = (source_root / 'SystemInformer/procprv.c').read_text('utf-8-sig')
    floating = (source_root / 'SystemInformer/floatingball.c').read_text('utf-8-sig')
    render = (source_root / 'SystemInformer/include/floatingballrender.h').read_text('utf-8-sig')
    mini = (source_root / 'SystemInformer/miniinfo.c').read_text('utf-8-sig')
    sysinfo = (source_root / 'SystemInformer/sysinfo.c').read_text('utf-8-sig')
    sysinfo_header = (source_root / 'SystemInformer/include/sysinfo.h').read_text('utf-8-sig')
    guisup = (source_root / 'phlib/include/guisup.h').read_text('utf-8-sig')
    extension = source_root / 'plugins/ExtendedTools'
    header = (extension / 'exttools.h').read_text('utf-8-sig')
    plugin = (extension / 'main.c').read_text('utf-8-sig')
    history = header[header.index('typedef struct _ET_ZERO_HISTORY'):header.index('#undef ET_DEFINE_PROCESS_HISTORY')]
    globals_text = '\n'.join(re.findall(
        r'^static (?:PPH_HASHTABLE PhpSidFullNameCacheHashtable|'
        r'PH_QUEUED_LOCK PhpSidFullNameCacheLock)\s*=.*?;', provider, re.M))
    captured = '\n\n'.join([
        guisup[guisup.index('typedef struct _PH_ICON_BITMAP'):guisup.index('typedef enum _PH_IMAGE_FORMAT_TYPE')],
        history,
        '#undef ET_DEFINE_PROCESS_HISTORY',
        'ET_ZERO_HISTORY EtZeroHistory;',
        function(plugin, 'EtFreeProcessHistory'),
        *re.findall(r'^static (?:FLOAT|ULONG64) PhpZero\w+History\[\d+\];', provider, re.M),
        function(provider, 'PhpInitializeProcessHistories'),
        function(provider, 'PhpDeleteProcessHistories'),
        function(provider, 'PhpUpdateProcessCpuHistory'),
        function(support_header, 'PhpCacheTreeNewText'),
        function(support_header, 'PhpClearTreeNewTextCache'),
        function(treenew, 'PhTnpGetCellText'),
        function(tree, 'PhpSetProcessTreeHeaderCache'),
        re.search(r'^#define PHPRTLC_CPUHISTORY \d+', tree_header, re.M)[0],
        function(tree, 'PhpPrepareProcessGraph'),
        re.search(r'typedef struct _PH_SI_GRAPH_BITMAP\s*\{.*?\} PH_SI_GRAPH_BITMAP, \*PPH_SI_GRAPH_BITMAP;', sysinfo_header, re.S)[0],
        function(sysinfo, 'PhSiDeleteGraphBitmap'),
        function(sysinfo, 'PhSiEnsureGraphBitmap'),
        re.search(r'typedef enum _PH_MIP_GRAPH_ROW_KIND\s*\{.*?\} PH_MIP_GRAPH_ROW_KIND;', mini, re.S)[0],
        re.search(r'typedef struct _PH_MIP_GRAPHS_SECTION\s*\{.*?\} PH_MIP_GRAPHS_SECTION, \*PPH_MIP_GRAPHS_SECTION;', mini, re.S)[0],
        function(provider, 'PhpSidFullNameCacheHashtableEqualFunction'),
        function(provider, 'PhpSidFullNameCacheHashtableHashFunction'),
        function(provider, 'PhpGetSidFullNameCached'),
        function(provider, 'PhpGetSidFullNameCachedSlow'),
        function(provider, 'PhpBulkResolveSidsToCache'),
        function(provider, 'PhpFlushSidFullNameCache'),
        re.search(r'^#define PH_FBP_RENDER_SCALE \d+', render, re.M)[0],
        re.search(r'^#define FBP_RENDER_SCALE \w+', floating, re.M)[0],
        re.search(r'typedef struct _PH_FBP_INK_CACHE\s*\{.*?\} PH_FBP_INK_CACHE;', floating, re.S)[0],
        re.search(r'typedef struct _PH_FBP_FONT_CACHE\s*\{.*?\} PH_FBP_FONT_CACHE;', floating, re.S)[0],
        re.search(r'typedef struct _PH_FBP_RENDER_CACHE\s*\{.*?\} PH_FBP_RENDER_CACHE;', floating, re.S)[0],
        'static PH_FBP_RENDER_CACHE PhFbpRender;',
        function(floating, 'PhpFbpDeleteRenderCache'),
        function(floating, 'PhpFbpReleaseRenderCache'),
        function(floating, 'PhpFbpPrepareRenderCache')])
    begin = tree.index('if (PhSiEnsureGraphBitmap(graph, customDraw->Dc, drawInfo.Width, drawInfo.Height))')
    draw = tree[begin:block(tree, begin)]
    if 'PhDrawGraphDirectEx(' not in draw or 'BitBlt(' not in draw:
        raise ValueError('Expected a guarded graph draw and blit in the history columns')
    support = (Path(__file__).parent / 'test_runtime.c').read_text('utf-8')
    generated = support.replace('/* CAPTURED_GLOBALS */', globals_text) \
        .replace('/* CAPTURED_PRODUCTION */', captured) \
        .replace('/* CAPTURED_GRAPH_DRAW */', draw)
    digest = hashlib.sha256((globals_text + captured + draw).encode()).hexdigest()
    return generated, digest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--vcvars', type=Path)
    parser.add_argument('--arch', choices=('x64', 'x86'), default='x64')
    parser.add_argument('--case', choices=('all', 'graph', 'sid', 'history', 'cache'), default='all')
    parser.add_argument('--source-root', type=Path, default=ROOT)
    args = parser.parse_args()
    source, digest = fixture(args.source_root)
    with tempfile.TemporaryDirectory(prefix='systeminformer-process-runtime-', ignore_cleanup_errors=True) as directory:
        work = Path(directory)
        (work / 'fixture.c').write_text(source, encoding='utf-8', newline='\n')
        # Production uses assignment conditions; baseline captures may not use the lock mocks.
        command = ['cl', '/nologo', '/W4', '/WX', '/wd4706', '/wd4505', '/O2', '/std:c11', '/utf-8',
                   '/I' + str(args.source_root.resolve() / 'phlib/include'), '/Fe:fixture.exe', 'fixture.c']
        if args.vcvars:
            script = '@echo off\ncall "' + str(args.vcvars.resolve()) + '" ' + args.arch + ' >nul\n'
            script += 'if errorlevel 1 exit /b %errorlevel%\n'
            script += subprocess.list2cmdline(command) + '\nexit /b %errorlevel%\n'
            (work / 'compile.cmd').write_text(script, encoding='utf-8')
            subprocess.run([os.environ.get('ComSpec', 'cmd'), '/d', '/c', str(work / 'compile.cmd')], cwd=work, check=True)
        else:
            subprocess.run(command, cwd=work, check=True)
        subprocess.run([str(work / 'fixture.exe'), args.case], cwd=work, check=True, timeout=30)
    print('Captured production SHA256:', digest)
    print('Scope: mock GDI/LSA, real worker threads, production function bodies; no GUI/process control')


if __name__ == '__main__':
    main()
