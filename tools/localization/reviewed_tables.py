"""Inventory the specifically reviewed static UI tables and label selectors.

These constants stay in English; localization is applied at their display sites.
This is an explicit scope list, not a claim about other arrays in the repository.
"""
import argparse
import csv
import io
import json
import re

from localize import ROOT, catalog, context_catalog
from ui_strings import arguments, ui_literals


def entries():
    path = ROOT / 'plugins/HardwareDevices/graphics.c'
    source = path.read_text(encoding='utf-8-sig')
    start = source.index('PPH_STRING GraphicsGetNodeEngineTypeString(')
    end = source.index('\n}', start)
    for match in re.finditer(r'PH_STRINGREF_INIT\(L("(?:[^"\\]|\\.)*")\)', source[start:end]):
        value = json.loads(match[1])
        if value != '3D':
            yield path, source.count('\n', 0, start + match.start()) + 1, 'gpu-engine/context', value
    path = ROOT / 'phlib/nativesocket.c'
    source = path.read_text(encoding='utf-8-sig')
    for name in ('SocketState', 'SocketType', 'GroupType', 'ProtectionLevel', 'MtuDiscovery', 'TcpState'):
        start = source.index('PCWSTR PhpAfdGet' + name + 'String(')
        end = source.index('\n}', start)
        for match in re.finditer(r'return L("(?:[^"\\]|\\.)*");', source[start:end]):
            yield path, source.count('\n', 0, start + match.start()) + 1, 'socket-value/context', json.loads(match[1])
    for _, _, a, _, value, _ in arguments(source, {'PhpSocketDisplayText': {0}}, False):
        yield path, source.count('\n', 0, a) + 1, 'socket flag/interface display branch', value
    path = ROOT / 'SystemInformer/devprv.c'
    source = path.read_text(encoding='utf-8-sig')
    contexts = context_catalog()
    for match in re.finditer(r'^\s*PH_DEVICE_FLAG\([^,]+,\s*L("(?:[^"\\]|\\.)*")\)', source, re.M):
        value = json.loads(match[1])
        # Resolve this table in its own context: DN_DISABLEABLE is described by
        # the old English label Disabled, but means that disabling is allowed.
        if value not in contexts['device-flags']:
            raise ValueError('Missing device flag context: ' + value)
        yield path, source.count('\n', 0, match.start()) + 1, 'device-flags/context', value
    for _, _, a, _, value, _ in arguments(source, {'PhpDeviceDisplayText': {0}}, False):
        yield path, source.count('\n', 0, a) + 1, 'device power display branch', value
    start = source.index('static const PH_ACCESS_ENTRY pdCap[]')
    end = source.index('\n    };', start)
    for match in re.finditer(r'L("Wake from D[0-3]"|"Warm eject")', source[start:end]):
        yield path, source.count('\n', 0, start + match.start()) + 1, 'device power flag display copy', json.loads(match[1])
    path = ROOT / 'phlib/symprv.c'
    source = path.read_text(encoding='utf-8-sig')
    for _, _, a, _, value, _ in arguments(source, {'PhpDiaDisplayText': {0}}, False):
        yield path, source.count('\n', 0, a) + 1, 'DIA attribute display branch', value
    path = ROOT / 'plugins/ExtendedTools/pwrgrid.c'
    source = path.read_text(encoding='utf-8-sig')
    start = source.index('PPH_STRING EtpFormatRelativeTimeString(')
    end = source.index('\n}\n', start)
    for match in re.finditer(r'PhLocalizeString\(L("(?:[^"\\]|\\.)*")\)', source[start:end]):
        yield path, source.count('\n', 0, start + match.start()) + 1, 'power forecast relative time', json.loads(match[1])
    path = ROOT / 'SystemInformer/log.c'
    source = path.read_text(encoding='utf-8-sig')
    start = source.index('static CONST PH_KEY_VALUE_PAIR PhpLogEntryTypePairs[]')
    end = source.index('\n};', start)
    for match in re.finditer(r'SREF\(L("(?:[^"\\]|\\.)*")\)', source[start:end]):
        yield path, source.count('\n', 0, start + match.start()) + 1, 'log type display reference', json.loads(match[1])
    for _, _, a, _, value, _ in arguments(source, {'PhpLogDisplayText': {0}}, False):
        yield path, source.count('\n', 0, a) + 1, 'log message display branch', value
    path = ROOT / 'plugins/NetworkTools/whois.c'
    source = path.read_text(encoding='utf-8-sig')
    for _, _, a, _, value, _ in arguments(source, {'NetworkToolspWhoisText': {0}}, False):
        yield path, source.count('\n', 0, a) + 1, 'WHOIS display branch', value
    path = ROOT / 'phlib/util.c'
    source = path.read_text(encoding='utf-8-sig')
    for _, _, a, _, value, _ in arguments(source, {'PhpRelativeTimeText': {0}}, False):
        yield path, source.count('\n', 0, a) + 1, 'relative time display branch', value
    path = ROOT / 'SystemInformer/thrdlist.c'
    source = path.read_text(encoding='utf-8-sig')
    for match in re.finditer(r'^\s*PH_OLE_TLS_FLAG\([^,]+,\s*L("(?:[^"\\]|\\.)*")\)', source, re.M):
        yield path, source.count('\n', 0, match.start()) + 1, 'COM flag display copy', json.loads(match[1])
    options = ROOT / 'SystemInformer/options.c'
    text = options.read_text(encoding='utf-8')
    for i, line in enumerate(text.splitlines(), 1):
        if not line.lstrip().startswith(('COLOR_ITEM(', 'COLOR_ITEM_USE(')):
            continue
        literals = re.findall(r'L("(?:[^"\\]|\\.)*")', line)
        for kind, value in zip(('name', 'description'), literals[-2:]):
            yield options, i, 'COLOR_ITEM.' + kind, json.loads(value)
    start = text.index('static PH_TRAYICON_NOTIFY_ITEM TrayIconNotifyItems[]')
    end = text.index('\n};', start)
    for match in re.finditer(r'L("(?:[^"\\]|\\.)*")', text[start:end]):
        yield options, text.count('\n', 0, start + match.start()) + 1, 'TrayIconNotifyItems', json.loads(match[1])
    for relative, signature in (
            ('plugins/ToolStatus/toolbar.c', 'PCWSTR ToolbarGetText('),
            ('plugins/ToolStatus/statusbar.c', 'PWSTR StatusBarGetText(')):
        path = ROOT / relative
        source = path.read_text(encoding='utf-8')
        start = source.index(signature)
        end = source.index('\n}', start)
        for match in re.finditer(r'L("(?:[^"\\]|\\.)*")', source[start:end]):
            yield path, source.count('\n', 0, start + match.start()) + 1, signature.split()[1][:-1], json.loads(match[1])
    for module in ('AgentTools', 'DotNetTools', 'ExtendedNotifications', 'ExtendedServices',
                   'ExtendedTools', 'HardwareDevices', 'NetworkTools', 'OnlineChecks',
                   'ToolStatus', 'Updater', 'UserNotes', 'WindowExplorer'):
        path = ROOT / 'plugins' / module / 'main.c'
        source = path.read_text(encoding='utf-8-sig')
        for match in re.finditer(r'info->(DisplayName|Description)\s*=\s*([^;]+);', source):
            for _, start, _, value, marked in ui_literals(match[2].strip(), match.start(2)):
                if not marked:
                    raise ValueError(f'Plugin metadata lacks lookup: {module}')
                yield path, source.count('\n', 0, start) + 1, 'plugin.' + match[1], value
    path = ROOT / 'phlib/controls/graphbar.c'
    source = path.read_text(encoding='utf-8-sig')
    for match in re.finditer(r'Segments\[\d\]\.Name\s*=\s*([^;]+);', source):
        for _, start, _, value, marked in ui_literals(match[1], match.start(1)):
            if not marked:
                raise ValueError('Memory graph legend lacks lookup')
            yield path, source.count('\n', 0, start) + 1, 'memory graph legend', value
    path = ROOT / 'plugins/AgentTools/consent.c'
    source = path.read_text(encoding='utf-8-sig')
    start = source.index('static PCWSTR longLabel =')
    end = source.index('AT_BUTTON_ROW row;', start)
    for match in re.finditer(r'L("(?:[^"\\]|\\.)*")', source[start:end]):
        yield path, source.count('\n', 0, start + match.start()) + 1, 'session policy selector', json.loads(match[1])
    path = ROOT / 'plugins/OnlineChecks/main.c'
    source = path.read_text(encoding='utf-8-sig')
    start = source.index('static PCWSTR statusLabels[]')
    end = source.index('};', start)
    for match in re.finditer(r'L("(?:[^"\\]|\\.)*")', source[start:end]):
        yield path, source.count('\n', 0, start + match.start()) + 1, 'online scan display state', json.loads(match[1])
    path = ROOT / 'plugins/AgentTools/schema.c'
    source = path.read_text(encoding='utf-8-sig')
    start = source.index('CONST AT_ACTION_INFO AtActionInfo[')
    end = source.index('\n};', start)
    literal = r'L("(?:[^"\\]|\\.)*")'
    # Verb and Headline are display text. The third field is AuditName and is
    # deliberately omitted, as are setting keys and the MCP JSON schemas below.
    for match in re.finditer(literal + r',\s*' + literal + r',\s*' + literal, source[start:end]):
        for slot, kind in ((1, 'Verb'), (2, 'Headline')):
            yield path, source.count('\n', 0, start + match.start(slot)) + 1, 'agent action.' + kind, json.loads(match[slot])
    path = ROOT / 'plugins/AgentTools/consent.c'
    source = path.read_text(encoding='utf-8-sig')
    start = source.index('PCWSTR AtConsentClassDescription(')
    end = source.index('\n}', start)
    for match in re.finditer(r'return L("(?:[^"\\]|\\.)*");', source[start:end]):
        yield path, source.count('\n', 0, start + match.start()) + 1, 'agent grant scope', json.loads(match[1])
    path = ROOT / 'tools/peview/pdb.c'
    source = path.read_text(encoding='utf-8-sig')
    for api, _, a, _, value, _ in arguments(source, {'PrintBool': {1}, 'PrintHex': {1}, 'PrintBSTR': {1}}, False):
        yield path, source.count('\n', 0, a) + 1, 'DIA detail.' + api, value
    from composed_strings import REVIEWED_DATA
    path = ROOT / 'SystemInformer/memlist.c'
    source = path.read_text(encoding='utf-8-sig')
    for api, _, a, _, value, _ in arguments(source, {'PhpMemoryUseText': {0}}, False):
        if value not in REVIEWED_DATA['SystemInformer/memlist.c']:
            yield path, source.count('\n', 0, a) + 1, 'memory UI adapter', value
    path = ROOT / 'SystemInformer/heapinfo.c'
    source = path.read_text(encoding='utf-8-sig')
    start = source.index('PCWSTR PhGetProcessHeapClassText(')
    end = source.index('\n}', start)
    for match in re.finditer(r'return L("(?:[^"\\]|\\.)*");', source[start:end]):
        yield path, source.count('\n', 0, start + match.start()) + 1, 'heap class display', json.loads(match[1])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    translations = catalog()
    contexts = context_catalog()
    output = io.StringIO(newline='')
    writer = csv.writer(output, lineterminator='\n')
    writer.writerow(['file', 'line', 'table', 'status', 'english', 'zh-CN'])
    count = 0
    pending = 0
    for path, line, table, value in entries():
        translated = (contexts[table[:-len('/context')]].get(value, '') if table.endswith('/context')
                      else translations.get(value, ''))
        pending += not bool(translated)
        count += 1
        writer.writerow([path.relative_to(ROOT).as_posix(), line, table,
                         'connected-at-display' if translated else 'pending', value, translated])
    target = ROOT / 'localization/reviewed-tables.csv'
    data = output.getvalue().encode('utf-8')
    if args.check:
        if not target.exists() or target.read_bytes() != data:
            raise SystemExit('Stale reviewed-tables.csv')
    else:
        target.write_bytes(data)
    print(f'Reviewed static tables and selectors: {count} entries, {pending} pending translations')
    if pending:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
