"""Inventory reviewed UI API arguments; optionally mark translated literals.

This is deliberately not a search-and-replace of English literals. The API
argument allowlist excludes paths, identifiers, settings, and protocol data.
All other literals still require a human coverage review.
"""
from __future__ import annotations

import argparse
import collections
import csv
import io
import json
import re
from pathlib import Path

from localize import C_STRING, FORMAT, ROOT, display_translation, resolved_catalog, tracked, preserved
from display_values import technical_display

ARGUMENTS = {
    'PhShowMessageOneTime': {3, 4},
    'PhShowMessageOneTime2': {3, 5},
    'SetupSetWizardButtonText': {2},
    'PhShowKsiNotConnected': {1}, 'PhGetKsiNotConnectedString': {0},
    'PhGetKsiMessage': {2,3,4,5}, 'PhShowKsiMessage': {2,3},
    'PhShowKsiMessageEx': {4,5}, 'PhShowKsiMessage2': {5,6},
    'PhpCreateCommandStatusString': {0},

    'PhaAppendCtrlEnter': {0}, 'AtpCreateRadioItem': {1},
    'ToolbarRegisterGraph': {2}, 'RegisterToolbarGraph': {2}, 'PhNfRegisterIcon': {4},
    'RegisterTrayIcon': {4},
    'PhAddTabControlTab': {2},
    'PhSetSocketListViewItem': {2}, 'PhpSocketDisplayEnum': {1},
    'SetWindowText': {1}, 'SetWindowTextW': {1},
    'SetDlgItemText': {2}, 'SetDlgItemTextW': {2},
    'MessageBox': {1, 2}, 'MessageBoxW': {1, 2},
    'UpdaterToastFormatText': {0}, 'UpdaterUpdateProgressToast': {1},
    'AtJsonAddStringZ': {2},  # Restricted below to human confirmation annotations.
    'PhSetListViewSubItem': {3},
    'PhInitializeStringRef': {1},  # Restricted below to TreeNew display callback output.
    'PvRuntimeDebugAdd': {1, 2},
    "PhCreateEMenuItem": {2}, "PhCreateEMenuItemCallback": {2},
    "PhPluginCreateEMenuItem": {3},
    "PhCreateSearchControl": {2}, "PhCreateSearchControl2": {2}, "PhCreateSearchControlEx": {2},
    "PhChoiceDialog": {1, 2, 5}, "PhaChoiceDialog": {1, 2, 5},
    "EtAddSMBIOSGroup": {1}, "EtAddSMBIOSItem": {2},
    "ET_SMBIOS_GROUP": {0}, "ET_SMBIOS_BOOLEAN": {0}, "ET_SMBIOS_UINT32": {0},
    "ET_SMBIOS_UINT32IX": {0}, "ET_SMBIOS_UINT64": {0}, "ET_SMBIOS_UINT64IX": {0},
    "ET_SMBIOS_STRING": {0}, "ET_SMBIOS_SIZE": {0}, "ET_SMBIOS_UINT32_UNITS": {0},
    "ET_SMBIOS_FLAGS": {0}, "ET_SMBIOS_ENUM": {0},
    "AtpAppendDisplayValue": {1},
    "PhAddTreeNewColumn": {3}, "PhAddTreeNewColumnEx": {3}, "PhAddTreeNewColumnEx2": {3},
    "PhAddListViewColumn": {6}, "PhAddListViewColumnDpi": {7},
    'PhListView_AddColumn': {6}, 'PhAddIListViewColumn': {6},
    'PhAddIListViewColumnDpi': {7},
    "PhAddListViewItem": {2}, "PhSetDialogItemText": {2},
    "PhAddListViewGroup": {2}, "PhAddListViewGroupItem": {3},
    'PhListView_AddGroupItem': {3},
    'PhListView_AddGroup': {2}, 'PhAddIListViewGroup': {2},
    "PhSetWindowText": {1}, "PhSetWindowTextEx": {1},
    "PhShowMessage": {2, 3}, "PhShowError": {1, 2},
    "PhShowWarning": {1}, "PhShowInformation": {1},
    "PhShowMessage2": {3, 4}, "PhShowStatus": {1}, "PhShowStatusHR": {1},
    "PhShowError2": {1, 2}, "PhShowWarning2": {1, 2}, "PhShowInformation2": {1, 2},
    "PhShowConfirmMessage": {1, 2, 3}, "PhShowContinueStatus": {1},
    "PhShowIconNotification": {0, 1},
    "DrawText": {1}, "DrawTextW": {1}, "DrawTextEx": {1}, "DrawTextExW": {1},
    "TextOut": {3}, "TextOutW": {3},
    "PhCreateWindowEx": {1}, "PhCreateWindow": {1},
    "CreateWindowEx": {2}, "CreateWindowExW": {2}, "CreateWindow": {1}, "CreateWindowW": {1},
}
TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|L?"(?:[^"\\]|\\.)*"|'
                   r"L?'(?:[^'\\]|\\.)*'|[A-Za-z_]\w*|\s+|.", re.S)
