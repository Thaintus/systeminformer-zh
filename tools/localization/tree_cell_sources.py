"""Track every first-party TreeNewGetCellText callback with its display producers."""
import argparse,collections,csv,hashlib,io,json,re
from localize import ROOT
from ui_strings import source_files
from callback_text_sources import braced

def bodies():
    for path in source_files():
        source=path.read_text(encoding='utf-8-sig');number=0
        for match in re.finditer(r'case\s+TreeNewGetCellText\s*:\s*\{',source):
            number+=1;start=source.index('{',match.start())
            yield path.relative_to(ROOT).as_posix(),source.count('\n',0,match.start())+1,str(number),braced(source,start)

def collect():
    path=ROOT/'localization/tree-cell-reviews.json';reviews=json.loads(path.read_text(encoding='utf-8')) if path.exists() else {}
    for relative,line,key,body in bodies():
        review=reviews.get(relative+'|'+key,{})
        valid=hashlib.sha256(body.encode('utf-8')).hexdigest()==review.get('sha256')
        valid=valid and all(hashlib.sha256((ROOT/f).read_text(encoding='utf-8-sig').encode('utf-8')).hexdigest()==d for f,d in review.get('dependencies',{}).items())
        yield [relative,line,key,'source-reviewed' if valid else 'cell-producer-review-pending',review.get('reason','Trace typed labels, actual external values, formatters and cache ownership before accepting this callback.')]

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--check',action='store_true');args=parser.parse_args()
    rows=list(collect());out=io.StringIO(newline='');writer=csv.writer(out,lineterminator='\n');writer.writerow(['file','line','callback_number','source_review','source_evidence']);writer.writerows(rows)
    data=out.getvalue().encode('utf-8');path=ROOT/'localization/tree-cell-source-inventory.csv'
    if args.check:
        if not path.exists() or path.read_bytes()!=data:raise SystemExit('Stale tree-cell-source-inventory.csv')
    else:path.write_bytes(data)
    print('TreeNew cell callbacks:',dict(collections.Counter(r[3] for r in rows)))

if __name__=='__main__':main()
