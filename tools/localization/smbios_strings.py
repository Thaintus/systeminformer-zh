"""Track SMBIOS display-table entries without changing constant initializers."""
import argparse
import collections
import csv
import io
import re

from localize import ROOT, preserved, resolved_catalog
from ui_strings import SMBIOS_TABLE_ARGUMENTS, arguments

# Raw interface/model/protocol designators from the reviewed tables. English
# descriptive states and capabilities are translated separately, not swept into
# this list just because they also originate in an enum.
DESIGNATORS = {
    'NEC PC-98', 'PCI PME', 'Compact PCI', 'Advanced TCA', 'ARM64 SOC',
    'Centronics', 'RJ-11', 'RJ-54', 'Mini-DIN', 'Micro-DIN', 'PS/2', 'HP-HIL',
    'SSA SCSI', 'FireWire', 'SCSI II', 'MFDP (Display port)', 'Thunderbolt',
    '8251 FIFO', 'NuBus', 'OCP NIC 3.0 (SFF)', 'OCP NIC 3.0 (LFF)',
    'CXL flexbus 1.0', 'Card-16', 'CardBus', 'Flexbus CLX 1', 'Flexbus CLX 2',
    'Flexbus CLX 4', 'Intel Optane', 'Rambus', 'SyncLink', 'Bluetooth',
    'eMMC', 'NVMe', 'Refresh over IP',
    'PC-98', 'PC-98 hireso', 'PC-H98', 'PC-98 note', 'PC-98 full', 'PC-98-Hireso',
    'PC-98/C20', 'PC-98/C24', 'PC-98/E', 'PC-98/Local bus', 'PC-98/Card',
}


def technical_designator(value):
    if value in DESIGNATORS or preserved(value):
        return True
    if value in {'OTHER', 'UNKNOWN', 'NONE', 'SUPPORTED', 'UNSUPPORTED', 'ENABLED', 'DISABLED', 'READ', 'WRITE'}:
        return False
    return bool(
        re.fullmatch(r'(?=.*[A-Z])[A-Z0-9.+/-]+', value) or
        re.fullmatch(r'\d+(?:\.\d+)?\s*(?:ns|V)', value) or
        re.fullmatch(r'(?:16|32)-bit', value) or
        re.fullmatch(r'(?:x86|x64|IA-64|ARM (?:32|64)|RISC-V (?:32|64|128)|LoongArch (?:32|64))', value) or
        re.fullmatch(r'AGP [248]X', value) or
        re.fullmatch(r'M\.2 socket (?:1-DP \(A\)|1-SD \(E\)|2 \(B\)|3 \(M\))', value) or
        re.fullmatch(r'MXM (?:type (?:I|II|III(?: \((?:standard|HE)\))?|IV)|3\.0 type [AB])', value) or
        re.fullmatch(r'PCI express(?: gen [2-6])?(?: x(?:1|2|4|8|16))?', value) or
        re.fullmatch(r'PCI express gen [2-5] SFF-8639 \(U\.2\)', value) or
        re.fullmatch(r'EDSFF E[13]\.S, E[13]\.L', value))


def collect():
    relative = 'plugins/ExtendedTools/smbios.c'
    source = (ROOT / relative).read_text(encoding='utf-8-sig')
    translations = resolved_catalog()
    for api, _, a, _, value, _ in arguments(source, SMBIOS_TABLE_ARGUMENTS, False):
        target = translations.get(value, '')
        state = ('connected-display-entry' if target and target != value else
                 'technical-preserved' if target == value or technical_designator(value) else
                 'needs-table-context-review')
        yield [relative, source.count('\n', 0, a) + 1, api, state, value, target,
               'EtAddSMBIOSEnum lookup' if api == 'SIP' else 'EtAddSMBIOSFlags copied ShortName lookup']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    rows = list(collect())
    output = io.StringIO(newline='')
    writer = csv.writer(output, lineterminator='\n')
    writer.writerow(['file', 'line', 'table_macro', 'status', 'english', 'zh-CN', 'consumer'])
    writer.writerows(rows)
    data = output.getvalue().encode('utf-8')
    path = ROOT / 'localization/smbios-inventory.csv'
    if args.check:
        if not path.exists() or path.read_bytes() != data:
            raise SystemExit('Stale smbios-inventory.csv')
    else:
        path.write_bytes(data)
    print('SMBIOS display tables:', dict(collections.Counter(row[3] for row in rows)))


if __name__ == '__main__':
    main()
