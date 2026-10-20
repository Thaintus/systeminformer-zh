"""Inventory static file-dialog type descriptions and preserve their patterns."""
import argparse
import collections
import csv
import io
import json
import re

from localize import ROOT, resolved_catalog
from ui_strings import source_files


def entries():
    for path in source_files():
        source=path.read_text(encoding='utf-8-sig')
        for block in re.finditer(r'PH_FILETYPE_FILTER\s+\w+\[\s*\]\s*=\s*\{(.*?)\n\s*\};',source,re.S):
            for row in re.finditer(r'\{\s*L("(?:[^"\\]|\\.)*"),\s*L("(?:[^"\\]|\\.)*")\s*\}',block[1]):
                yield path.relative_to(ROOT).as_posix(),source.count('\n',0,block.start(1)+row.start())+1,json.loads(row[1]),json.loads(row[2])


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    values=resolved_catalog()
    rows=[]
    for file,line,name,pattern in entries():
        target=values.get(name,'')
        state='connected-description' if target and target!=name else 'description-review-pending'
        rows.append([file,line,state,name,target,pattern,'Pattern stays raw; name lookup at PhSetFileDialogFilter; GUI not run'])
    output=io.StringIO(newline='')
    writer=csv.writer(output,lineterminator='\n')
    writer.writerow(['file','line','status','english','zh-CN','pattern','source_evidence'])
    writer.writerows(rows)
    data=output.getvalue().encode('utf-8')
    path=ROOT/'localization/file-filter-inventory.csv'
    if args.check:
        if not path.exists() or path.read_bytes()!=data:
            raise SystemExit('Stale file-filter-inventory.csv')
    else:
        path.write_bytes(data)
    print('File filter descriptions:',dict(collections.Counter(r[2] for r in rows)))
    print('Pending:',sorted({r[3] for r in rows if r[2]=='description-review-pending'}))


if __name__=='__main__':
    main()
