"""Inventory reviewed built-in plugin header producers; IDs remain unchanged."""
import argparse
import collections
import csv
import io
import re

from localize import ROOT, preserved, resolved_catalog
from ui_strings import arguments, ui_literals


def entries():
    # These functions build PH_TREENEW_COLUMN and pass it to the host's
    # PhPluginAddTreeNewColumn display-copy adapter.
    for relative in ('plugins/NetworkTools/main.c', 'plugins/OnlineChecks/main.c',
                     'plugins/UserNotes/main.c'):
        source = (ROOT / relative).read_text(encoding='utf-8-sig')
        for match in re.finditer(r'\bcolumn\.Text\s*=\s*([^;]+);', source):
            for _, a, _, value, _ in ui_literals(match[1].strip(), match.start(1)):
                yield relative, source.count('\n', 0, a) + 1, 'PH_TREENEW_COLUMN.Text', value
    for relative, api, index in (
            ('plugins/DotNetTools/treeext.c', 'AddTreeNewColumn', 4),
            ('plugins/ExtendedTools/treeext.c', 'EtpAddTreeNewColumn', 2)):
        source = (ROOT / relative).read_text(encoding='utf-8-sig')
        for _, _, a, _, value, _ in arguments(source, {api: {index}}, False):
            yield relative, source.count('\n', 0, a) + 1, api, value
        if relative == 'plugins/ExtendedTools/treeext.c':
            # Constant COLUMN_INFO rows keep their enum SubId and English key.
            for match in re.finditer(r'\{\s*ET\w+\s*,\s*(L"(?:[^"\\]|\\.)*")\s*,', source):
                for _, a, _, value, _ in ui_literals(match[1], match.start(1)):
                    yield relative, source.count('\n', 0, a) + 1, 'COLUMN_INFO.Text', value


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    translations = resolved_catalog()
    output = io.StringIO(newline='')
    writer = csv.writer(output, lineterminator='\n')
    writer.writerow(['file', 'line', 'producer', 'status', 'english', 'zh-CN'])
    counts = collections.Counter()
    for relative, line, producer, value in entries():
        target = translations.get(value, '')
        state = ('connected-display-entry' if target and target != value else
                 'technical-preserved' if target == value or preserved(value) or value in {'AppDomain'} else
                 'needs-header-context-review')
        counts[state] += 1
        writer.writerow([relative, line, producer, state, value, target])
    data = output.getvalue().encode('utf-8')
    path = ROOT / 'localization/plugin-column-inventory.csv'
    if args.check:
        if not path.exists() or path.read_bytes() != data:
            raise SystemExit('Stale plugin-column-inventory.csv')
    else:
        path.write_bytes(data)
    print('Plugin header producers:', dict(counts))


if __name__ == '__main__':
    main()
