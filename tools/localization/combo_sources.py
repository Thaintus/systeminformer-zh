"""Inventory combo captions separately from values that are read back as identity.

Pending is deliberate: translating an item without its readers can change a
scan method, logon type or service configuration. This never rewrites source.
"""
import argparse
import collections
import hashlib
import json

from csv_inventory import write_inventory
from localize import ROOT,display_translation,resolved_catalog
from source_calls import calls
from ui_strings import source_files,ui_literals


def observations():
    values=resolved_catalog()
    apis={'ComboBox_AddString','ComboBox_InsertString','PhAddComboBoxStrings','PhAddComboBoxStringRefs',
          'PhAddComboBoxStringForDisplay','PhAddComboBoxStringsForDisplay','PhAddComboBoxStringRefsForDisplay'}
    for path in source_files():
        source=path.read_text(encoding='utf-8-sig')
        relative=path.relative_to(ROOT).as_posix()
        for api,location,args in calls(source,apis):
            index=2 if api=='ComboBox_InsertString' else 1
            if len(args)<=index or any('_In_' in a[2] for a in args):
                continue
            a,b,expr=args[index]
            literals=list(ui_literals(expr,a))
            state='caption-and-reader-review-pending'
            reason='Trace fixed item names and every selection/readback path; a translated caption must not become an operation identifier.'
            if literals and all(marked and display_translation(text,kind,values) for kind,_,_,text,marked in literals):
                state='localized-caption'
                reason='Explicit display lookup; original numeric/item-data selection semantics must still be reviewed at each caller before closing the shared painter.'
            if api in {'PhAddComboBoxStringForDisplay','PhAddComboBoxStringsForDisplay','PhAddComboBoxStringRefsForDisplay'}:
                state='localized-original-identity'
                reason='Static/literal English identities outlive this control. ForDisplay helpers store the original pointer in item data and copy only the translated caption; migrated initialization/readers use PhSelectComboBoxOriginalString/PhGetComboBoxOriginalString. Numeric readers keep their original enum/index. Public service/trigger/logon parsers and wire values remain English/original. All fixed labels are traced in combo-label-inventory.csv; native duplicate/sort/editable tests are prepared, not run.'
            if relative in {'SystemInformer/options.c','tools/peview/options.c'} and expr in {'L"English"','L"\\x7b80\\x4f53\\x4e2d\\x6587"'}:
                state='language-autonym-preserved'
                reason='Languages display their own names. Both dialogs map selection indices to the corresponding language constants before saving.'
            elif (relative=='SystemInformer/graphstyledlg.c' and api=='ComboBox_AddString' and
                    args[0][2]=='fillHandle' and expr=='PhLocalizeString(PhpGseFillNames[i])'):
                state='localized-numeric-selection'
                reason='The unsorted fill list displays localized PhpGseFillNames. Selection and initialization map the index through PhpGseFillOrder, independently of the caption.'
            elif relative=='SystemInformer/options.c' and api=='ComboBox_AddString' and (
                    (expr=='PhLocalizeString(metricLabels[i])' and args[0][2] in {
                        'GetDlgItem(hwndDlg, IDC_FLOATING_PRIMARY)',
                        'GetDlgItem(hwndDlg, IDC_FLOATING_SECONDARY)',
                        'GetDlgItem(hwndDlg, IDC_FLOATING_RING)'}) or
                    (expr=='PhLocalizeString(sectionLabels[i])' and args[0][2]=='GetDlgItem(hwndDlg, IDC_FLOATING_CLICK_SECTION)')):
                state='localized-numeric-selection'
                reason='Floating monitor uses fixed metric/section arrays and unsorted dropdown lists. Localized captions are copied by ComboBox_AddString; initialization and saving use validated numeric indices, never caption text. Primary excludes hidden; secondary adds hidden at index 5; ring is CPU/memory and click section is CPU/physical memory/I/O. The reviewed metric enum header is a dependency.'
            elif expr=='PhSizeUnitNames[i]':
                state='technical-unit-preserved'
                reason='Standard byte-unit names; numeric selection index is saved. Do not translate technical unit symbols.'
            elif (relative=='plugins/AgentTools/options.c' and api=='ComboBox_AddString' and
                    args[0][2]=='configTarget' and expr=='AtClientConfigs[i].Name'):
                state='product-name-preserved'
                reason='AtClientConfigs contains external product names. A bounds-checked selection index chooses the configuration from the same table.'
            elif relative=='SystemInformer/chdlg.c' and expr=='context->Choices[i]':
                state='reviewed-choice-values'
                reason='choice-source-inventory.csv traces editable input/history/passwords and exact LSA privilege/desktop names. Values are read back unchanged; they are not generic UI captions.'
            elif relative=='SystemInformer/findobj.c' and expr=='PhGetString(objectTypeList->Items[i])':
                state='raw-object-type-identifier'
                reason='NtQueryObject object type names are matched against actual handle types. The separate Everything sentinel uses the display/original adapter; zero-data external rows fall back to their unchanged text.'
            elif relative in {'SystemInformer/runas.c','SystemInformer/runaspkg.c'} and (expr.startswith('PhGetStringRefZ(') or 'PhGetSidFullName(' in expr):
                state='raw-command-or-account'
                reason='Actual command history or Windows account name is read back to launch/authenticate. Preserve it exactly.'
            elif relative in {'plugins/ExtendedTools/firmware_editor.c','plugins/ExtendedTools/tpm_editor.c'} and expr=='bytesPerRowStrings':
                state='numeric-choice-preserved'
                reason='Fixed 8/16/32/64 byte counts selected by index; firmware/TPM data and byte layout stay raw.'
            elif relative=='SystemInformer/chdlg.c' and expr=='unescaped->Buffer':
                state='raw-history-preserved'
                reason='Escaped user history is unescaped for editing and written back to the same user setting; the choice-source inventory tracks its callers. Preserve the actual value.'
            elif relative=='SystemInformer/runas.c' and expr=='menuString->Buffer':
                state='raw-session-data'
                reason='Menu string is numeric SessionId plus the actual WinStationName. Its separate item data owns a PH_RUNAS_SESSION_ITEM; launch reads SessionId from that structure. Do not overwrite its item data or translate external names.'
            elif relative=='SystemInformer/runas.c' and expr=='PhGetString(callback.DesktopList->Items[i])':
                state='raw-desktop-identifier'
                reason='EnumDesktops supplies actual desktop names used by process creation. Preserve exact spelling and original readback.'
            elif relative=='SystemInformer/sessshad.c' and expr=='VirtualKeyPairs[i].Key':
                state='technical-key-token'
                reason='VirtualKeyPairs consists of 0-9/A-Z and brace tokens such as {enter}/{F2}. They are parsed back to VK_* values; these key tokens remain original.'
            elif relative=='SystemInformer/memedit.c' and expr=='bytesPerRowStrings':
                state='localized-numeric-selection'
                reason='The local array formats seven labels with localized %u bytes per row. CBN_SELCHANGE stores 1 << (2 + index), never the caption; the temporary PH_STRING labels are copied by the combo control.'
            elif relative=='plugins/AgentTools/consent.c' and expr in {'PhLocalizeString(items[0])','PhLocalizeString(items[1])','PhLocalizeString(items[2])'}:
                state='localized-policy-item-data'
                reason='AtpCreateSessionPolicyControls localizes the three reviewed policy strings and stores AtSessionAsk/Allow/Delegate item data. AtpCompleteConnectionRequest reads that numeric policy; no caption parsing.'
            elif relative=='plugins/ExtendedServices/trigger.c' and expr=='entries[i].PublisherName->Buffer':
                state='raw-publisher-name'
                reason='ETW publisher names come from the registry and are copied before their temporary references are freed. No raw-pointer adapter is applied. PhGetComboBoxOriginalString falls back to their untouched text and resolves the actual publisher GUID.'
            elif relative=='plugins/ExtendedTools/objmgr.c' and expr in {'savedChoice->Buffer','PhGetString(newTarget)'}:
                state='raw-object-path-history'
                reason='Actual object-manager path/history is written back and opened as an NT object target; translation would change the requested object.'
            elif relative=='plugins/ExtendedTools/wbcl.c' and expr=='EtWbclAlgorithmToString(algorithmId)':
                state='technical-algorithm-name'
                reason='Only supported replay hash algorithms reach this list (EtWbclReplayAlgorithm filter); labels are SHA1/SHA256/SHA384/SHA512/SM3_256. The actual algorithmId is stored/read as item data; hashes and TPM wire data stay unchanged.'
            yield [relative,source.count('\n',0,location)+1,api,state,expr,reason]


