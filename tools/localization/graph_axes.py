"""Track reviewed numeric graph-axis callbacks and invalidate changed definitions."""
import argparse
import collections
import csv
import hashlib
import io
import json
import re

from localize import ROOT
from ui_strings import TOKEN, source_files


def definition(source, name):
    match = re.search(r'PPH_STRING\s+' + re.escape(name) + r'\([^;{}]*\)\s*\{', source)
    if not match:
        return None
    depth = 1
    for token in TOKEN.finditer(source, match.end()):
        if token.group() == '{':
            depth += 1
        elif token.group() == '}':
            depth -= 1
            if depth == 0:
                return source[match.start():token.end()]
    return None


def collect():
    reviews = json.loads((ROOT / 'localization/graph-axis-reviews.json').read_text(encoding='utf-8'))
    valid = {}
    for name, review in reviews.items():
        source = (ROOT / review['file']).read_text(encoding='utf-8-sig')
        body = definition(source, name)
        valid[name] = bool(body and hashlib.sha256(body.encode('utf-8')).hexdigest() == review['sha256'])
    for path in source_files():
        source = path.read_text(encoding='utf-8-sig')
        for match in re.finditer(r'\bLabelYFunction\s*=\s*(\w+)', source):
            name = match[1]
            state = 'reviewed-numeric-units' if valid.get(name) else 'callback-review-pending'
            yield [path.relative_to(ROOT).as_posix(),source.count('\n',0,match.start())+1,
                   name,state,reviews.get(name,{}).get('reason','Unreviewed callback binding')]


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    rows=list(collect())
    output=io.StringIO(newline='')
    writer=csv.writer(output,lineterminator='\n')
    writer.writerow(['file','line','callback','source_review','source_evidence'])
    writer.writerows(rows)
    data=output.getvalue().encode('utf-8')
    path=ROOT/'localization/graph-axis-inventory.csv'
    if args.check:
        if not path.exists() or path.read_bytes()!=data:
            raise SystemExit('Stale graph-axis-inventory.csv')
    else:
        path.write_bytes(data)
    print('Graph axis bindings:',dict(collections.Counter(r[3] for r in rows)))


if __name__=='__main__':
    main()
