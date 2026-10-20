"""Separate real Chinese text from technical preservation and format-only keys."""
import argparse
import collections
import csv
import io
import re

from localize import ROOT, format_signature, resolved_catalog


def classification(english, chinese):
    if english == chinese:
        return 'technical-unchanged-not-translated'
    if re.search(r'[\u3400-\u9fff\uf900-\ufaff]', chinese):
        return 'chinese-text'
    return 'technical-or-format-only-not-translated'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    output = io.StringIO(newline='')
    writer = csv.writer(output, lineterminator='\n')
    writer.writerow(['english', 'zh-CN', 'status', 'format_validation'])
    counts = collections.Counter()
    for english, chinese in resolved_catalog().items():
        if not chinese or format_signature(english) != format_signature(chinese):
            raise ValueError(f'Empty translation or changed format: {english!r}')
        state = classification(english, chinese)
        counts[state] += 1
        writer.writerow([english, chinese, state, 'printf-and-numbered-expansion-match'])
    path = ROOT / 'localization/catalog-inventory.csv'
    data = output.getvalue().encode('utf-8')
    if args.check:
        if not path.exists() or path.read_bytes() != data:
            raise SystemExit('Stale catalog-inventory.csv')
    else:
        path.write_bytes(data)
    print('Catalog content:', dict(counts), '(English misses are not catalog translations)')


if __name__ == '__main__':
    main()
