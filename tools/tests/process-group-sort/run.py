"""Run current process-group comparator source against synthetic process data.

Extracts production function bodies on each run. No System Informer binary is
built or launched, and no actual processes or application settings are touched.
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


def body(source, start):
    begin = source.index('{', start)
    depth = 0
    for token in TOKEN.finditer(source, begin):
        if token.group() == '{':
            depth += 1
        elif token.group() == '}':
            depth -= 1
            if not depth:
                return source[begin:token.end()]
    raise ValueError('Unclosed production block')


def function(source, name):
    match = re.search(r'^(?:(?:static|FORCEINLINE)\s+)?(?:VOID|PPHP_PROCESS_DISPLAY_GROUP|LONG|PHP_GROUP_VALUE_TYPE|'
                      r'PPHP_PROCESS_DISPLAY_VALUE|_CoreCrtNonSecureSearchSortCompareFunction|int __cdecl)\s+'
                      + name + r'\([^;{}]*\)\s*\{', source, re.M)
    if not match:
        raise ValueError('Missing production function ' + name)
    return source[match.start():source.index('{', match.start())] + body(source, match.start())


def fixture():
    source = (ROOT / 'SystemInformer/proctree.c').read_text('utf-8-sig')
    header = (ROOT / 'SystemInformer/include/proctree.h').read_text('utf-8-sig')
    null_header = (ROOT / 'phlib/include/phbasesup.h').read_text('utf-8-sig')
    sort_header = (ROOT / 'phlib/include/phsup.h').read_text('utf-8-sig')
    columns = '\n'.join(re.findall(r'^#define PHPRTLC_\w+\s+\d+\s*$', header, re.M))
    value_type = re.search(r'typedef enum _PHP_GROUP_VALUE_TYPE\s*\{.*?\}\s*PHP_GROUP_VALUE_TYPE;', source, re.S)
    if not value_type:
        raise ValueError('Missing group value declaration')
    macro_start = source.index('#define SORT_FUNCTION(Column)')
    macro_end = source.index('_Function_class_(PH_CM_POST_SORT_FUNCTION)', macro_start)
    macros = source[macro_start:macro_end]
    getter = function(source, 'PhpGetProcessTreeSortFunction')
    getter_index = source.index(getter)
    table_names = re.findall(r'SORT_FUNCTION\((\w+)\)', getter)
    maximum = int(re.search(r'^#define PHPRTLC_MAXIMUM (\d+)', header, re.M)[1])
    if len(table_names) != maximum or macro_start >= getter_index:
        raise ValueError('Sort table does not match the header, or precedes its macro definition')
    if '#undef SORT_FUNCTION' in source[macro_start:getter_index]:
        raise ValueError('SORT_FUNCTION is undefined before the shared table')
    if len(re.findall(r'sortFunctions\[\]\s*=', source)) != 1:
        raise ValueError('Expected one shared native comparator table')
    if 'compare = PhpGetProcessTreeSortFunction(column)' not in source or \
            'sortFunction = PhpGetProcessTreeSortFunction(sortColumn)' not in source:
        raise ValueError('Grouped and ordinary views must both use the shared getter')

    native_names = ('Pid', 'BasePriority', 'SessionId', 'StartTime', 'TotalCpuTime',
                    'KernelCpuTime', 'UserCpuTime', 'RelativeStartTime', 'HexPid')
    native = []
    for name in native_names:
        match = re.search(r'^BEGIN_SORT_FUNCTION\(' + name + r'\).*?^END_SORT_FUNCTION', source, re.M | re.S)
        if not match:
            raise ValueError('Missing native comparator ' + name)
        native.append(match[0])
    stubs = '\n'.join('static int __cdecl PhpProcessTreeNewCompare' + name +
                      '(const void *a, const void *b) { (void)a; (void)b; '
                      'fprintf(stderr, "Unexpected native endpoint: ' + name + '\\n"); exit(2); }'
                      for name in sorted(set(table_names) - set(native_names)))
    captures = [function(source, 'PhpRebuildProcessDisplayGroupIndex'),
                function(source, 'PhpFindProcessDisplayGroup'),
                function(null_header, 'PhCompareStringWithNull'),
                function(sort_header, 'PhModifySort'), value_type[0],
                re.search(r'typedef struct _PHP_PROCESS_DISPLAY_VALUE\s*\{.*?\}\s*PHP_PROCESS_DISPLAY_VALUE, \*PPHP_PROCESS_DISPLAY_VALUE;', source, re.S)[0],
                function(source, 'PhpFindProcessDisplayValue'),
                function(source, 'PhpGetProcessDisplayValue'),
                function(source, 'PhpGetProcessDisplayTotal'), macros,
                function(source, 'PhpProcessTreeNewPostSortFunction'), *native, stubs, getter,
                function(source, 'PhpCompareProcessDisplayNodes')]
    captured = '\n\n'.join(captures)
    support = (Path(__file__).parent / 'test_sort.c').read_text('utf-8')
    return support.replace('/* CAPTURED_COLUMNS */', columns) \
        .replace('/* CAPTURED_PRODUCTION */', captured), hashlib.sha256(captured.encode()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--vcvars', type=Path)
    parser.add_argument('--arch', choices=('x64', 'x86'), default='x64')
    args = parser.parse_args()
    source, digest = fixture()
    with tempfile.TemporaryDirectory(prefix='systeminformer-process-group-sort-', ignore_cleanup_errors=True) as directory:
        work = Path(directory)
        (work / 'fixture.c').write_text(source, encoding='utf-8', newline='\n')
        command = ['cl', '/nologo', '/W4', '/WX', '/O2', '/std:c11', '/utf-8', '/Fe:fixture.exe', 'fixture.c']
        if args.vcvars:
            script = '@echo off\ncall "' + str(args.vcvars.resolve()) + '" ' + args.arch + ' >nul\n'
            script += 'if errorlevel 1 exit /b %errorlevel%\n'
            script += subprocess.list2cmdline(command) + '\nexit /b %errorlevel%\n'
            (work / 'compile.cmd').write_text(script, encoding='utf-8')
            subprocess.run([os.environ.get('ComSpec', 'cmd'), '/d', '/c', str(work / 'compile.cmd')], cwd=work, check=True)
        else:
            subprocess.run(command, cwd=work, check=True)
        subprocess.run([str(work / 'fixture.exe')], cwd=work, check=True)
    print('Captured production SHA256:', digest)
    print('Scope: real comparator/aggregation source with fixture types and string/process mocks; no GUI execution')


if __name__ == '__main__':
    main()