UI_FIELDS = {
    'pszWindowTitle', 'pszMainInstruction', 'pszContent', 'pszFooter', 'pszButtonText',
    'pszVerificationText', 'pszExpandedInformation', 'pszExpandedControlText',
    'pszCollapsedControlText', 'pszTitle', 'pszHeaderTitle', 'pszHeaderSubTitle',
}
CONCAT_ARGUMENTS = {

    'PhConcatStrings': set(range(1, 17)), 'PhaConcatStrings': set(range(1, 17)),
    'PhConcatStrings2': {0, 1}, 'PhaConcatStrings2': {0, 1},
}
SMBIOS_TABLE_ARGUMENTS = {
'SIP': {0}, 'ET_SMBIOS_FLAG': {1}}


def ui_literals(expression: str, absolute: int):
    seen = set()
    for item in _ui_literals(expression, absolute):
        location = item[1:3]
        if location not in seen:
            seen.add(location)
            yield item


def _ui_literals(expression: str, absolute: int):
    for cast in ('(PWSTR)', '(PCWSTR)'):
        if expression.startswith(cast):
            tail=expression[len(cast):]
            space=len(tail)-len(tail.lstrip())
            yield from ui_literals(tail.strip(),absolute+len(cast)+space)
            return
    marked = expression.startswith('PhLocalizeString(') and expression.endswith(')')
    literal = expression[len('PhLocalizeString('):-1] if marked else expression
    if C_STRING.fullmatch(literal):
        try:
            value = ''.join(json.loads(p) for p in re.findall(r'L?("(?:[^"\\]|\\.)*")', literal))
            yield '', absolute, absolute + len(expression), value, marked
        except ValueError:
            pass  # C hex/octal escapes require manual review.
        return
    # A conditional format is still user text when a reviewed consumer selects
    # it. Follow only its value branches; never rewrite the condition or assume
    # that a general format call builds UI rather than a path/protocol.
    depth = 0
    question = None
    nested = 0
    for token in TOKEN.finditer(expression):
        value = token.group()
        if value in ('(', '[', '{'):
            depth += 1
        elif value in (')', ']', '}'):
            depth -= 1
        elif depth == 0 and value == '?':
            if question is None:
                question = token.end()
            nested += 1
        elif depth == 0 and value == ':' and question is not None:
            nested -= 1
            if nested == 0:
                for a, b in ((question, token.start()), (token.end(), len(expression))):
                    fragment = expression[a:b]
                    leading = len(fragment) - len(fragment.lstrip())
                    yield from ui_literals(fragment.strip(), absolute + a + leading)
                return
    if expression.startswith('PhLocalizeStringContext(') and expression.endswith(')'):
        values = list(arguments(expression, {'PhLocalizeStringContext': {0, 1}}, False))
        if len(values) == 2 and values[0][1] == 0 and values[1][1] == 1:
            context, english = values[0][4], values[1][4]
            if re.fullmatch(r'[a-z][a-z0-9_.-]*', context):
                yield '/context=' + context, absolute, absolute + len(expression), english, True
        return
    # This private adapter selects translated text only for GUI callers; the
    # exported memory formatter also serves machine-facing AgentTools output.
    selectors = {'PhpMemoryUseText': {0}, 'AtpTargetText': {0}, 'PhpRelativeTimeText': {0},
                 'NetworkToolspWhoisText': {0}, 'PhpDiagnosticsText': {0}, 'PhpLogDisplayText': {0},
                 'PhpDiaDisplayText': {0}, 'PhpDeviceDisplayText': {0}, 'PhpSocketDisplayText': {0},
                 'PhpSocketBestDisplayText': {0}}
    if any(expression.startswith(name + '(') for name in selectors) and expression.endswith(')'):
        for name, _, a, b, value, _ in arguments(expression, selectors, False):
            suffix = '/context=socket-best' if name == 'PhpSocketBestDisplayText' else '/display-adapter'
            yield suffix, absolute + a, absolute + b, value, True
        return
    # A confirmed UI consumer may assemble its text from counted fragments.
    # Follow the fragment arguments only; the count and variable data are kept.
    if re.search(r'\bPha?ConcatStrings2?\s*\(', expression):
        for name, index, a, b, value, flag in arguments(expression, CONCAT_ARGUMENTS, False):
            yield '/concat', absolute + a, absolute + b, value, flag
    # Missing-value placeholders are UI text only when reached through a known
    # UI consumer. The getter is deliberately absent from ARGUMENTS, so raw
    # settings, paths, protocol fields and caller-owned values are not rewritten.
    if re.search(r'\bPhGetStringOrDefault\s*\(', expression):
        for _, _, a, b, value, flag in arguments(expression, {'PhGetStringOrDefault': {1}}, False):
            yield '/default', absolute + a, absolute + b, value, flag
    # Only follow format calls whose result is being passed to a known UI sink.
    # General PhFormatString calls may build paths or protocols and are not UI.
    tokens = [t for t in TOKEN.finditer(expression)
              if not t.group().isspace() and not t.group().startswith(('//', '/*'))]
    for i, token in enumerate(tokens[:-2]):
        if token.group() not in {'PhFormatString', 'PhaFormatString'} or tokens[i + 1].group() != '(':
            continue
        start = tokens[i + 2].start()
        is_marked = expression[start:].startswith('PhLocalizeString(')
        literal_start = start + len('PhLocalizeString(') if is_marked else start
        match = C_STRING.match(expression, literal_start)
        if not match:
            continue
        end = match.end() + (1 if is_marked else 0)
        for _, a, b, value, flag in ui_literals(expression[start:end], absolute + start):
            yield '/format', a, b, value, flag


