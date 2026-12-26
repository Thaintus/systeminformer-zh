"""Compile and run captured mini-info C logic with mocked desktop endpoints.

No SystemInformer binary is built or launched. The tested function bodies and
keyboard branches are extracted from the current source on every invocation;
the fixture supplies data types and records calls instead of using Windows UI
or operating on processes. This is not Win32, DPI rendering, or GUI acceptance.

Run from a Visual Studio developer prompt: python tools/tests/miniinfo-logic/run.py
Or pass --vcvars PATH to VC/Auxiliary/Build/vcvarsall.bat on Windows.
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


def braced(source, start):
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
    match = re.search(r'^(?:(?:static|FORCEINLINE) )?(?:VOID|LONG|BOOLEAN|PH_MIP_ADJUST_PIN_RESULT|PH_INTEGER_PAIR|PPH_MIP_GROUP_NODE)\s+(?:NTAPI\s+)?'
                      + name + r'\([^;{}]*\)\s*\{', source, re.M)
    if not match:
        raise ValueError('Missing production function ' + name)
    return source[match.start():source.index('{', match.start())] + braced(source, match.start())


def fixture():
    source = (ROOT / 'SystemInformer/miniinfo.c').read_text('utf-8-sig')
    header = (ROOT / 'SystemInformer/include/miniinfo.h').read_text('utf-8-sig')
    enum = re.search(r'typedef enum _PH_MINIINFO_PIN_TYPE\s*\{.*?\}\s*PH_MINIINFO_PIN_TYPE;', header, re.S)
    limits = re.search(r'static LONG PhMipMaxPinCounts\[\]\s*=\s*\{.*?\};', source, re.S)
    if not enum or not limits:
        raise ValueError('Missing production pin declaration')
    size_limits = re.findall(r'^#define MIP_FLOATING_BALL_MIN_(?:WIDTH|HEIGHT)\s+\d+\s*$', source, re.M)
    if len(size_limits) != 2:
        raise ValueError('Missing production floating panel minimum size')
    names = [
        'PhMipAdjustPin', 'PhpMipSummaryHeight', 'PhpMipGetFloatingBallWindowSize', 'PhpMipCalculateFloatingBallRectangle',
        'PhpMipPostFloatingBallMove', 'PhMoveFloatingBallInformation',
        'PhpMipUpdateParametersFonts', 'PhMipInitializeParameters',
        'PhpMipEndFloatingBallAttachment', 'PhMipSetPinned',
        'PhMipBeginChildControlPin', 'PhMipEndChildControlPin',
        'PhMipDestroyGroupNode', 'PhMipClearListSection', 'PhMipTickListSection',
        'PhMipGetSelectedGroupNode', 'PhMipIsListSectionActive',
        'PhMipClearInactiveListSection', 'PhMipResumeListSection',
        'PhpMipIsSharedHostDisplayGroup',
        'PhMipGetRefreshAutomatically', 'PhMipRequestFreshFloatingBallSample',
        'PhMipToggleRefreshAutomatically', 'PhMipUpdateHandler',
    ]
    visible_only = re.search(r'^#define PH_MINIINFO_SECTION_VISIBLE_ONLY\s+\w+', header, re.M)
    if not visible_only:
        raise ValueError('Missing production visible-only flag')
    parts = [enum[0], limits[0], visible_only[0], '\n'.join(size_limits)] + [function(source, name) for name in names]
    attachment = source[source.index('VOID PhShowFloatingBallInformation'):]
    attachment = attachment[attachment.index('    if (!PhMipFloatingBallAnchor)'):attachment.index('    source.x =')]
    parts.append('static VOID TestStartAttachment(HWND AnchorWindow)\n{\n' + attachment + '\n}')
    section_callback = source[source.index('BOOLEAN PhMipListSectionCallback'):]
    section_cases = section_callback[section_callback.index('case MiniInfoTick:'):section_callback.index('case MiniInfoCreateDialog:')]
    parts.append('static VOID TestMiniMessage(TEST_MINI_SECTION *Section, ULONG Message, PVOID Parameter1, PVOID Parameter2)\n'
                 '{ TEST_LIST_SECTION *listSection = Section->Context; switch (Message) {\n' + section_cases + '\n} }')
    graphs = function(source, 'PhMipGraphsListSectionCallback')
    graph_cases = graphs[graphs.index('case MiListSectionTick:'):graphs.index('case MiListSectionDialogCreated:')]
    parts.append(function(source, 'PhMipGraphsInvalidateStates'))
    parts.append(function(source, 'PhMipGraphsGetBuffers'))
    parts.append('static BOOLEAN TestGraphMessage(PPH_MIP_GRAPHS_SECTION graphsSection, ULONG Message, PVOID Parameter1)\n'
                 '{ switch (Message) {\n' + graph_cases + '\n} return FALSE; }')
    keyboard = source[source.index('case TreeNewKeyDown:', source.index('BOOLEAN PhMipListSectionTreeNewCallback')):]
    cases = []
    for name in ('VK_DELETE', 'VK_RETURN'):
        start = keyboard.index('case ' + name + ':')
        cases.append('case ' + name + ':\n' + braced(keyboard, start) + '\nbreak;')
    parts.append('static VOID TestKeyboard(ULONG key, TEST_LIST_SECTION *listSection)\n'
                 '{ switch (key) {\n' + '\n'.join(cases) + '\n} }')
    floating = (ROOT / 'SystemInformer/floatingball.c').read_text('utf-8-sig')
    logic = (ROOT / 'SystemInformer/include/floatingballlogic.h').read_text('utf-8-sig')
    parts.extend(re.findall(r'^#define FBP_(?:ANIMATION|SAMPLE)_DURATION \d+', floating, re.M))
    parts.append(function(logic, 'PhFbpEaseValue'))
    parts.extend(function(floating, name) for name in (
        'PhpFbpInvalidate', 'PhpFbpUpdateValues', 'PhpFbpAnimateFrame', 'PhApplyFloatingBallSettings'))
    tray = (ROOT / 'SystemInformer/notifico.c').read_text('utf-8-sig')
    parts.extend(function(tray, name) for name in (
        'PhNfpIconDisablePopupHoverWin11Workaround', 'PhNfpIconShowPopupHoverTimerProc'))
    main_window = (ROOT / 'SystemInformer/mainwnd.c').read_text('utf-8-sig')
    parts.extend([function(main_window, 'PhMwpSetUpdateAutomatically'), function(source, 'PhMipRefresh')])
    if 'PhIsFloatingBallInformationActive' in source or 'PhIsFloatingBallInformationActive' in header:
        raise ValueError('Unused floating-ball activity API was restored')
    if 'MipGraphRowSysInfo' in source:
        raise ValueError('Unreachable SysInfo graph rows were restored')
    captured = '\n\n'.join(parts)
    support = (Path(__file__).parent / 'test_miniinfo.c').read_text('utf-8')
    return support.replace('/* CAPTURED_PIN_DECLARATIONS */', '\n'.join(parts[:2])) \
        .replace('/* CAPTURED_PRODUCTION_FUNCTIONS */', '\n\n'.join(parts[2:])), hashlib.sha256(captured.encode()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--vcvars', type=Path)
    parser.add_argument('--arch', choices=('x64', 'x86'), default='x64')
    parser.add_argument('--cc', default='cl' if os.name == 'nt' else 'cc')
    args = parser.parse_args()
    source, digest = fixture()
    with tempfile.TemporaryDirectory(prefix='systeminformer-miniinfo-logic-', ignore_cleanup_errors=True) as directory:
        work = Path(directory)
        (work / 'fixture.c').write_text(source, encoding='utf-8', newline='\n')
        if os.name == 'nt':
            command = [args.cc, '/nologo', '/W4', '/std:c11', '/utf-8', '/Fe:fixture.exe', 'fixture.c']
            if args.vcvars:
                script = '@echo off\ncall "' + str(args.vcvars.resolve()) + '" ' + args.arch + ' >nul\n'
                script += 'if errorlevel 1 exit /b %errorlevel%\n'
                script += subprocess.list2cmdline(command) + '\nexit /b %errorlevel%\n'
                (work / 'compile.cmd').write_text(script, encoding='utf-8')
                subprocess.run(['cmd', '/d', '/c', str(work / 'compile.cmd')], cwd=work, check=True)
            else:
                subprocess.run(command, cwd=work, check=True)
            binary = work / 'fixture.exe'
        else:
            subprocess.run([args.cc, '-std=c11', '-Wall', '-Wextra', '-o', 'fixture', 'fixture.c'], cwd=work, check=True)
            binary = work / 'fixture'
        subprocess.run([str(binary)], cwd=work, check=True)
    print('Captured production SHA256:', digest)
    print('Scope: C logic with mocked desktop/process endpoints; no Win32/GUI execution')


if __name__ == '__main__':
    main()
