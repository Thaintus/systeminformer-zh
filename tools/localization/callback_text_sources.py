"""Trace system-information panels, mini-info callbacks and numeric tray painters."""
import argparse
import collections
import csv
import hashlib
import io
import json
import re

from localize import ROOT
from source_calls import calls
from ui_strings import TOKEN,source_files

MESSAGES={'SysInfoGraphDrawPanel','MiListSectionGetUsageText','MiListSectionGetTitleText'}
FUNCTIONS={'SystemInformer/miniinfo.c':{'PhMipGraphsCreateRowNode','PhMipGraphsInitializeRows',
    'PhMipListSectionTreeNewCallback','PhpMipDrawFloatingBallGraphCard','PhMipGraphsFormatTooltipCpu'}}


def braced(source,start):
    depth=0
    for token in TOKEN.finditer(source,start):
        if token.group()=='{':depth+=1
        elif token.group()=='}':
            depth-=1
            if depth==0:return source[start:token.end()]
    raise ValueError('Unclosed reviewed source block')


def bodies():
    for path in source_files():
        source=path.read_text(encoding='utf-8-sig')
        relative=path.relative_to(ROOT).as_posix()
        counts=collections.Counter()
        for match in re.finditer(r'case\s+('+'|'.join(sorted(MESSAGES))+r')\s*:\s*\{',source):
            message=match[1]
            counts[message]+=1
            key=message+':'+str(counts[message])
            body=braced(source,source.index('{',match.start()))
            yield relative,source.count('\n',0,match.start())+1,key,body
        for name in sorted(FUNCTIONS.get(relative,set())):
            match=re.search(r'\b'+name+r'\([^;{}]*\)\s*\{',source)
            if not match:raise ValueError('Missing mini-info definition '+name)
            body=braced(source,source.index('{',match.start()))
            yield relative,source.count('\n',0,match.start())+1,name,body
        for api,start,args in calls(source,{'PhDrawTrayIconText'}):
            if len(args)<4 or '_In_' in args[0][2]:continue
            # Protect the complete caller file, not just its final call; each
            # numeric producer was manually inspected before recording a hash.
            counts[api]+=1
            yield relative,source.count('\n',0,start)+1,api+':'+str(counts[api]),source


def collect():
    reviews=json.loads((ROOT/'localization/callback-text-reviews.json').read_text(encoding='utf-8'))
    for relative,line,key,body in bodies():
        review=reviews.get(relative+'|'+key,{})
        valid=hashlib.sha256(body.encode('utf-8')).hexdigest()==review.get('sha256')
        yield [relative,line,key,'source-reviewed' if valid else 'callback-review-pending',review.get('reason','Trace every fixed label and external value before accepting this callback.')]


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    rows=list(collect())
    output=io.StringIO(newline='')
    writer=csv.writer(output,lineterminator='\n')
    writer.writerow(['file','line','callback_or_producer','source_review','source_evidence'])
    writer.writerows(rows)
    data=output.getvalue().encode('utf-8')
    path=ROOT/'localization/callback-text-inventory.csv'
    if args.check:
        if not path.exists() or path.read_bytes()!=data:raise SystemExit('Stale callback-text-inventory.csv')
    else:path.write_bytes(data)
    print('Panel/mini/tray sources:',dict(collections.Counter(r[3] for r in rows)))


if __name__=='__main__':main()