def arguments(text: str, api_arguments=None, include_fields=True):
    api_arguments = ARGUMENTS if api_arguments is None else api_arguments
    tokens = [t for t in TOKEN.finditer(text)
              if not t.group().isspace() and not t.group().startswith(('//', '/*'))]
    for i, token in enumerate(tokens[:-1]):
        name = token.group()
        if name not in api_arguments or tokens[i + 1].group() != '(':
            continue
        start = i + 2
        index = 0
        depth = 0
        carrier_index = None
        first_argument = None
        for j in range(start, len(tokens)):
            value = tokens[j].group()
            if (value == ',' and depth == 0) or (value == ')' and depth == 0):
                delimiter = value
                if j > start:
                    a, b = tokens[start].start(), tokens[j - 1].end()
                    expression = text[a:b]
                    if index == 0:
                        first_argument = expression
                    format_index = {'PhShowMessage2':4, 'PhShowError2':2, 'PhShowWarning2':2,
                        'PhShowInformation2':2, 'PhShowKsiMessage':3, 'PhShowKsiMessageEx':5,
                        'PhShowKsiMessage2':6, 'PhGetKsiMessage':2}.get(name)
                    if index == format_index and any(t[3] == '%s' for t in ui_literals(expression,a)):
                        carrier_index = index + 1
                selected = index in api_arguments[name] or index == carrier_index
                if name == 'PhInitializeStringRef':
                    selected = selected and bool(re.fullmatch(r'&\s*(?:getCellText|GetCellText)\s*->\s*Text', first_argument or ''))
                if name == 'AtJsonAddStringZ':
                    selected = selected and first_argument == 'confirm'
                if selected and j > start:
                    for suffix, a, b, value, marked in ui_literals(expression, a):
                        context_suffix = '/context=socket-value' if name == 'PhpSocketDisplayEnum' else ''
                        yield name + suffix + context_suffix, index, a, b, value, marked or name in {'UpdaterToastFormatText', 'PhpSocketDisplayEnum'}
                index += 1
                start = j + 1
                if delimiter == ')':
                    break
            elif value in ('(', '[', '{'):
                depth += 1
            elif value in (')', ']', '}'):
                depth -= 1
    if not include_fields:
        return
    for i, token in enumerate(tokens[:-2]):
        if token.group() not in UI_FIELDS or tokens[i + 1].group() != '=':
            continue
        start = tokens[i + 2].start()
        for j in range(i + 3, len(tokens)):
            if tokens[j].group() != ';':
                continue
            end = tokens[j - 1].end()
            expression = text[start:end]
            for suffix, a, b, value, marked in ui_literals(expression, start):
                yield 'UI.' + token.group() + suffix, 0, a, b, value, marked
            break


