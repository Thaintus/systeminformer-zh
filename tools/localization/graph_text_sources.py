"""Inventory graph overlays and status-bar text with manually reviewed producer hashes.

Hashes intentionally invalidate a review after any edit to its producer file.
Regenerating inventories never updates the review manifest automatically.
"""
import argparse
import collections
import csv
import hashlib
import io
import json
import re

from localize import ROOT
from source_calls import calls
from ui_strings import source_files


def review_valid(source,review):
    if hashlib.sha256(source.encode('utf-8')).hexdigest()!=review.get('sha256'):
        return False
    for relative,digest in review.get('dependencies',{}).items():
        dependency=(ROOT/relative).read_text(encoding='utf-8-sig')
        if hashlib.sha256(dependency.encode('utf-8')).hexdigest()!=digest:
            return False
    return True


def collect():
    reviews=json.loads((ROOT/'localization/graph-text-reviews.json').read_text(encoding='utf-8'))
    for path in source_files():
        source=path.read_text(encoding='utf-8-sig')
        relative=path.relative_to(ROOT).as_posix()
        review=reviews.get(relative,{})
        reviewed=review_valid(source,review)
        for api,location,args in calls(source,{'PhSetGraphText','PhSetGraphText2','SendMessage','SendMessageW'}):
            if api.startswith('SendMessage'):
                if len(args)!=4 or args[1][2]!='SB_SETTEXT':
                    continue
                kind='statusbar'
                expr=args[3][2]
            else:
                if len(args)<3 or '_In_' in args[0][2]:
                    continue
                kind='graph-overlay'
                expr=args[2][2]
            state='source-reviewed' if reviewed and expr in review.get('expressions',[]) else 'producer-review-pending'
            yield [relative,source.count('\n',0,location)+1,api,kind,state,expr,
                   review.get('reason','Review the complete producer and preserve raw values before accepting it.')]
        for match in re.finditer(r'\b(?:[A-Za-z_]\w*[Dd]rawInfo|DrawInfo|drawInfo)(?:->|\.)Text2?\s*=\s*([^;]+);',source):
            expr=match[1].strip()
            if relative=='phlib/graph.c' and expr=='*Text':
                state='counted-forwarder'
                reason='PhSetGraphText/2 copy the counted Text reference into DrawInfo; concrete callers are tracked individually. Measurement and draw use Text.Length; no formatting or translation occurs here.'
            elif relative=='SystemInformer/notifico.c' and expr=='*Text':
                state='separate-tray-renderer'
                reason='PhDrawTrayIconText paints its own caller-provided text, not a graph control overlay. Tray producers retain a separate open source review.'
            else:
                state='producer-review-pending'
                reason='New direct graph/tray text assignment; trace the owning renderer and actual producer.'
            yield [relative,source.count('\n',0,match.start())+1,'DrawInfo.Text assignment','assignment',state,expr,reason]


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    rows=list(collect())
    output=io.StringIO(newline='')
    writer=csv.writer(output,lineterminator='\n')
    writer.writerow(['file','line','api','kind','source_review','text_expression','source_evidence'])
    writer.writerows(rows)
    data=output.getvalue().encode('utf-8')
    path=ROOT/'localization/graph-text-source-inventory.csv'
    if args.check:
        if not path.exists() or path.read_bytes()!=data:
            raise SystemExit('Stale graph-text-source-inventory.csv')
    else:
        path.write_bytes(data)
    print('Graph/status text producers:',dict(collections.Counter(r[4] for r in rows)))
    for row in rows:
        if row[4]=='producer-review-pending':
            print(row)


if __name__=='__main__':
    main()
