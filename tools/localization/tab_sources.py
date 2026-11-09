"""Trace the custom tab's concrete inputs and compatibility forwarding paths."""
import argparse
import collections
import csv
import io
import re

from localize import ROOT,resolved_catalog
from source_calls import calls
from ui_strings import source_files,ui_literals


def collect():
    values=resolved_catalog()
    apis={'PhTabNew_InsertItem','PhTabNewInsertItem','PhAddTabControlTab','PhTabNew_SetItemText',
          'PhTabNew_AddPage','PhMwpCreateInternalPage','PhPropSheetNewBuilderAddPage'}
    for path in source_files():
        source=path.read_text(encoding='utf-8-sig')
        relative=path.relative_to(ROOT).as_posix()
        for api,location,args in calls(source,apis):
            index=0 if api=='PhMwpCreateInternalPage' else 1 if api=='PhPropSheetNewBuilderAddPage' else 2
            if len(args)<=index or any('_In_' in a[2] or '_Inout_' in a[2] for a in args):
                continue
            a,b,expr=args[index]
            state='tab-producer-pending'
            evidence='Review the source of the caption before accepting it.'
            literals=list(ui_literals(expr,a))
            if literals and all(values.get(text) for _,_,_,text,_ in literals):
                if api=='PhMwpCreateInternalPage':
                    state='localized-caption-original-identity'
                    evidence='English internal name is retained for PhMwpFindPage and restore state; PhMwpCreatePage localizes only item.Text.'
                elif all(marked for _,_,_,_,marked in literals):
                    state='localized-caption'
                    evidence='Cache overview/table labels use lookup; numeric page enums retain their original values.'
            if (relative,api,expr) in {
                ('SystemInformer/mainwnd.c','PhTabNew_InsertItem','&item'),
                ('phlib/controls/propwnd.c','PhTabNew_InsertItem','&item')}:
                state='localized-display-boundary'
                evidence='item.Text uses lookup on the host/plugin display name. Original page.Name/Id and callback data are retained; propwnd names come from bilingual process-page resources or the WindowExplorer builder.'
            elif relative=='phlib/tabnew.c' and api=='PhTabNewInsertItem' and expr in {'&item','&ins','(PPH_TABNEW_INSERTITEM)LParam'}:
                state='compatibility-forwarder'
                evidence='Internal add-page and Win32/PHTNM transports copy the caller caption without changing identity. There is no built-in caller of the add-page/set-text helper; external text intentionally passes through.'
            elif relative=='plugins/WindowExplorer/prpsh.c' and api=='PhPropSheetNewBuilderAddPage' and expr=='&descriptor':
                state='localized-display-boundary'
                evidence='Descriptor Id is separate from Name. The fixed callers are listed below; propwnd looks up Name only when adding the display item.'
            yield [relative,source.count('\n',0,location)+1,api,state,expr,evidence]
        if relative=='plugins/WindowExplorer/wndprp.c':
            for api,location,args in calls(source,{'PvCreatePropPageContext'}):
                a,b,expr=args[1]
                literals=list(ui_literals(expr,a))
                state='localized-caption-original-identity' if literals and all(values.get(text) for _,_,_,text,_ in literals) else 'tab-producer-pending'
                yield [relative,source.count('\n',0,location)+1,api,state,expr,'Name is looked up at propwnd display boundary; Id, resource ID and dialog procedure stay unchanged.']
        if relative in {'plugins/ExtendedTools/disktab.c','plugins/ExtendedTools/fwtab.c','plugins/HardwareDevices/devicetree.c'}:
            for match in re.finditer(r'(\w+PageText)\s*=\s*PH_STRINGREF_INIT\(L("(?:[^"\\]|\\.)*")\)',source):
                import json
                text=json.loads(match[2])
                state='localized-caption-original-identity' if values.get(text) else 'tab-producer-pending'
                yield [relative,source.count('\n',0,match.start())+1,'main-plugin-page',state,text,'Plugin page.Name stays English; host display boundary localizes tab text; original name matching and page callbacks remain intact.']


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    rows=list(collect())
    output=io.StringIO(newline='')
    writer=csv.writer(output,lineterminator='\n')
    writer.writerow(['file','line','api','source_review','caption_expression','source_evidence'])
    writer.writerows(rows)
    data=output.getvalue().encode('utf-8')
    path=ROOT/'localization/tab-source-inventory.csv'
    if args.check:
        if not path.exists() or path.read_bytes()!=data:
            raise SystemExit('Stale tab-source-inventory.csv')
    else:
        path.write_bytes(data)
    print('Custom tab sources:',dict(collections.Counter(r[3] for r in rows)))
    for row in rows:
        if row[3]=='tab-producer-pending':
            print(row)


if __name__=='__main__':
    main()
