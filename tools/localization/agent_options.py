"""Trace GUI-only AgentTools tool labels, access text and listener status."""
import argparse,csv,hashlib,io,json,re
from localize import ROOT,context_catalog,resolved_catalog
from callback_text_sources import braced
from ui_strings import TOKEN

def body(source,name):
 m=re.search(r'(?m)^(?:\w+\s+)+'+name+r'\([^;{}]*\)\s*\{',source)
 if not m:raise ValueError('Missing GUI producer '+name)
 return braced(source,source.index('{',m.start()))
def collect():
 schema=(ROOT/'plugins/AgentTools/schema.c').read_text(encoding='utf-8-sig');source=(ROOT/'plugins/AgentTools/options.c').read_text(encoding='utf-8-sig');start=schema.index('CONST AT_TOOL AtTools[]');end=schema.index('CONST ULONG AtToolCount',start)
 pairs=re.findall(r'"([a-z0-9_]+)", L"([^"\\]*(?:\\.[^"\\]*)*)", AtTier',schema[start:end]);rows=[];contexts=context_catalog()['agent-tool'];values=resolved_catalog()
 for function in ['AtpToolsTreeNewCallback','AtpToolsSortFunction','AtpToolsFilterCallback']:
  if 'PhLocalizeStringContext(L"agent-tool",' not in body(source,function):raise ValueError('Missing display adapter in '+function)
 for identity,label in pairs:rows.append(['plugins/AgentTools/schema.c','AtTools / GUI boundary',identity,label,contexts.get(label,''),'display-adapted' if contexts.get(label) else 'review-required','Only cell/sort/filter use the context lookup; source Name, Definition, policy setting and protocol title are not rewritten.'])
 for function in ['AtpAccessText','AtpAuthorizationText','AtpUpdateStatus']:
  part=body(source,function)
  for token in TOKEN.finditer(part):
   if not token.group().startswith('L"'):continue
   label=json.loads(token.group()[1:])
   if not re.search('[A-Za-z]',label):continue
   rows.append(['plugins/AgentTools/options.c',function,'',label,values.get(label,''),'display-adapted' if values.get(label) else 'review-required','GUI-only controlled policy/status text. Numeric policy, pipe name, session ID and OS error payload retain their original values.'])
 return rows

def main():
 p=argparse.ArgumentParser();p.add_argument('--check',action='store_true');a=p.parse_args();rows=collect();out=io.StringIO(newline='');w=csv.writer(out,lineterminator='\n');w.writerow(['file','producer','original_identity','english','display','status','evidence']);w.writerows(rows);data=out.getvalue().encode('utf-8');p=ROOT/'localization/agent-options-inventory.csv'
 if a.check:
  if not p.exists() or p.read_bytes()!=data:raise SystemExit('Stale agent-options-inventory.csv')
 else:p.write_bytes(data)
 print('AgentTools GUI:',len(rows),'rows;',sum(r[5]=='review-required' for r in rows),'require review')
if __name__=='__main__':main()
