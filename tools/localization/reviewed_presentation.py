"""Trace the reviewed KSI/memory-command/ALPC presentation chains."""
import argparse,csv,hashlib,io,re,json
from localize import ROOT,resolved_catalog,context_catalog
from ui_strings import arguments,source_files,ui_literals

# Reviewed acceptance text, independent of the runtime lookup/fallback table.
ALPC_TYPES = (
 ('Unconnected', '未连接', None),
 ('Server connection', '服务端连接', 1),
 ('Client communication', '客户端通信', 2),
 ('Server communication', '服务端通信', 3),
)

def alpc_type_rows(source, translations):
 """Require each captured state branch and its actual localized display path."""
 marker='FORCEINLINE PPH_STRING PhpFormatAlpcStateForDisplay('
 body=source[source.index(marker):] if marker in source else ''
 switch=re.search(r'switch\s*\(\(State\s*>>\s*1\)\s*&\s*3\)\s*\{(.*?)\}',body,re.S)
 branches=switch[1] if switch else ''
 localized=bool(re.search(r'type\s*=\s*PhLocalizeStringContext\(L"alpc-state",\s*type\)',body))
 displayed=bool(re.search(r'PhFormatString\(L"0x%08lX \(%s, %s\)",\s*State,\s*type,',body)) and bool(re.search(r'PhFormatString\(L"0x%08lX \(%s\)",\s*State,\s*type\)',body))
 rows=[]
 for english,expected,state in ALPC_TYPES:
  prefix=r'default' if state is None else rf'case\s+{state}'
  mapping=re.search(prefix+r'\s*:\s*type\s*=\s*L"'+re.escape(english)+r'"\s*;\s*break\s*;',branches)
  target=translations.get(english,'')
  adapted=target==expected and bool(mapping) and localized and displayed
  line=source.count('\n',0,source.index(mapping[0]))+1 if mapping else 0
  rows.append(['SystemInformer/include/uipresentation.h',line,'ALPC captured type',english,target,'display-adapted' if adapted else 'review-required','Requires reviewed Chinese text, the corresponding state-bit branch, context lookup, and both displayed format paths; native tests use independent literal expectations.'])
 return rows

def collect():
 values=resolved_catalog();contexts=context_catalog();rows=[]
 deps=['SystemInformer/include/ksisup.h','SystemInformer/ksisup.c','SystemInformer/memlists.c','SystemInformer/include/memlistcommandp.h','SystemInformer/include/uipresentation.h','SystemInformer/include/alpcstatep.h','SystemInformer/hndlprp.c']
 # Hash the tracked LF text regardless of checkout line endings. Keep all other bytes.
 digest={f:hashlib.sha256((ROOT/f).read_bytes().replace(b'\r\n',b'\n')).hexdigest() for f in deps}
 apis={'PhShowKsiMessage','PhShowKsiMessageEx','PhShowKsiMessage2','PhGetKsiMessage','PhShowKsiNotConnected','PhGetKsiNotConnectedString','PhpCreateCommandStatusString'}
 for path in source_files(include_headers=True):
  source=path.read_text(encoding='utf-8-sig');file=path.relative_to(ROOT).as_posix()
  for api,arg,a,b,text,marked in arguments(source):
   if api.split('/')[0] not in apis:continue
   target=values.get(text,text)
   rows.append([file,source.count('\n',0,a)+1,'KSI/status wrapper',text,target,'display-adapted' if marked or not re.search('[A-Za-z]',text.replace('%s','')) else 'review-required','Explicit format/title or payload lookup; varargs preserve actual names, system descriptions and numeric status.'])
 source=(ROOT/'SystemInformer/memlists.c').read_text(encoding='utf-8-sig');start=source.index('static const PH_MEMORY_LIST_COMMAND_ENTRY PhMemoryListCommands');end=source.index('};',start)
 for m in re.finditer(r'PH_STRINGREF_INIT\((L"(?:[^"\\]|\\.)*")\)',source[start:end]):
  text=json.loads(m[1][1:]);rows.append(['SystemInformer/memlists.c',source.count('\n',0,start+m.start())+1,'memory progress',text,values.get(text,''),'display-adapted' if values.get(text) else 'review-required','Worker translates only WorkingMessage counted refs before the locked accumulator; fake callbacks execute the same loop without system memory operations.'])
 source=(ROOT/'SystemInformer/include/alpcstatep.h').read_text()
 for m in re.finditer(r'\{ L"([^"]+)",',source):
  text=m[1];target=contexts.get('alpc-state',{}).get(text);rows.append(['SystemInformer/include/alpcstatep.h',source.count('\n',0,m.start())+1,'ALPC captured flag',text,target or '', 'display-adapted' if target else 'review-required','Private descriptor copy localizes only friendly state text; original descriptor/mask, hex value and captured partner/port data remain unchanged.'])
 source=(ROOT/'SystemInformer/include/uipresentation.h').read_text(encoding='utf-8-sig')
 rows.extend(alpc_type_rows(source,contexts.get('alpc-state',{})))
 return rows,digest

def main():
 p=argparse.ArgumentParser();p.add_argument('--check',action='store_true');a=p.parse_args();rows,digest=collect();out=io.StringIO(newline='');w=csv.writer(out,lineterminator='\n');w.writerow(['file','line','producer','english','display','status','evidence']);w.writerows(rows)
 outputs={'localization/reviewed-presentation-inventory.csv':out.getvalue().encode('utf-8'),'localization/reviewed-presentation-dependencies.json':(json.dumps(digest,indent=2)+'\n').encode('utf-8')}
 for file,data in outputs.items():
  path=ROOT/file
  if a.check:
   if not path.exists() or path.read_bytes()!=data:raise SystemExit('Stale '+file)
  else:path.write_bytes(data)
 print('Reviewed presentation chains:',len(rows),'rows;',sum(r[5]=='review-required' for r in rows),'require source review')
if __name__=='__main__':main()
