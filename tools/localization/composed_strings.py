"""Inventory composed strings separately from confirmed UI sinks.

Format calls can create protocols, paths or logs. Only the explicitly reviewed
graph/tooltip source files may be marked, and only existing catalog entries.
Other format calls stay in the human review queue even when English-looking.
"""
import argparse
import collections
import csv
import io
import json
import re

from localize import FORMAT, ROOT, display_translation, resolved_catalog
from display_values import technical_display
from ui_strings import CONCAT_ARGUMENTS, arguments, mark_ranges, source_files

FORMAT_APIS = {
    'PhFormatString': {0}, 'PhaFormatString': {0}, 'PhInitFormatS': {1},
    'PhpInitDisplayNameLabel': {3},
    'PhAppendFormatStringBuilder': {1}, 'PhAppendStringBuilder2': {1},
    'PhConcatStrings2': {0, 1}, 'PhaConcatStrings2': {0, 1},
}
FORMAT_APIS.update(CONCAT_ARGUMENTS)
REVIEWED_GRAPH_FILES = {
    'SystemInformer/syssccpu.c', 'SystemInformer/sysscmem.c', 'SystemInformer/sysscio.c',
    'SystemInformer/notifico.c', 'SystemInformer/itemtips.c', 'SystemInformer/miniinfo.c',
    'plugins/ToolStatus/statusbar.c',
}
REVIEWED_UI_FILES = REVIEWED_GRAPH_FILES | {
    'SystemInformer/procmtgn.c', 'SystemInformer/anawait.c', 'SystemInformer/tokprp.c',
    'SystemInformer/informerwnd.c',
    'SystemInformer/actions.c', 'plugins/AgentTools/consent.c', 'plugins/AgentTools/options.c',
    'plugins/Updater/updater.c', 'plugins/OnlineChecks/upload.c',
    'tools/peview/peprp.c', 'tools/peview/pdb.c', 'tools/peview/ldprp.c',
    'SystemInformer/ksisup.c',
    'SystemInformer/modlist.c', 'tools/peview/pesectionprp.c', 'tools/peview/streams.c',
    'plugins/ToolStatus/graph.c',
    'SystemInformer/appsup.c', 'SystemInformer/memprv.c', 'phlib/mapclr.c',
    'plugins/OnlineChecks/api.c',
    'plugins/ExtendedTools/smbios.c',
    'plugins/AgentTools/target.c', 'plugins/ExtendedTools/iconext.c',
    'plugins/ExtendedTools/wbcl.c', 'tools/peview/pedynrelocprp.c',
    'plugins/ExtendedTools/treeext.c', 'plugins/WindowExplorer/wndprp.c',
    'tools/peview/versioninfoprp.c',
}

