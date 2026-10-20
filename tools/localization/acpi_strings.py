"""Inventory ACPI UI labels without translating firmware values or signatures."""
import argparse
import collections
import csv
import io
import json
import re

from localize import ROOT,preserved,resolved_catalog
from ui_strings import arguments

LABELS={'ET_ACPI_GROUP':{0},'ET_ACPI_ITEM':{0},'ET_ACPI_UINT32':{0},'ET_ACPI_UINT32IX':{0},
        'ET_ACPI_UINT64IX':{0},'ET_ACPI_BOOLEAN':{0},'ET_ACPI_SIG':{0},'ET_ACPI_ANSI':{0},'ET_ACPI_GAS':{0},
        'EtAddAcpiItem':{2},'EtAddAcpiGroup':{1},'EtAddAcpiBoolean':{2},
        'EtAddAcpiAnsiString':{2},'EtAddAcpiUInt32':{2},'EtAddAcpiUInt32IX':{2},
        'EtAddAcpiUInt64IX':{2},'EtAddAcpiSignature':{2},'EtAcpiGenericAddress':{2}}
TECHNICAL={'SMBus','PCC','I/O APIC','APIC ID','I/O APIC ID','OEM ID','UID','x2APIC ID'}


def entries():
    path=ROOT/'plugins/ExtendedTools/acpitable.c'
    source=path.read_text(encoding='utf-8-sig')
    for api,_,a,_,value,_ in arguments(source,LABELS,False):
        yield source.count('\n',0,a)+1,api,value
    for name in ('EtAcpiAddressSpaceString','EtAcpiMadtEntryTypeString'):
        start=source.index('PCWSTR '+name+'(');end=source.index('\n}',start)
        for match in re.finditer(r'return (?:PhLocalizeString\()?L("(?:[^"\\]|\\.)*")',source[start:end]):
            yield source.count('\n',0,start+match.start())+1,name,json.loads(match[1])


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    values=resolved_catalog()
    rows=[]
    for line,api,text in entries():
        target=values.get(text,'')
        state='translated-label' if target and target!=text else 'technical-label' if preserved(text) or text in TECHNICAL else 'label-review-pending'
        rows.append(['plugins/ExtendedTools/acpitable.c',line,api,state,text,target])
    output=io.StringIO(newline='')
    writer=csv.writer(output,lineterminator='\n')
    writer.writerow(['file','line','producer','status','english','zh-CN'])
    writer.writerows(rows)
    data=output.getvalue().encode('utf-8');path=ROOT/'localization/acpi-inventory.csv'
    if args.check:
        if not path.exists() or path.read_bytes()!=data:
            raise SystemExit('Stale acpi-inventory.csv')
    else:
        path.write_bytes(data)
    print('ACPI labels:',dict(collections.Counter(r[3] for r in rows)))
    print('Pending:',sorted({r[4] for r in rows if r[3]=='label-review-pending'}))


if __name__=='__main__':
    main()
