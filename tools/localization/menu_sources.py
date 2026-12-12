"""Trace menu captions and display registries independently of command identity."""
import argparse
import collections
import hashlib
import json

from csv_inventory import write_inventory
from localize import ROOT,preserved,resolved_catalog,display_translation
from source_calls import calls
from ui_strings import source_files,ui_literals
from display_values import technical_display

APIS={'PhCreateEMenuItem':2,'PhCreateEMenuItemCallback':2,'PhPluginCreateEMenuItem':3,
      'PhModifyEMenuItem':3,'AtpCreateRadioItem':1,'CreateScanMenuItem':1,'PhaAppendCtrlEnter':0,
      'ToolbarRegisterGraph':2,'RegisterToolbarGraph':2,'PhNfRegisterIcon':4,'RegisterTrayIcon':4}


def observations():
    values=resolved_catalog()
    for path in source_files():
        source=path.read_text(encoding='utf-8-sig');relative=path.relative_to(ROOT).as_posix()
        for api,location,args in calls(source,set(APIS)):
            index=APIS[api]
            if len(args)<=index or any('_In_' in a[2] or '_Inout_' in a[2] for a in args):continue
            a,b,expr=args[index];literals=list(ui_literals(expr,a))
            state='menu-producer-pending';reason='Trace the actual caption source and preserve its command/context identity.'
            if expr in {'NULL','0','L""'}:
                state='structural-no-caption';reason='Empty/structural menu object; its child items are inventoried separately.'
            elif literals:
                if all(marked and display_translation(text,kind,values) for kind,_,_,text,marked in literals):
                    state='localized-caption';reason='Fixed human caption or UI format uses lookup; numeric command ID/context remains unchanged. Mnemonic/shortcut text stays in its display field.'
                elif all(preserved(text) or technical_display(relative,text) or text in {'ANSI','Unicode','SM&BIOS','CPU','GPU','NPU','I/O','<section placeholder>','&Ping','&Whois','Ping','Whois','DPI','UTF-8','UTF-16'} for _,_,_,text,_ in literals):
                    state='technical-caption';reason='Reviewed encoding, hardware/metadata or glyph name; technical spelling is retained.'
            elif relative=='SystemInformer/actions.c':
                state='raw-system-description';reason='BCD boot application ObjectName or actual escaped user/session name. Command context contains the original boot object GUID or SessionId; external descriptions are preserved.'
            elif relative in {'SystemInformer/appsup.c','tools/peview/misc.c'} and expr=='menuItemText->Buffer':
                state='localized-column-copy-caption';reason='Owned caption combines localized Copy format with escaped runtime column text. Numeric column/item IDs select copied data; column producers are independently listed in column-source-inventory.csv. Existing native header retrieval/long text and clipboard paths still require GUI QA.'
            elif relative=='SystemInformer/informerwnd.c' and expr=='PhLocalizeString(categories[i].Text)':
                state='localized-category-table';reason='Eight fixed categories use lookup; PH_INFORMER_CATEGORY_* bit masks drive selection and filtering.'
            elif relative in {'SystemInformer/mainwnd.c','plugins/ToolStatus/graph.c'} and (expr in {'icon->Text','graph->Text'} or expr.startswith('PhAllocateCopy(newText->Buffer')):
                state='reviewed-display-registry';reason='Built-in tray/graph caption registrations are inventoried below and localized at their input; GUID/PluginName/GraphId are the saved identities. Unavailable suffix uses lookup. External registrations retain their supplied display name.'
            elif relative=='SystemInformer/mainwnd.c' and expr=='escapedName->Buffer':
                state='localized-client-name-display';reason='Process menu escapes PhGetClientIdNameForDisplay output; only controlled termination/fallback labels are translated. Actual names and numeric PID context remain unchanged.'
            elif relative=='SystemInformer/mwpgproc.c':
                state='raw-user-label';reason='User-specified process/run-as command name; entry context carries its original command parameters.'
            elif relative=='SystemInformer/memsrcht.c' and expr=='threadCountLabel':
                state='localized-thread-count';reason='Both automatic and numeric swprintf formats use lookup; the selected command ID and ThreadCount value remain numeric.'
            elif relative=='SystemInformer/miniinfo.c' and 'section->Name' in expr:
                state='localized-section-caption';reason='Section display name is looked up on a temporary NUL-terminated copy. Original section.Name remains the lookup/settings identity.'
            elif (relative,api,expr)==('SystemInformer/floatingball.c','PhCreateEMenuItem','sizeLabels[i]'):
                state='technical-caption';reason='PhFormatToBuffer renders the numeric size preset and px unit. The local buffer outlives the synchronous menu. The checked command index selects the original size preset.'
            elif (relative,api,expr)==('plugins/OnlineChecks/main.c','PhPluginCreateEMenuItem','Text'):
                state='plugin-caption-forwarder';reason='CreateScanMenuItem forwards the service name and command ID. All six callers are inventoried. The menu context retains the selected objects until ScanMenuItemDeleteFunction releases them.'
            elif (relative,api,expr) in {('SystemInformer/plugin.c','PhCreateEMenuItem','Text'),
                    ('SystemInformer/notifico.c','PhNfRegisterIcon','Text')}:
                state='plugin-caption-forwarder';reason='Plugin API forwards its caption/context; concrete first-party registration/call sites are inventoried. No global translation of arbitrary plugin data.'
            elif relative=='plugins/AgentTools/options.c' and expr=='PhLocalizeString(Text)':
                state='localized-radio-forwarder';reason='AtpCreateRadioItem receives five static access/confirmation labels; callers are inventoried. Numeric AT_MENU_* IDs preserve policy identity.'
            elif relative=='phlib/emenu.c' and expr=='PhDuplicateStringZ(buffer)':
                state='native-menu-import';reason='PhHMenuToEMenuItem copies selected-language resource/Windows/external menu text. Built-in resource import goes through the bilingual resource path; external OS menu labels remain OS-owned.'
            elif relative=='plugins/ExtendedServices/main.c' and expr=='escapedName->Buffer':
                state='service-name-with-localized-wrapper';reason='Actual service/dependent name is escaped; optional single-service Ser&vice (%s) wrapper uses lookup. SCM Name and command IDs retain identity.'
            elif relative=='plugins/ToolStatus/main.c' and expr=='ToolbarGetText(buttonInfo.idCommand)':
                state='localized-toolbar-caption';reason='ToolbarGetText localizes reviewed built-in button labels; the existing numeric idCommand determines the action.'
            elif 'PhaAppendCtrlEnter(' in expr:
                state='localized-shortcut-caption';reason='Six reviewed handle-action inputs now use lookup before the unchanged tab/Ctrl+Enter suffix; menu command IDs and type dispatch remain original.'
            yield [relative,source.count('\n',0,location)+1,api,state,expr,reason]


def collect():
    reviews=json.loads((ROOT/'localization/menu-caption-reviews.json').read_text(encoding='utf-8'))
    digests={}
    for row in observations():
        relative,_,api,_,expr,_=row;review=reviews.get(relative,{})
        if relative not in digests:
            source=(ROOT/relative).read_text(encoding='utf-8-sig')
            digests[relative]=hashlib.sha256(source.encode('utf-8')).hexdigest()
        valid=digests[relative]==review.get('sha256')
        if not valid or [api,expr] not in review.get('producers',[]):
            row[3]='menu-producer-pending';row[5]='New/changed menu producer; review its caption, ownership, raw data and command identity before accepting it.'
        yield row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    rows = list(collect())
    write_inventory(
        ROOT / 'localization/menu-source-inventory.csv',
        ['file', 'line', 'api', 'source_review', 'caption_expression', 'source_evidence'],
        rows, args.check,
    )
    print('Menu/display-registry captions:', dict(collections.Counter((r[3] for r in rows))))


if __name__=='__main__':main()
