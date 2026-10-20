"""Expose literal and variable TreeNew column producers for manual dataflow review."""
import argparse
import collections
import csv
import io

from localize import ROOT
from ui_strings import TOKEN, source_files, ui_literals
from display_values import technical_display

APIS = {'PhAddTreeNewColumn': 3, 'PhAddTreeNewColumnEx': 3, 'PhAddTreeNewColumnEx2': 3,
        'PhAddListViewColumn': 6, 'PhAddListViewColumnDpi': 7,
        'PhListView_AddColumn': 6, 'PhAddIListViewColumn': 6,
        'PhAddIListViewColumnDpi': 7,
        'TreeNew_AddColumn': 1, 'TreeNew_SetColumn': 2}


def collect():
    for path in source_files():
        source = path.read_text(encoding='utf-8-sig')
        tokens = [t for t in TOKEN.finditer(source) if not t.group().isspace()
                  and not t.group().startswith(('//', '/*'))]
        for i, token in enumerate(tokens[:-1]):
            api = token.group()
            if api not in APIS or tokens[i+1].group() != '(':
                continue
            start, depth, index = i+2, 0, 0
            call_args=[]
            for j in range(start, len(tokens)):
                value = tokens[j].group()
                if value in {',', ')'} and depth == 0:
                    call_args.append(source[tokens[start].start():tokens[j-1].end()] if j > start else '')
                    if index == APIS[api] and j > start:
                        a,b = tokens[start].start(),tokens[j-1].end()
                        expression = source[a:b]
                        if '_In_' in expression or 'PCWSTR' in expression or 'PPH_TREENEW_COLUMN' in expression:
                            break
                        literals = list(ui_literals(expression,a))
                        relative=path.relative_to(ROOT).as_posix()
                        state = ('literal-lookup' if literals and all(r[-1] for r in literals) else
                                 'literal-preserved-or-review' if literals else 'variable-producer-pending')
                        evidence='Literal lookup; the inline wrapper forwards Text without altering column identity.'
                        if literals and not all(r[-1] for r in literals):
                            technical={'PID','TID','CPU','ASLR','CF Guard','CET','DEP','SID','Id','MVID','TTL',
                                       '#','RVA','DLL','SSDEEP','TLSH','SubjectPublicKeyInfo (SHA-256)'}
                            technical |= {'RID','Guid','SDDL','PCR','VA','%lu'}
                            if all(r[3] in technical or technical_display(relative,r[3]) for r in literals):
                                state='technical-caption-preserved'
                                evidence='Reviewed identifier, security/CPU abbreviation, hash name or row-number glyph.'
                        if api=='TreeNew_SetColumn' and set(call_args[1].replace(' ','').split('|')) <= {
                                'TN_COLUMN_FLAG_VISIBLE','TN_COLUMN_WIDTH'}:
                            state='layout-only'
                            evidence='Mask changes visibility/width only; it cannot replace caption Text.'
                        elif api=='TreeNew_AddColumn' and relative=='SystemInformer/colmgr.c':
                            state='forwarded-display-copy'
                            evidence='PhPluginAddTreeNewColumn localizes a descriptor copy before PhCmCreateColumn; 74 built-in producers separately inventoried; external misses retain original labels.'
                        elif api=='TreeNew_AddColumn' and relative=='tools/peview/colmgr.c':
                            state='unused-forwarder-reviewed'
                            evidence='PE column manager forwards Column.Text; no current call to its PhCmCreateColumn in first-party sources.'
                        elif relative=='plugins/HardwareDevices/devicetree.c' and expression=='PhLocalizeString(entry->ColumnName)':
                            state='table-lookup'
                            evidence='224 fixed property captions separately inventoried; PropertyClass IDs, widths and order remain raw.'
                        elif relative=='phlib/guisuplistview.cpp' and expression=='Text':
                            state='forwarded-caption-api'
                            evidence='Window/IListView/DPI convenience wrappers forward their Text parameter; concrete caller captions are listed separately; widths, subitem indices and order stay numeric.'
                        elif relative=='tools/peview/clrprptables.c' and expression=='columnName':
                            state='metadata-identifier-caption'
                            evidence='PhClrTableColumnNames supplies ECMA CLR metadata schema field identifiers; preserve their spelling while localizing surrounding UI descriptions.'
                        yield [relative,source.count('\n',0,a)+1,api,state,expression,evidence]
                        break
                    start,index=j+1,index+1
                    if value == ')':
                        break
                elif value in {'(', '[', '{'}:
                    depth += 1
                elif value in {')', ']', '}'}:
                    depth -= 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    rows=list(collect())
    output=io.StringIO(newline='')
    writer=csv.writer(output,lineterminator='\n')
    writer.writerow(['file','line','api','source_review','text_or_descriptor','source_evidence'])
    writer.writerows(rows)
    data=output.getvalue().encode('utf-8')
    path=ROOT/'localization/column-source-inventory.csv'
    if args.check:
        if not path.exists() or path.read_bytes()!=data:
            raise SystemExit('Stale column-source-inventory.csv')
    else:
        path.write_bytes(data)
    print('Column producer expressions:',dict(collections.Counter(r[3] for r in rows)))
    for row in rows:
        if row[3]=='variable-producer-pending':
            print(row)


if __name__=='__main__':
    main()
