"""Fixed English identities with translated combo/trigger display labels."""
import argparse
import collections
import json
import re

from csv_inventory import write_inventory
from localize import ROOT,preserved,resolved_catalog
from source_calls import calls
from ui_strings import source_files,ui_literals

TABLES={
 'SystemInformer/graphstyledlg.c':['PhpGseFillNames'],
 'SystemInformer/options.c':['metricLabels','sectionLabels'],
 'phlib/svcsup.c':['PhServiceTypeStrings','PhServiceStartTypeStrings','PhServiceErrorControlStrings'],
 'plugins/ExtendedServices/other.c':['EspServiceSidTypeStrings','EspServiceLaunchProtectedStrings'],
 'plugins/ExtendedServices/recovery.c':['ServiceActionPairs'],
 'plugins/ExtendedServices/trigger.c':['TypeEntries','SubTypeEntries'],
 'plugins/ToolStatus/customizetb.c':['CustomizeTextOptionsStrings','CustomizeSearchDisplayStrings'],
 'plugins/ToolStatus/options.c':['GraphTypeStrings'],
 'plugins/NetworkTools/options.c':['OptionsGeoLiteEdition'],
 'plugins/ExtendedTools/options.c':['TemperatureUnitStrings'],
}


def entries():
    for relative,names in TABLES.items():
        source=(ROOT/relative).read_text(encoding='utf-8-sig')
        for name in names:
            block=re.search(r'\b'+name+r'\s*\[[^\]]*\]\s*=\s*\{(.*?)\};',source,re.S)
            if not block:raise ValueError('Missing static combo table '+name)
            # Comments are not labels (e.g. disabled Auto-hide option).
            from ui_strings import TOKEN
            for token in TOKEN.finditer(block[1]):
                if token.group().startswith('L"'):
                    yield relative,source.count('\n',0,block.start(1)+token.start())+1,name,json.loads(token.group()[1:])
    for path in source_files():
        source=path.read_text(encoding='utf-8-sig')
        for api,location,args in calls(source,{'PhAddComboBoxStringForDisplay'}):
            if len(args)<2 or '_In_' in args[1][2]:continue
            for _,_,_,text,_ in ui_literals(args[1][2],args[1][0]):
                yield path.relative_to(ROOT).as_posix(),source.count('\n',0,location)+1,api,text


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    values = resolved_catalog()
    rows = []
    for relative, line, table, text in entries():
        target = values.get(text, '')
        state = 'translated-display-identity-preserved' if target and target != text else 'technical-label' if preserved(text) else 'translation-pending'
        rows.append([relative, line, table, state, text, target])
    write_inventory(
        ROOT / 'localization/combo-label-inventory.csv',
        ['file', 'line', 'producer', 'status', 'english', 'zh-CN'],
        rows, args.check,
    )
    print('Static combo labels:', dict(collections.Counter((r[3] for r in rows))))
    print('Missing:', sorted({r[4] for r in rows if r[3] == 'translation-pending'}))


if __name__=='__main__':main()
