"""Evidence for literal list cells and TreeNew display-output references."""
import argparse
import collections
import csv
import io
import re

from display_values import technical_display
from localize import FORMAT, ROOT, display_translation, preserved, resolved_catalog
from ui_strings import arguments, source_files


def collect():
    translations = resolved_catalog()
    for path in source_files():
        relative = path.relative_to(ROOT).as_posix()
        source = path.read_text(encoding='utf-8-sig')
        for api, _, a, _, value, marked in arguments(source):
            name = api.split('/')[0]
            if name not in {'PhSetListViewSubItem', 'PhInitializeStringRef'} or not value:
                continue
            reason = technical_display(relative, value)
            if marked:
                state = 'connected-display-literal'
                reason = ('TreeNew display callback output computes reference length from the translated text.'
                          if name == 'PhInitializeStringRef' else
                          'Explicit display-cell lookup; model/row identity remains in its original data object.')
            elif reason:
                state = 'technical-value-preserved'
            elif preserved(value) or value in {'ASLR', 'CET', 'CF Guard'} or not re.search(r'[A-Za-z]', FORMAT.sub('', value).replace('0x', '')):
                state = 'technical-value-preserved'
                reason = 'Existing technical literal allowlist, numeric value or punctuation; original representation retained.'
            else:
                state = 'needs-cell-context-review'
                reason = 'Unmarked literal: inspect display/data role and any text readback before translation.'
            yield [relative, source.count('\n', 0, a) + 1, api, state, value,
                   display_translation(value, api, translations), reason, 'not-run']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    output = io.StringIO(newline='')
    writer = csv.writer(output, lineterminator='\n')
    writer.writerow(['file', 'line', 'api', 'status', 'english', 'zh-CN', 'source_evidence', 'runtime_check'])
    rows = list(collect())
    writer.writerows(rows)
    path = ROOT / 'localization/display-value-inventory.csv'
    data = output.getvalue().encode('utf-8')
    if args.check:
        if not path.exists() or path.read_bytes() != data:
            raise SystemExit('Stale display-value-inventory.csv')
    else:
        path.write_bytes(data)
    print('Literal display values:', dict(collections.Counter(row[3] for row in rows)))


if __name__ == '__main__':
    main()
