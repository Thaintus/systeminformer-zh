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
    match = re.search(r'^(?:static )?(?:VOID|PPH_STRING|BOOLEAN|ULONG)\s+'
                      + name + r'\([^;{}]*\)\s*\{', source, re.M)
    if not match:
        raise ValueError('Missing production function ' + name)
    return source[match.start():block(source, match.start())]


def fixture(source_root):
    tree = (source_root / 'SystemInformer/proctree.c').read_text('utf-8-sig')
    provider = (source_root / 'SystemInformer/procprv.c').read_text('utf-8-sig')
    floating = (source_root / 'SystemInformer/floatingball.c').read_text('utf-8-sig')
    render = (source_root / 'SystemInformer/include/floatingballrender.h').read_text('utf-8-sig')
    mini = (source_root / 'SystemInformer/miniinfo.c').read_text('utf-8-sig')
    globals_text = '\n'.join(re.findall(
        r'^static (?:PPH_HASHTABLE PhpSidFullNameCacheHashtable|'
        r'PH_QUEUED_LOCK PhpSidFullNameCacheLock|HDC GraphContext|'
        r'LONG GraphContextWidth|LONG GraphContextHeight|HBITMAP GraphOldBitmap|'
        r'HBITMAP GraphBitmap|PVOID GraphBits)\s*=.*?;', tree + '\n' + provider, re.M))
    captured = '\n\n'.join([
        function(tree, 'PhpNeedGraphContext'),
        re.search(r'typedef struct _PH_MIP_GRAPHS_SECTION\s*\{.*?\} PH_MIP_GRAPHS_SECTION, \*PPH_MIP_GRAPHS_SECTION;', mini, re.S)[0],
        function(mini, 'PhMipGraphsDeleteGraphContext'),
        function(mini, 'PhMipGraphsEnsureGraphContext'),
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
    allocate = 'PhpNeedGraphContext(customDraw->Dc, drawInfo.Width, drawInfo.Height);'
    begin = tree.index(allocate)
    graph_case = tree[begin:tree.index('case PHPRTLC_TIMELINE:', begin)]
    # Drawing and allocation share a fixture. Row-color selection uses a separate UI path.
    guards = re.finditer(r'\bif\s*\([^\n{}]*\bGraphBits\b[^\n{}]*\)\s*\{', graph_case)
    draw_blocks = [graph_case[m.start():block(graph_case, m.start())] for m in guards]
    draw_blocks = [body for body in draw_blocks if re.search(r'\bPhDrawGraphDirect(?:Ex)?\s*\(', body)
                   and re.search(r'\bBitBlt\s*\(', body)]
    if len(draw_blocks) != 1:
        raise ValueError('Expected one guarded graph draw and blit in the history columns')
    draw = allocate + '\n' + draw_blocks[0]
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
    parser.add_argument('--case', choices=('all', 'graph', 'sid'), default='all')
    parser.add_argument('--source-root', type=Path, default=ROOT)
    args = parser.parse_args()
    source, digest = fixture(args.source_root)
    with tempfile.TemporaryDirectory(prefix='systeminformer-process-runtime-', ignore_cleanup_errors=True) as directory:
        work = Path(directory)
        (work / 'fixture.c').write_text(source, encoding='utf-8', newline='\n')
        # Production uses assignment conditions; baseline captures may not use the lock mocks.
        command = ['cl', '/nologo', '/W4', '/WX', '/wd4706', '/wd4505', '/O2', '/std:c11', '/utf-8',
                   '/Fe:fixture.exe', 'fixture.c']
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