# These exact reviewed fragments build command lines, upload protocols or audit
# records. They remain stable even when the surrounding module also builds UI.
REVIEWED_DATA = {
    'SystemInformer/about.c': {'System Informer ', ' (<a href="https://github.com/winsiderss/systeminformer/commit/', '</a>) '},
    'SystemInformer/options.c': {'-showoptions -hwnd %Ix', 'x,y', '@dpi|x,y'},
    'plugins/ExtendedTools/acpitable.c': {', APIC ID: '},
    'plugins/NetworkTools/update.c': {'SystemInformer_', ' --extract --file="', '" --directory="',
        '/geoip/databases/%s/download?suffix=tar.gz'},
    'phlib/util.c': {
        '%04u-%02u-%02uT%02u:%02u:%02u.%03uZ', '%04u-%02u-%02uT%02u:%02u:%02u.%03u%c%02u:%02u',
        'a ', 'an ',  # Original English-only relative-time branch, skipped by Chinese display.
        '" /C start /I "" ', '/select,', 'HKEY_CURRENT_USER', 'HKEY_USERS', 'HKEY_CLASSES_ROOT',
        'HKEY_LOCAL_MACHINE', 'Computer\\', 'System\\CurrentControlSet\\Control', 'Computer', 'Name', 'Active',
    },
    'phlib/symprv.c': {
        'PGO, ',  # Standard optimization abbreviation in both display and SDK data.
        'https://github.com/%.*s/%.*s/blob/%.*s/%.*s#L%lu',
        'https://github.com/%.*s/%.*s/blob/%.*s/%.*s',
        '%.*s/_git/%.*s?path=%.*s&version=GC%.*s&line=%lu&lineEnd=%lu&lineStartColumn=1&lineEndColumn=1',
        '%.*s/_git/%.*s?path=%.*s&version=GC%.*s',
    },
    'plugins/NetworkTools/whois.c': {'n '},  # ARIN WHOIS query flag sent on the wire.
    'SystemInformer/proctree.c': {'DEP, '},
    'SystemInformer/thrdlist.c': {'STA', 'ASTA', 'MTA', ' (x', ') (Arg0: 0x', '(Arg0: 0x'},
    'SystemInformer/prpgstat.c': {'/s', 'mtCO2e', 'gCO2e', 'uJ', 'nJ', 'mW*s', 'J', 'Wh'},
    'SystemInformer/sessprp.c': {'"%s" /USER:%s', '%ux%u@%u'},
    'SystemInformer/prpgwmi.c': {
        "SELECT %s FROM Msft_Providers WHERE HostProcessIdentifier = %s AND Namespace = '%s' AND Provider = '%s' AND User = '%s'",
        'CLSID\\', 'InprocServer32',
    },
    'plugins/ExtendedTools/objprp.c': {'KERNEL_HANDLE, ', 'OPEN_LINK, ', 'OBJ_OPENIF, ', 'OBJ_PERMANENT, ',
        'OBJ_EXCLUSIVE, ', 'OBJ_INHERIT, ', 'OBJ_CASE_INSENSITIVE, ', 'OBJ_FORCE_ACCESS_CHECK, ',
        'OBJ_IGNORE_IMPERSONATED_DEVICEMAP, ', 'OBJ_DONT_REPARSE, ', '%d MB'},
    'plugins/ExtendedTools/treeext.c': {'GPU %lu'},
    'plugins/WindowExplorer/wndprp.c': {
        '(%ld, %ld) - (%ld, %ld) [%ldx%ld]',
        'RECT { left: %d, top: %d, right: %d, bottom: %d }',
        'RECT { left: %.0f, top: %.0f, right: %.0f, bottom: %.0f }',
        'POINT { x: %.0f, y: %.0f }',
    },
    'tools/peview/versioninfoprp.c': {'INFOINFERRED, ', 'DLL, ', 'VXD, '},
    'plugins/AgentTools/target.c': {'group %I64u mask 0x%I64x', 'mask 0x%I64x',
        'window 0x%I64x %s', 'window 0x%I64x', 'page priority %I64u (%s)',
        '%s (PID %lu)', '\nPID: %lu', '%s [sequence %I64u, %s]'},
    'plugins/ExtendedTools/iconext.c': {'°F', '°C'},
    'tools/peview/pedynrelocprp.c': {'IAT index %05x%ls', 'IAT %05x reg x%u%ls%ls',
        'feature 0x%lx', 'override[%lu]'},
    'plugins/ExtendedTools/smbios.c': {'2.9V, ', '3.5V, ', '5V, ', ' V', ' mV', ' C', ' mA'},
    'SystemInformer/memprv.c': {'MappedDataFile, ', 'MappedImage, ', 'MappedPageFile, ',
        'MappedPhysical, ', 'DirectMapped, ', 'PageSize64K, ', 'Placeholder, ',
        'MappedWriteWatch, ', 'PageSizeLarge, ', 'PageSizeHuge, '},
    'phlib/mapclr.c': {'Winapi, ', 'Cdecl, ', 'Stdcall, ', 'Thiscall, ', 'Fastcall, '},
    'SystemInformer/appsup.c': {'CLSID\\', 'AppID\\', ' -nosettings', ' -settings "',
        ' -nokph', ' -debug', ' -noplugins', ' -newinstance', ' -selectpid %lu',
        ' -priority ', ' -v', ' -hide'},
    'SystemInformer/memlist.c': {'PEB%s', '%s%s (ID %lu)', 'ApiSetMap',
                               'USER_PROCESS_PARAMETERS', 'LEAP_SECOND_DATA'},
    'tools/CustomSetupTool/util.c': {
        ' -uninstall', '\\%s\\System Informer.lnk', '\\%s\\PE Viewer.lnk',
        '\\settings.xml', 'Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\',
        'is1', '.new', '.bak', '.%s.bak', '.%s.new', '%supdate.%s.staging',
    },
    'tools/peview/pesectionprp.c': {'COMDAT, '},
    'phlib/wslsup.c': {
        'wsl.exe --shell-type none --user root --distribution-id ',
        'wsl.exe --shell-type none --user root --distribution ', ' -e ',
        'wslpath -a -u "', '\\Device\\Mup\\wsl.localhost\\', '\\proc\\',
        '\\cmdline', 'cat /proc/', '/cmdline', '\\environ', '/environ',
        'rpm -qf "', '" --queryformat "%%{VERSION}|%%{VENDOR}|%%{SUMMARY}"',
        'dpkg -S "', 'dpkg-query -W -f=${Version}|${Maintainer}|${binary:Summary} "',
    },
    'SystemInformer/ksisup.c': {
        '"%s" -ras "%s"', '\\BaseNamedObjects\\', '\\Drivers', '\\SystemInformer',
        'SystemInformer', 'KsiOsBuild: ',
    },
    'tools/peview/ldprp.c': {'XFG, '},
    'tools/peview/pdb.c': {
        'this+0x%X', 'this(bf)+0x%X:0x%X len(0x%X)', 'const ', 'volatile ',
        '__unaligned ', 'enum ', 'function ', 'unsigned ', 'signed ',
        'char', 'short', 'int', '__int64', 'float', 'double',
        'OEMId = %X, ', 'SymbolId = %X, ', 'Id: %lu, ChecksumType: %lu',
        'LineEnd: %lu, Column: %lu-%lu, Length: %lu, SourceFileId: %lu, CompilandId: %lu',
        'Id: %lu, Index: %lu, TimeStamp: 0x%08lx, PdbAvailableAtILMerge: %s',
        'VirtualFile: %s, ObjectFile: %s, Crc: 0x%08lx, Compression: %lu',
        'CompilandId: %lu, Flags: %s%s%s%s%s%s, DataCrc: 0x%08lx, RelocationsCrc: 0x%08lx',
        'AddressSection: %lu, Flags: %s%s%s',
        'Locals: %lu, Params: %lu, MaxStack: %lu, Prolog: %lu, Type: %lu, FunctionStart: %s, AllocatesBasePointer: %s, Program: %s',
    },
    'tools/peview/peprp.c': {
        'C/C++ (%lu), GS (%lu), sdl (%lu), guardN (%lu), Pre-VC++ 11.00 (%lu)',
        'COMDAT, ', 'DLL, ', 'AppContainer, ',
    },
    'SystemInformer/actions.c': {' -p %lu', ' /JITDebug /JITDebugParam %lx', '%s (PID %lu)'},
    'plugins/AgentTools/consent.c': {
        'pid %lu',
        'AgentTools: connection %u (%s, client %s) %s on %s%s%s: %s',
        'AgentTools: connection %u (%s, client %s) %s: %s',
    },
    'plugins/OnlineChecks/upload.c': {
        '4kc4k0ck8c48k', 'gkoccosc8o0', 'g0g0cccggg8', '4gg0cw8ssw8',
        'ogk0cw0g0cw', '4s00ccs',
    },
}


