"""Inventory permission labels in ACL display copies and GUI access summaries."""
import argparse
import collections
import csv
import io
import json
import re

from localize import ROOT,context_catalog


def entries():
    source=(ROOT/'phlib/secdata.c').read_text(encoding='utf-8-sig')
    for table in re.finditer(r'ACCESS_ENTRIES\((\w+)\)\s*\{(.*?)\n\};',source,re.S):
        for row in re.finditer(r'^\s*\{ L("(?:[^"\\]|\\.)*"),\s*([^,]+),',table[2],re.M):
            yield source.count('\n',0,table.start(2)+row.start())+1,table[1],json.loads(row[1]),row[2]


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    context=context_catalog()['security-access']
    rows=[]
    for line,table,name,mask in entries():
        target=context.get(name,'')
        rows.append(['phlib/secdata.c',line,table,'display-copy-connected' if target and target!=name else 'label-review-pending',
            name,target,mask,'PhSecurityInformation_Create writes SI_ACCESS.pszName only; PhGetAccessStringForDisplay formats GUI summaries through the same numeric matcher. Raw Name/ShortName, masks, flags and SDK formatter remain unchanged. Native ACL/GUI tests not run.'])
    output=io.StringIO(newline='')
    writer=csv.writer(output,lineterminator='\n')
    writer.writerow(['file','line','object_table','source_review','english','zh-CN','access_mask','source_evidence'])
    writer.writerows(rows)
    data=output.getvalue().encode('utf-8')
    path=ROOT/'localization/access-label-inventory.csv'
    if args.check:
        if not path.exists() or path.read_bytes()!=data:
            raise SystemExit('Stale access-label-inventory.csv')
    else:
        path.write_bytes(data)
    print('Security access labels:',dict(collections.Counter(r[3] for r in rows)))


if __name__=='__main__':
    main()
