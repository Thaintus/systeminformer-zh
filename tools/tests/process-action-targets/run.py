"""Exercise current selection/termination C code with fake process endpoints.

The fixture extracts production predicates, collectors and PhUiTerminateProcesses
on every run. No OS process is opened or terminated; confirmations, privilege
service, process handles and times are mocks. This is not GUI acceptance.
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


def function(source, name):
    match = re.search(r'^(?:static )?(?:VOID|BOOLEAN|PPHP_PROCESS_DISPLAY_GROUP|PPH_PROCESS_ITEM|PPH_PROCESS_NODE)\s+'
                      + name + r'\([^;{}]*\)\s*\{', source, re.M)
    if not match:
        raise ValueError('Missing production function ' + name)
    depth = 0
    for token in TOKEN.finditer(source, source.index('{', match.start())):
        if token.group() == '{':
            depth += 1
        elif token.group() == '}':
            depth -= 1
            if not depth:
                return source[match.start():token.end()]
    raise ValueError('Unclosed production function ' + name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--vcvars', type=Path)
    parser.add_argument('--arch', choices=('x64', 'x86'), default='x64')
    args = parser.parse_args()
    tree = (ROOT / 'SystemInformer/proctree.c').read_text('utf-8-sig')
    actions = (ROOT / 'SystemInformer/actions.c').read_text('utf-8-sig')
    names = ('PhpRebuildProcessDisplayGroupIndex', 'PhpFindProcessDisplayGroup', 'PhpFindProcessMemberGroup', 'PhpIsProcessNodeActionable', 'PhpIsProcessDisplayMemberSelected',
             'PhIsProcessGroupSelection', 'PhGetSelectedProcessItem', 'PhGetSelectedProcessItems',
             'PhGetSelectedProcessNode', 'PhGetSelectedProcessNodes')
    captured = '\n\n'.join([function(tree, name) for name in names] + [function(actions, 'PhUiTerminateProcesses')])
    support = (Path(__file__).parent / 'test_targets.c').read_text('utf-8')
    with tempfile.TemporaryDirectory(prefix='systeminformer-action-targets-', ignore_cleanup_errors=True) as directory:
        work = Path(directory)
        (work / 'fixture.c').write_text(support.replace('/* CAPTURED_PRODUCTION */', captured), encoding='utf-8', newline='\n')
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
    print('Captured production SHA256:', hashlib.sha256(captured.encode()).hexdigest())
    print('Scope: mock process handles/actions only; no real process or GUI operation')


if __name__ == '__main__':
    main()