def collect(mark=False):
    translations = resolved_catalog()
    data_reviews = {}
    review_path = ROOT / 'localization/format-data-reviews.json'
    for group in json.loads(review_path.read_text(encoding='utf-8')):
        if set(group) != {'file', 'category', 'reason', 'literals'} or not group['reason'].strip():
            raise ValueError('Invalid technical format review')
        if group['category'] not in {'protocol', 'identifier', 'path', 'unit', 'technical-notation',
                                     'source-code', 'compatibility-output'}:
            raise ValueError('Invalid technical format category')
        for value in group['literals']:
            key = (group['file'], value)
            if key in data_reviews:
                raise ValueError(f'Duplicate format review: {key}')
            data_reviews[key] = group['category'] + ': ' + group['reason']
    seen_reviews = set()
    rows = []
    for path in source_files():
        relative = path.relative_to(ROOT).as_posix()
        data = path.read_bytes()
        text = data.decode('utf-8-sig')
        sinks = {(a, b) for _, _, a, b, _, _ in arguments(text)}
        changes = []
        for api, index, a, b, value, marked in arguments(text, FORMAT_APIS, False):
            if not value or not re.search(r'[A-Za-z]', value):
                continue
            known_ui = (a, b) in sinks
            review_key = (relative, value)
            if review_key in data_reviews:
                seen_reviews.add(review_key)
            reviewed = relative in REVIEWED_UI_FILES
            is_data = review_key in data_reviews or bool(technical_display(relative, value)) or value in REVIEWED_DATA.get(relative, set()) or (
                relative == 'plugins/OnlineChecks/api.c' and value.startswith((
                    'x-apikey:', 'api-key:', '{"sha256":', 'accept:', 'Content-Type:',
                    'Content-Disposition:', '/onlinechecks/', '/api/'))
            ) or (
                relative == 'plugins/AgentTools/options.c' and value.startswith(('{\r\n', 'claude mcp '))
            ) or (
                relative in {'plugins/Updater/updater.c', 'SystemInformer/ksisup.c'} and value.startswith(('{"', '"', ',"'))
            ) or (
                relative == 'plugins/OnlineChecks/upload.c' and value.startswith((
                    'accept:', 'Content-Type:', 'Content-Disposition:', 'https://', '/api/'))
            )
            if relative == 'SystemInformer/appsup.c' and not marked and value in {'Secure ', 'Unknown', ' (Audit)'}:
                # Exact original-language arms of this reviewed dual formatter.
                # A similarly named literal elsewhere does not inherit this rule.
                begin=text.index('static PPH_STRING PhpGetProcessProtectionString(')
                end=text.index('\nPPH_STRING PhGetProcessProtectionString(',begin)
                if begin <= a < end:
                    is_data=True
            can_mark = reviewed and not is_data
            if mark and can_mark and value in translations and not marked:
                changes.append((a, b))
                marked = True
            status = ('connected-ui' if marked else 'confirmed-ui-pending' if known_ui else
                      'reviewed-graph-pending' if relative in REVIEWED_GRAPH_FILES else
                      'reviewed-ui-pending' if reviewed else 'unreviewed-format-or-data')
            if is_data or (not marked and (value.lstrip().startswith(('<toast>', '</text>', '</text><', '" alt=')) or
                    not re.search(r'[A-Za-z]', FORMAT.sub('', value).replace('0x', '')) or value in {
                    ' GHz', ' MHz', ' MHz (', ' ns', ' ns)', ' ms', ' ms)', ' MB', ' GB',
                    ' K', ' M', ' G', ' B', ' KB', ' MB/s', ' GB/s', ' KiB', ' MiB',
                    ' GiB', ' TiB', 'CPU', 'GPU', 'NPU', 'I/O', ' GB/s)', ' W', ' RPM',
                    ' %s', '%s/s', ' ms\n', ' MT/s', ' \u00b5s)', '\nCPU ', 'KSI: ', 'I/O',
                    '%.1f ms', 'HKU\\', 'ASLR', 'DEP', ' (APP_CONTAINER)',
                    'IRP_MJ (0x', 'IRQL: ', '/s'})):
                status = 'technical-format-preserved'
            target = display_translation(value, api, translations)
            if status == 'connected-ui' and not target:
                status = 'connected-lookup-miss'
            elif status == 'connected-ui' and target == value:
                status = 'technical-format-preserved'
            if relative == 'phlib/nativesocket.c' and '/context=socket-best' in api:
                status = 'connected-paired-display'
            if relative == 'phlib/hndlinfo.c':
                if api == 'PhpInitDisplayNameLabel':
                    status = 'connected-paired-display'
                elif value in {'Terminated ', '(No processes)', ' (Primary)', ' (Impersonation)'}:
                    status = 'raw-arm-with-paired-display'
            if relative == 'phlib/hndlinfo.c' and status in {'connected-paired-display','raw-arm-with-paired-display'}:
                evidence = 'Same captured query feeds raw and display channels; private provider cache/UI node own references. Native captured ALPC/live Job/Process/Token tests and actual Handles/search GUI retained separately.'
            else:
                evidence = None
            rows.append([relative, text.count('\n', 0, a) + 1, api, status,
                         evidence or (data_reviews[review_key] if review_key in data_reviews else 'reviewed technical format' if is_data else
                         'graph/tooltip' if relative in REVIEWED_GRAPH_FILES else
                         'reviewed UI format' if reviewed else 'UI sink' if known_ui else 'needs-context-review'),
                         value, target])
        if changes:
            result = mark_ranges(text, changes)
            path.write_bytes((b'\xef\xbb\xbf' if data.startswith(b'\xef\xbb\xbf') else b'') + result.encode('utf-8'))
    if data_reviews.keys() - seen_reviews:
        raise ValueError(f'Stale technical format reviews: {sorted(data_reviews.keys() - seen_reviews)}')
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--mark-reviewed', action='store_true')
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    rows = collect(args.mark_reviewed)
    output = io.StringIO(newline='')
    writer = csv.writer(output, lineterminator='\n')
    writer.writerow(['file', 'line', 'formatter', 'status', 'context', 'english', 'zh-CN'])
    writer.writerows(rows)
    data = output.getvalue().encode('utf-8')
    target = ROOT / 'localization/composed-inventory.csv'
    if args.check:
        if not target.exists() or target.read_bytes() != data:
            raise SystemExit('Stale composed-inventory.csv')
    else:
        target.write_bytes(data)
    print('Composed string review queue:', dict(collections.Counter(r[3] for r in rows)))


if __name__ == '__main__':
    main()