def collect():
    reviews=json.loads((ROOT/'localization/combo-reader-reviews.json').read_text(encoding='utf-8'))
    sources={}
    for row in observations():
        relative,_,api,_,expr,_=row
        review=reviews.get(relative,{})
        if relative not in sources:
            source=(ROOT/relative).read_text(encoding='utf-8-sig')
            sources[relative]=hashlib.sha256(source.encode('utf-8')).hexdigest()
        valid=sources[relative]==review.get('sha256')
        for dependency,digest in review.get('dependencies',{}).items():
            source=(ROOT/dependency).read_text(encoding='utf-8-sig')
            if hashlib.sha256(source.encode('utf-8')).hexdigest()!=digest:valid=False
        if not valid or [api,expr] not in review.get('producers',[]):
            row[3]='caption-and-reader-review-pending'
            row[5]='New or changed producer/reader/dependency. Recheck original identity, static storage lifetime, initialization, editable/sorted behavior and saving; a pre-existing dictionary translation is insufficient.'
        yield row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    rows = list(collect())
    write_inventory(
        ROOT / 'localization/combo-source-inventory.csv',
        ['file', 'line', 'api', 'source_review', 'value_expression', 'source_evidence'],
        rows, args.check,
    )
    print('Combo caption/value sources:', dict(collections.Counter((r[3] for r in rows))))


if __name__=='__main__':
    main()
