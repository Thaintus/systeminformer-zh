"""Generate a Chinese settings-help companion, retaining English on misses."""
import argparse
import collections
import copy
import csv
import io
import json

from localize import ROOT
from schema_templates import translate

SOURCE = ROOT / 'SystemInformer/resources/settings.schema.json'
TARGET = SOURCE.with_name('settings.schema.zh-CN.json')
CATALOG = ROOT / 'localization/schema-zh-CN.json'


def load(path):
    def unique(pairs):
        result = {}
        for key, value in pairs:
            if key in result:
                raise ValueError(f'Duplicate key in {path.name}: {key}')
            result[key] = value
        return result
    return json.loads(path.read_text(encoding='utf-8'), object_pairs_hook=unique)


def generate():
    source = load(SOURCE)
    translations = load(CATALOG)
    overrides = load(ROOT / 'localization/schema-overrides.zh-CN.json')
    unknown = overrides.keys() - source['properties'].keys()
    if unknown:
        raise ValueError(f'Unknown setting description keys: {sorted(unknown)}')
    result = copy.deepcopy(source)
    rows = []

    def visit(item, location):
        if isinstance(item, dict):
            for key, value in item.items():
                path = location + '/' + key
                if key in {'description', 'title'} and isinstance(value, str):
                    parts = value.split('\n\n')
                    translated = [translations.get(part) or translate(part) for part in parts]
                    if key == 'description' and location.startswith('/properties/'):
                        setting = location[len('/properties/'):]
                        if setting in overrides:
                            translated[-1] = ('设置：' if parts[-1].startswith('Setting: ') else '') + overrides[setting]
                    hits = sum(part is not None for part in translated)
                    translated = [target if target is not None else original for original, target in zip(parts, translated)]
                    item[key] = '\n\n'.join(translated)
                    state = 'translated-help' if hits == len(parts) else 'partial-english-fallback' if hits else 'english-fallback'
                    rows.append([path, state, value, item[key]])
                else:
                    visit(value, path)
        elif isinstance(item, list):
            for index, value in enumerate(item):
                visit(value, location + '/' + str(index))

    visit(result, '')
    result['$id'] = source['$id'].replace('settings.schema.json', 'settings.schema.zh-CN.json')
    return result, rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    result, rows = generate()
    output = io.StringIO(newline='')
    writer = csv.writer(output, lineterminator='\n')
    writer.writerow(['json_pointer', 'status', 'english', 'zh-CN-or-fallback'])
    writer.writerows(rows)
    outputs = {TARGET: json.dumps(result, ensure_ascii=False, indent=2) + '\n',
               ROOT / 'localization/schema-inventory.csv': output.getvalue()}
    for path, text in outputs.items():
        data = text.encode('utf-8')
        if args.check:
            if not path.exists() or path.read_bytes() != data:
                raise SystemExit(f'Stale {path.relative_to(ROOT)}')
        else:
            path.write_bytes(data)
    print('Settings help:', dict(collections.Counter(row[1] for row in rows)))


if __name__ == '__main__':
    main()
