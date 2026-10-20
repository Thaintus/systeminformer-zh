"""Trace choice-dialog value producers separately from translated prompts."""
import argparse
import collections
import csv
import io

from localize import ROOT
from ui_strings import TOKEN, source_files


def collect():
    for path in source_files():
        source=path.read_text(encoding='utf-8-sig')
        tokens=[t for t in TOKEN.finditer(source) if not t.group().isspace() and not t.group().startswith(('//','/*'))]
        for i,t in enumerate(tokens[:-1]):
            if t.group() not in {'PhChoiceDialog','PhaChoiceDialog'} or tokens[i+1].group()!='(':
                continue
            start,depth=i+2,0
            args=[]
            for j in range(start,len(tokens)):
                value=tokens[j].group()
                if value in {',',')'} and depth==0:
                    args.append(source[tokens[start].start():tokens[j-1].end()] if j>start else '')
                    start=j+1
                    if value==')':
                        break
                elif value in {'(','[','{'}:
                    depth+=1
                elif value in {')',']','}'}:
                    depth-=1
            if len(args)<7 or '_In_' in args[6]:
                continue
            relative=path.relative_to(ROOT).as_posix()
            flags,choices=args[6],args[3]
            if 'PH_CHOICE_DIALOG_USER_CHOICE' in flags:
                state='raw-editable-values'
                evidence='Editable values and history are returned/saved as user data; retain their exact spelling. Title/message/option have separate UI sinks.'
            elif 'PH_CHOICE_DIALOG_PASSWORD' in flags:
                state='raw-password-values'
                evidence='Password/input value must never be translated; prompt labels are separate.'
            elif relative=='plugins/ExtendedServices/other.c' and 'PH_CHOICE_DIALOG_CHOICE' in flags:
                state='raw-privilege-identifiers'
                evidence='PhEnumeratePrivileges callback supplies LSA privilege names; selected text is compared and used in the required-privilege configuration, so identifiers remain raw.'
            elif relative=='plugins/WindowExplorer/main.c' and 'PH_CHOICE_DIALOG_CHOICE' in flags:
                state='raw-desktop-names'
                evidence='EnumDesktops callback supplies actual desktop names; selected text identifies the desktop to enumerate. Do not translate names.'
            else:
                state='choice-producer-pending'
                evidence='Inspect the exact value producer and readback semantics before localizing it.'
            yield [relative,source.count('\n',0,t.start())+1,t.group(),state,flags,choices,evidence]


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    rows=list(collect())
    output=io.StringIO(newline='')
    writer=csv.writer(output,lineterminator='\n')
    writer.writerow(['file','line','api','source_review','flags','choices','source_evidence'])
    writer.writerows(rows)
    data=output.getvalue().encode('utf-8')
    path=ROOT/'localization/choice-source-inventory.csv'
    if args.check:
        if not path.exists() or path.read_bytes()!=data:
            raise SystemExit('Stale choice-source-inventory.csv')
    else:
        path.write_bytes(data)
    print('Choice value producers:',dict(collections.Counter(r[3] for r in rows)))
    for row in rows:
        if row[3]=='choice-producer-pending':
            print(row)


if __name__=='__main__':
    main()
