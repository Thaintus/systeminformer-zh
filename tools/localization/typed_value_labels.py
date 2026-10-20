"""Friendly enum labels translated only by explicit TreeNew display adapters."""
import argparse
import collections
import csv
import io
import json
import re

from localize import ROOT,context_catalog
from ui_strings import TOKEN
from callback_text_sources import braced
from source_calls import calls

TABLES={
 'SystemInformer/appsup.c':['ProcessPriorityClassTypePairs'],
 'SystemInformer/memprv.c':['SigningLevelString','MemoryPriorityString'],
 'SystemInformer/modprv.c':['PhModuleTypePairs','PhModuleLoadReasonTypePairs'],
 'SystemInformer/tokprp.c':['PhElevationTypePairs'],
 'phlib/data.c':['PhIoPriorityHintNames','PhPagePriorityNames','PhKThreadStateNames'],
 'phlib/svcsup.c':['PhpServiceStatePairs','PhpServiceTypePairs','PhpServiceStartTypePairs','PhpServiceErrorControlPairs'],
 'phlib/nativetoken.c':['integrityLevelStringTable'],
 'plugins/ExtendedTools/waitchain.c':['WaitChainObjectTypePairs','WaitChainObjectStatusPairs'],
 'plugins/ExtendedTools/fwtab.c':['FwEventTypePairs','FwEventDirectionPairs','FwEventDirectionLoopbackPairs'],
 'plugins/ExtendedTools/fwmon.c':['FwAddressScopePairs'],
}
FUNCTIONS={'SystemInformer/memprv.c':['PhGetMemoryTypeString','PhGetMemoryStateString'],
           'SystemInformer/thrdprv.c':['PhGetBasePrioritySymbolicString'],
           'phlib/verify.c':['PhVerifyResultToStringRef'],
           'SystemInformer/thrdstk.c':['PhpAnalyzeThreadStackItem'],
           'tools/peview/layout.c':['PvLayoutNameFlagsToString'],
           'plugins/ExtendedTools/fwmon.c':['EtFwLookupAddressClass']}
CALLS={'tools/peview/layout.c':{'PvAddChildLayoutNode':2},'tools/peview/pedirprp.c':{'PvpPeEnumerateImageDataDirectory':2}}
TECHNICAL={'DLL','WOW64 DLL','Authenticode','StoreApp','Microsoft','CodeGen','Windows','WinTcb','COM','SMB I/O','RFC1918','MEM_IMAGE','MEM_MAPPED','MEM_PRIVATE','FPO','.pdata','LastUsn','OwnerId','SecurityId','StorageReserveId','TLS','IAT','CLR'}


def entries():
    for relative,apis in CALLS.items():
        source=(ROOT/relative).read_text(encoding='utf-8-sig')
        for api,location,args in calls(source,set(apis)):
            if any('_In_' in a[2] for a in args):continue
            a,b,expr=args[apis[api]]
            for token in TOKEN.finditer(expr):
                if token.group().startswith('L"'):
                    yield relative,source.count('\n',0,a+token.start())+1,api,json.loads(token.group()[1:])
    for relative,names in TABLES.items():
        source=(ROOT/relative).read_text(encoding='utf-8-sig')
        for name in names:
            match=re.search(r'\b'+name+r'\s*\[[^\]]*\]\s*=\s*\{',source)
            if not match:raise ValueError('Missing typed value table '+name)
            body=braced(source,source.index('{',match.start()))
            for token in TOKEN.finditer(body):
                if token.group().startswith('L"'):
                    yield relative,source.count('\n',0,source.index('{',match.start())+token.start())+1,name,json.loads(token.group()[1:])
    for relative,names in FUNCTIONS.items():
        source=(ROOT/relative).read_text(encoding='utf-8-sig')
        for name in names:
            match=re.search(r'(?m)^(?:static\s+)?(?:\w+\s+)+'+name+r'\([^;{}]*\)\s*\{',source)
            if not match:raise ValueError('Missing typed value getter '+name)
            start=source.index('{',match.start());body=braced(source,start)
            for token in TOKEN.finditer(body):
                if token.group().startswith('L"'):
                    text=json.loads(token.group()[1:])
                    if text:yield relative,source.count('\n',0,start+token.start())+1,name,text


def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--check',action='store_true');args=parser.parse_args()
    values=context_catalog()['typed-value'];rows=[]
    for relative,line,producer,text in entries():
        target=values.get(text,'');state='technical-name-preserved' if text in TECHNICAL and target==text else 'technical-typo-corrected' if text=='APLC' and target=='ALPC' else 'translated-display-only' if target and target!=text else 'translation-pending'
        rows.append([relative,line,producer,state,text,target,'Raw SDK/provider table and numeric enum remain original; UI adapters translate only the borrowed display result.'])
    out=io.StringIO(newline='');writer=csv.writer(out,lineterminator='\n');writer.writerow(['file','line','producer','status','english','zh-CN','source_evidence']);writer.writerows(rows)
    path=ROOT/'localization/typed-value-label-inventory.csv';data=out.getvalue().encode('utf-8')
    if args.check:
        if not path.exists() or path.read_bytes()!=data:raise SystemExit('Stale typed-value-label-inventory.csv')
    else:path.write_bytes(data)
    print('Typed enum display labels:',dict(collections.Counter(r[3] for r in rows)))
    print('Missing:',sorted({r[4] for r in rows if r[3]=='translation-pending'}))


if __name__=='__main__':main()
