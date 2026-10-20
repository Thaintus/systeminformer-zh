"""Generate a file-level inventory; counts are triage evidence, not coverage."""
import collections
import csv
import io
import json
from pathlib import Path

from localize import ROOT, resource_files, tracked
from ui_strings import TOKEN, inventory, source_files


def main():
    rows = inventory()
    dynamic = collections.defaultdict(collections.Counter)
    for row in rows:
        dynamic[row[0]][row[4]] += 1
    output = io.StringIO(newline='')
    writer = csv.writer(output, lineterminator='\n')
    writer.writerow(['file', 'wide_literal_candidates', 'marked_UI_arguments',
                     'preserved_UI_arguments', 'pending_UI_arguments', 'review_status'])
    counts = collections.Counter()
    for path in source_files(include_headers=True):
        relative = path.relative_to(ROOT).as_posix()
        text = path.read_text(encoding='utf-8-sig')
        literals = sum(t.group().startswith('L"') for t in TOKEN.finditer(text))
        values = dynamic[relative]
        writer.writerow([relative, literals, values['marked'], values['preserved'],
                         values['pending'], 'needs-human-review'])
        counts['source_files'] += 1
        counts['wide_literal_candidates'] += literals
        counts.update(values)
    target = ROOT / 'localization/file-inventory.csv'
    target.write_text(output.getvalue(), encoding='utf-8', newline='\n')
    print(json.dumps(dict(counts), ensure_ascii=False, indent=2))
    print('WARNING: This candidate index is partial. Separate inventories cover selected tables, '
          'formats, counted display references, drawing, help and schema; arbitrary variables, '
          'model producers and additional callers still require human review.')


if __name__ == '__main__':
    main()
