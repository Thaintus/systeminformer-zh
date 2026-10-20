"""Trace first-party list-view group headings for the shared header painters."""
import argparse
import collections
import csv
import io

from localize import ROOT,preserved,resolved_catalog
from source_calls import calls
from ui_strings import source_files,ui_literals


def collect():
    values=resolved_catalog()
    apis={'PhAddListViewGroup','PhAddIListViewGroup','PhListView_AddGroup'}
    for path in source_files():
        source=path.read_text(encoding='utf-8-sig')
        relative=path.relative_to(ROOT).as_posix()
        for api,location,args in calls(source,apis):
            if len(args)<3 or '_In_' in args[2][2]:
                continue
            a,b,expr=args[2]
            literals=list(ui_literals(expr,a))
            state='heading-producer-pending'
            evidence='Trace the actual header source before accepting it.'
            if literals:
                if all(marked and values.get(text) for _,_,_,text,marked in literals):
                    state='localized-heading'
                    evidence='Own UI heading/format uses the catalog; IDs and order stay numeric.'
                elif all(preserved(text) or text in {'WMI','LUIDs','MUI','MainNameTypes','MainTypeIDs','TypeNames','TypeIDs',
                        'NETNATIVEBUILDINFO','FixedFileInfo','StringFileInfo','VarFileInfo','AppxManifest',
                        'SSE (XMM)','AVX (YMM)','AVX-512','NEON (V)','#%lu %s'} for _,_,_,text,_ in literals):
                    state='technical-heading'
                    evidence='Reviewed register/architecture, PE resource/metadata field, signature or numeric/debug-type heading; keep its technical spelling.'
            if relative=='phlib/guisuplistview.cpp' and expr=='Text':
                state='heading-forwarder'
                evidence='Win32/IListView/context wrappers assign Text to a local LVGROUP; concrete input callers are tracked separately.'
            elif relative=='plugins/ExtendedTools/acpitable.c' and expr=='PhLocalizeString(Name)':
                from acpi_strings import entries as acpi_entries,TECHNICAL
                if all(values.get(text) or preserved(text) or text in TECHNICAL for _,_,text in acpi_entries()):
                    state='reviewed-acpi-heading'
                    evidence='acpi-inventory.csv traces fixed table descriptions and the display-only address-space/MADT getters. Dynamic group prefixes use lookup; actual table signatures, OEM strings, IDs, raw bytes and numeric values remain unchanged.'
            elif relative=='plugins/ExtendedTools/smbios.c' and expr=='Name':
                state='reviewed-smbios-heading'
                evidence='ET_SMBIOS_GROUP/EtAddSMBIOSGroup fixed names and formats are reviewed in smbios-inventory.csv; source data/IDs remain raw.'
            elif relative=='plugins/ExtendedTools/firmware_cert.c' and expr=='PhGetString(groupText)':
                state='localized-heading'
                evidence='groupText uses localized entry-count/not-present formats with the original firmware variable name.'
            elif relative in {'plugins/ExtendedTools/gpudetails.c','plugins/ExtendedTools/npudetails.c'}:
                state='raw-device-description'
                evidence='Header is the driver-supplied adapter Description; do not translate device data.'
            elif relative=='plugins/HardwareDevices/deviceprops.c':
                state='raw-device-description'
                evidence='Header is PhDevicePropertyName from the actual device interface, not an application label.'
            elif relative=='tools/peview/start.c' and expr.startswith('PvGetRecentFileGroupName('):
                state='localized-heading'
                evidence='Six recent-file group labels use lookup; enum group IDs and time bucketing stay unchanged.'
            yield [relative,source.count('\n',0,location)+1,api,state,expr,evidence]


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    rows=list(collect())
    output=io.StringIO(newline='')
    writer=csv.writer(output,lineterminator='\n')
    writer.writerow(['file','line','api','source_review','heading_expression','source_evidence'])
    writer.writerows(rows)
    data=output.getvalue().encode('utf-8')
    path=ROOT/'localization/group-source-inventory.csv'
    if args.check:
        if not path.exists() or path.read_bytes()!=data:
            raise SystemExit('Stale group-source-inventory.csv')
    else:
        path.write_bytes(data)
    print('Group headings:',dict(collections.Counter(r[3] for r in rows)))
    for row in rows:
        if row[3]=='heading-producer-pending':
            print(row)


if __name__=='__main__':
    main()
