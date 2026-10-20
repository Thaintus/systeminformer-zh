"""Inventory HardwareDevices column captions separately from device model data."""
import argparse
import collections
import csv
import io
import json
import re

from localize import ROOT, preserved, resolved_catalog


def entries():
    relative = 'plugins/HardwareDevices/devicetree.c'
    source = (ROOT / relative).read_text(encoding='utf-8-sig')
    for match in re.finditer(r'\{\s*(PhDeviceProperty\w+),\s*L("(?:[^"\\]|\\.)*"),', source):
        yield relative, source.count('\n', 0, match.start()) + 1, match[1], json.loads(match[2])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    translations = resolved_catalog()
    output = io.StringIO(newline='')
    writer = csv.writer(output, lineterminator='\n')
    writer.writerow(['file', 'line', 'property_class', 'status', 'english', 'zh-CN'])
    counts = collections.Counter()
    for relative, line, prop, value in entries():
        target = translations.get(value, '')
        state = 'translated-caption' if target and target != value else 'technical-caption-preserved' if target == value or preserved(value) else 'pending-caption'
        counts[state] += 1
        writer.writerow([relative, line, prop, state, value, target])
    data = output.getvalue().encode('utf-8')
    path = ROOT / 'localization/device-caption-inventory.csv'
    if args.check:
        if not path.exists() or path.read_bytes() != data:
            raise SystemExit('Stale device-caption-inventory.csv')
    else:
        path.write_bytes(data)
    print('Device column captions:', dict(counts))
    pending = [value for _, _, _, value in entries() if value not in translations and not preserved(value)]
    if pending:
        print('Pending captions: ' + json.dumps(pending, ensure_ascii=False))


if __name__ == '__main__':
    main()
