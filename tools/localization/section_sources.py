"""Review stable options/PE section identities separately from visible titles."""
import argparse,collections,csv,io,json
from localize import ROOT,resolved_catalog,context_catalog
from source_calls import calls
from ui_strings import source_files,ui_literals

# These are PE format/feature abbreviations; they are visible technical names.
TECHNICAL={'TLS','ProdID','CFG','EH Continuations','CHPE','CLR','PGO','PDB','ELF','NativeAOT','POGO','CRT','MUI','GetLoadLibrary','GetProcAddress'}
def collect():
 values=resolved_catalog();contexts=context_catalog();section=contexts.get('options-section',{})
 for path in source_files():
  relative=path.relative_to(ROOT).as_posix();source=path.read_text(encoding='utf-8-sig')
  apis={'PvCreateTabSection'} if relative.startswith('tools/peview/') else {'PhOptionsCreateSection','PhOptionsCreateSection2','CreateSection'} if relative.startswith(('SystemInformer/','plugins/')) else set()
  for api,location,args in calls(source,apis):
   if not args or '_In_' in args[0][2]:continue
   a,b,expr=args[0];literals=list(ui_literals(expr,a))
   if not literals:continue
   for _,_,_,text,_ in literals:
    target=(section.get(text) or values.get(text)) if api!='PvCreateTabSection' else values.get(text)
    state='localized-title-stable-name' if target else 'technical-title' if api=='PvCreateTabSection' and text in TECHNICAL else 'section-title-pending'
    reason='Original Name remains the lookup/restore identity; only the tree/tab caption is translated. Unknown plugin names fall back unchanged.'
    yield [relative,source.count('\n',0,location)+1,api,state,text,target or text,reason]
def main():
 p=argparse.ArgumentParser();p.add_argument('--check',action='store_true');a=p.parse_args();rows=list(collect());out=io.StringIO(newline='');w=csv.writer(out,lineterminator='\n');w.writerow(['file','line','api','status','original_identity','display_title','source_evidence']);w.writerows(rows);data=out.getvalue().encode('utf-8');path=ROOT/'localization/section-source-inventory.csv'
 if a.check:
  if not path.exists() or path.read_bytes()!=data:raise SystemExit('Stale section-source-inventory.csv')
 else:path.write_bytes(data)
 print('Options/PE section sources:',dict(collections.Counter(r[3] for r in rows)))
 for r in rows:
  if r[3]=='section-title-pending':print(r[:6])
if __name__=='__main__':main()
