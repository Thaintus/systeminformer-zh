"""Compile the production OnlineChecks decisions with offline settings/HTTP/queue stubs."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
PLUGIN = HERE.parents[2] / 'plugins' / 'OnlineChecks'


def function(source, name):
    # Outer braces in the plugin's C functions are at column zero.
    match = re.search(r'^(?:static )?\w+ (?:(?:NTAPI|CALLBACK) )?' + name + r'\([^;{}]*\)\s*\{.*?^\}',
                      source, re.MULTILINE | re.DOTALL)
    if not match:
        raise ValueError('Missing production function ' + name)
    return match.group()


def capture():
    def read(name):
        return (PLUGIN / name).read_text(encoding='utf-8-sig')

    main, options, partner, api, scan = map(read, ('main.c', 'options.c', 'partner.c', 'api.c', 'scan.c'))
    header = read('onlnchk.h')
    flags = re.findall(r'^#define SCAN_FLAG_\w+\s+0x\w+', header, re.MULTILINE)
    flags += re.findall(r'^#define IDC_PARTNER_CONFIGURE\s+\d+', read('resource.h'), re.MULTILINE)
    for setting in ('ENABLED', 'CONSENT'):
        if not re.search(r'IntegerSettingType,\s*SETTING_NAME_HYBRIDANALYSIS_SUBMIT_' + setting + r',\s*L"0"', main):
            raise ValueError('Auto-submit settings must default to off')
    handlers = [function(main, name) for name in ('OnlineChecksCanAutoSubmit', 'OnlineChecksSetAutoSubmit', 'LoadCallback')]
    handlers += [function(partner, 'MainWindowShowingCallback'), function(api, 'HybridAnalysisWriteUploadData'),
                 function(scan, 'TryApplyHybridAnalysisCacheHit'), function(scan, 'ApplyHybridAnalysisReport'),
                 function(scan, 'ProcessScanItemsSubmit')]
    # Protect the two UI paths which used to write a checked box without a click.
    dialog = function(options, 'OptionsDlgProc')
    init = dialog[dialog.index('case WM_INITDIALOG:'):dialog.index('case WM_DESTROY:')]
    if not re.search(r'IDC_HA_SUBMIT\),\s*OnlineChecksCanAutoSubmit\(\) \?', init):
        raise ValueError('Upload checkbox must reflect the saved opt-in')
    command = dialog[dialog.index('case IDC_HA_SUBMIT:'):].split('break;', 1)[0]
    if ('SETTING_NAME_HYBRIDANALYSIS_SUBMIT_' in dialog or dialog.count('OnlineChecksSetAutoSubmit(') != 1 or
            'BN_CLICKED' not in command or 'OnlineChecksSetAutoSubmit(' not in command):
        raise ValueError('Options must not synthesize consent during initialization or save')
    upload = function(api, 'HybridAnalysisSubmitFile')
    if 'PhHttpWriteData(' in upload or upload.count('HybridAnalysisWriteUploadData(') != 3:
        raise ValueError('Every part of a file upload must be guarded')
    if upload.index('OnlineChecksCanAutoSubmit()') > upload.index('PhCreateFileWin32('):
        raise ValueError('Check consent before opening a file for submission')
    return '\n'.join(flags + handlers)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--vcvars', type=Path, help='vcvarsall.bat, if outside an MSVC developer shell')
    parser.add_argument('--arch', choices=('x64', 'x86'), default='x64')
    args = parser.parse_args()
    source = (HERE / 'consent.c').read_text(encoding='utf-8').replace('/* PRODUCTION */', capture())
    with tempfile.TemporaryDirectory(prefix='si-onlinechecks-', ignore_cleanup_errors=True) as folder:
        work = Path(folder)
        (work / 'test.c').write_text(source, encoding='utf-8')
        cmd = ['cl', '/nologo', '/std:c11', '/W4', '/WX', '/O2', '/utf-8', 'test.c']
        if args.vcvars:
            script = '@echo off\ncall "' + str(args.vcvars.resolve()) + '" ' + args.arch + ' >nul || exit /b 1\n'
            (work / 'compile.cmd').write_text(script + subprocess.list2cmdline(cmd) + '\n', encoding='utf-8')
            cmd = [os.environ['COMSPEC'], '/d', '/c', 'compile.cmd']
        subprocess.run(cmd, cwd=work, check=True)
        subprocess.run([str(work / 'test.exe')], cwd=work, check=True, timeout=20)


if __name__ == '__main__':
    main()