def source_files(include_headers=False):
    import subprocess
    names=subprocess.check_output(['git','ls-files','--others','--exclude-standard','-z'],cwd=ROOT).decode().split('\0')
    paths=set(tracked()) | {ROOT/name for name in names if name}
    for path in sorted(paths):
        if path.name == 'localization_table.h':
            continue  # Generated dictionary data has its own catalog inventory.
        relative = path.relative_to(ROOT).as_posix()
        if path.suffix not in ({'.c', '.cpp', '.h', '.hpp'} if include_headers else {'.c', '.cpp'}):
            continue
        if (relative.startswith(('SystemInformer/', 'phlib/', 'plugins/', 'tools/peview/',
                                 'tools/CustomSetupTool/')) and
                not any(part in {'thirdparty', 'third_party', 'd3dkmt', 'clr'} for part in path.parts)):
            yield path


def mark_ranges(text: str, changes: list[tuple[int, int]]) -> str:
    # Function calls and UI-field assignments are collected independently; their
    # ranges must be ordered by position before editing the source buffer.
    for start, end in sorted(set(changes), reverse=True):
        text = text[:start] + 'PhLocalizeString(' + text[start:end] + ')' + text[end:]
    return text


def inventory(mark: bool = False):
    translations = resolved_catalog()
    rows = []
    for path in source_files(include_headers=True):
        data = path.read_bytes()
        text = data.decode('utf-8-sig')
        changes = []
        for name, argument, start, end, value, marked in arguments(text):
            if not value or not re.search(r'[A-Za-z]', value):
                continue
            # Native drawing APIs have explicit character counts. Translating
            # their pointers alone can overread or truncate; review counts too.
            will_mark = (mark and value in translations and not marked and
                         not technical_display(path.relative_to(ROOT).as_posix(), value) and
                         name.split('/')[0] not in {'DrawText', 'DrawTextW', 'DrawTextEx',
                                                   'DrawTextExW', 'TextOut', 'TextOutW',
                                                   'PhSetListViewSubItem'})
            if will_mark:
                changes.append((start, end))
            state = ('marked' if marked or will_mark else
                     'preserved' if technical_display(path.relative_to(ROOT).as_posix(), value) or preserved(value) or not re.search(r'[A-Za-z]', FORMAT.sub('', value).replace('0x', '')) or value in {
                         '%s', '%s\r\n%s', '%s\n%s', 'ANSI', 'Unicode', 'UTF-8', 'UTF-16',
                         'DPI', 'ASLR', 'CET', 'DEP', 'CF Guard', 'DLL', 'Guid', 'MVID', 'PCR', 'RTR',
                         'RID', 'RVA', 'SDDL', 'SID', 'SSDEEP', 'TLSH', 'TTL', 'VA', 'Id',
                         'SubjectPublicKeyInfo (SHA-256)', '<section placeholder>', 'Ping', 'Whois',
                         '&Ping', '&Whois'
                         , 'AVX (YMM)', 'AVX-512', 'SSE (XMM)', 'NEON (V)', 'LPAC', 'LUIDs',
                         'ModifiedId LUID', 'Origin LUID', 'Token LUID', 'Token SDDL', '0 ms...'
                         , 'AddressOfEntryPoint', 'BaseOfCode', 'BaseOfData', 'DllCharacteristics',
                         'FileAlignment', 'ImageVersion', 'LinkerVersion', 'LoaderFlags',
                         'NumberOfRvaAndSizes', 'NumberOfSections', 'NumberOfSymbols',
                         'OperatingSystemVersion', 'PointerToSymbolTable', 'SectionAlignment',
                         'SizeOfCode', 'SizeOfHeaders', 'SizeOfHeapCommit', 'SizeOfHeapReserve',
                         'SizeOfImage', 'SizeOfInitializedData', 'SizeOfOptionalHeader',
                         'SizeOfStackCommit', 'SizeOfStackReserve', 'SizeOfUninitializedData',
                         'SubsystemVersion', 'Win32VersionValue', 'FixedFileInfo', 'StringFileInfo',
                         'VarFileInfo', 'AppxManifest', 'MUI', 'SPC', 'SPKI', 'GUID',
                         'AppId', 'Atom',
                         '%.0f%%', '%.1f ms', '%s/s', 'Fz', 'V',
                         'MainNameTypes', 'MainTypeIDs', 'NETNATIVEBUILDINFO', 'TypeIDs', 'TypeNames',
                         '<a href="https://www.hybrid-analysis.com/">hybrid-analysis.com</a>'
                     } else 'pending')
            target = display_translation(value, name, translations)
            if state == 'marked' and not target:
                state = ('preserved' if technical_display(path.relative_to(ROOT).as_posix(), value) or preserved(value) or
                         not re.search(r'[A-Za-z]', FORMAT.sub('', value).replace('0x', '')) else 'pending-lookup-miss')
            elif state == 'marked' and target == value:
                state = 'preserved'
            rows.append([path.relative_to(ROOT).as_posix(), text.count('\n', 0, start) + 1,
                         name, argument, state, value, target])
        if changes:
            text = mark_ranges(text, changes)
            path.write_bytes((b'\xef\xbb\xbf' if data.startswith(b'\xef\xbb\xbf') else b'') + text.encode('utf-8'))
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--mark', action='store_true')
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    rows = inventory(args.mark)
    output = io.StringIO(newline='')
    writer = csv.writer(output, lineterminator='\n')
    writer.writerow(['file', 'line', 'api', 'argument', 'status', 'english', 'zh-CN'])
    writer.writerows(rows)
    target = ROOT / 'localization/dynamic-inventory.csv'
    value = output.getvalue()
    if args.check:
        if not target.exists() or target.read_bytes().decode('utf-8') != value:
            raise SystemExit('Stale dynamic-inventory.csv; run ui_strings.py')
    else:
        target.write_text(value, encoding='utf-8', newline='\n')
    print(f'Reviewed UI API literal arguments: {dict(collections.Counter(r[4] for r in rows))}')


if __name__ == '__main__':
    main()
