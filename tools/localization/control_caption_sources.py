"""Trace button/group captions from resources, concrete factories and setters."""
import argparse
import collections
import hashlib
import json
import re

from csv_inventory import write_inventory
from localize import ROOT,blocks,display_translation,resource_files,text_tokens,translate_ui,resolved_catalog,preserved
from source_calls import calls
from ui_strings import source_files,ui_literals

WINDOWS={'CreateWindowEx':(1,2),'CreateWindowExW':(1,2),'CreateWindow':(0,1),'CreateWindowW':(0,1),
         'PhCreateWindowEx':(0,1),'PhCreateWindow':(0,1)}


def namespace(relative):
    parts=relative.split('/')
    return '/'.join(parts[:2]) if parts[0] in {'plugins','tools'} else parts[0]


def observations():
    values=resolved_catalog();ids=collections.defaultdict(set)
    for path in resource_files():
        relative=path.relative_to(ROOT).as_posix()
        for start,lines in blocks(path.read_text(encoding='utf-8-sig')):
            for index,match,text in text_tokens(lines):
                line=lines[index]
                if not re.match(r'\s*(?:PUSHBUTTON|DEFPUSHBUTTON|GROUPBOX|CHECKBOX|AUTOCHECKBOX|RADIOBUTTON|AUTORADIOBUTTON)\b',line) and not (line.lstrip().startswith('CONTROL ') and '"Button"' in line):continue
                control=re.match(r'\s*,\s*([A-Za-z_]\w*|-?\d+)',line[match.end():])
                if not control:raise ValueError('Unparsed button/group ID: '+line)
                ids[namespace(relative)].add(control[1])
                target=translate_ui(text,values)
                # These are the same source captions checked by localize.py;
                # empty/technical captions are intentionally preserved there.
                state='bilingual-resource-caption' if target is not None else 'resource-caption-preserved'
                reason='Button/check/radio/group caption comes from the bilingual dialog resource with the original control ID/style. Empty/glyph/feature/unit/product captions are preserved by the resource audit. Resource/font/DPI layout remains untested.'
                yield [relative,start+index,'resource:'+control[1],state,text,reason]
    names=set(WINDOWS)|{'SetupSetWizardButtonText','PhSetDialogItemText','SetDlgItemText','SetDlgItemTextW','PhSetWindowText','SetWindowText','SetWindowTextW'}
    for path in source_files():
        source=path.read_text(encoding='utf-8-sig');relative=path.relative_to(ROOT).as_posix();known=ids[namespace(relative)]
        aliases={}
        for match in re.finditer(r'(\w+(?:->\w+)?)\s*=\s*GetDlgItem\([^,;]+,\s*(\w+)\s*\)',source):
            if match[2] in known:aliases[match[1]]=match[2]
        for api,location,args in calls(source,names):
            if any('_In_' in a[2] for a in args):continue
            if api == 'SetupSetWizardButtonText':
                if len(args)!=3:continue
                index=2;kind='setup-wizard-setter:'+args[1][2]
            elif api in WINDOWS:
                cls,index=WINDOWS[api]
                if len(args)<=index or args[cls][2] not in {'WC_BUTTON','WC_BUTTONW','L"Button"','L"BUTTON"'}:continue
                kind='factory:'+args[cls][2]
            elif len(args)==3:
                if args[1][2] not in known:continue
                index=2;kind='setter:'+args[1][2]
            elif len(args)==2:
                match=re.search(r'GetDlgItem\([^,]+,\s*(\w+)\)',args[0][2])
                control=match[1] if match else aliases.get(args[0][2])
                if control not in known:continue
                index=1;kind='setter:'+control
            else:continue
            a,b,expr=args[index];literals=list(ui_literals(expr,a))
            state='control-caption-producer-pending';reason='Trace the caption and its control identity before accepting it.'
            if literals and all(marked and display_translation(text,suffix,values) for suffix,_,_,text,marked in literals):
                state='localized-caption-input';reason='Fixed/conditional caption uses lookup at the setter/factory; control/command IDs remain original. Generic painters retrieve the actual caption length.'
            elif expr in {'NULL','0','L""'} or (literals and all(preserved(text) for _,_,_,text,_ in literals)):
                state='empty-or-technical-input';reason='No human caption, or a reviewed technical glyph/unit/product label.'
            elif (relative=='SystemInformer/graphstyledlg.c' and kind=='setter:IDC_GRAPHSTYLEEDIT' and
                    expr=='PhLocalizeString(style->BuiltIn ? L"Duplicate to customize" : L"Edit...")' and
                    values.get('Duplicate to customize') and values.get('Edit...')):
                state='localized-caption-input';reason='The built-in flag selects one of two localized captions for the same edit command.'
            elif (relative=='SystemInformer/graphstyledlg.c' and kind=='setter:IDC_GSE_RESET' and
                    expr=='text->Buffer' and values.get('Reset to %s')):
                state='localized-caption-input';reason='The localized reset format receives the base style display name. The reset action uses the style ID.'
            elif (relative=='SystemInformer/miniinfo.c' and kind=='factory:WC_BUTTON' and
                    expr=='PhLocalizeString(PhMipQuickSections[i].Label)' and
                    all(values.get(name) for name in ['Overview','Memory','Commit charge'])):
                state='localized-caption-input';reason='Quick section buttons display Overview, CPU, Memory, Commit charge and I/O. The numeric command selects the original section name.'
            elif relative=='SystemInformer/chdlg.c' and expr=='context->Option':
                state='choice-option-forwarder';reason='Optional checkbox label comes from PhChoiceDialog/PhaChoiceDialog argument 5. The choice inventory lists the first-party callers. Fixed human option labels use lookup at their input and the checkbox state is a separate boolean. Caller-owned external option labels retain their value.'
            yield [relative,source.count('\n',0,location)+1,api+':'+kind,state,expr,reason]
        for match in re.finditer(r'(?m)^.*\biString\s*=\s*([^;]+);',source):
            expr=match[1].strip()
            state='control-caption-producer-pending';reason='Trace native toolbar string index/pointer and command identity.'
            if relative in {'plugins/ToolStatus/customizetb.c','plugins/ToolStatus/toolbar.c'} and 'ToolbarGetText(' in expr:
                state='localized-toolbar-label';reason='ToolbarGetText switches over numeric commands and returns reviewed localized labels; iString is display storage while idCommand identifies actions.'
            elif relative=='plugins/ToolStatus/menubar.c' and 'TB_ADDSTRING' in expr:
                state='bilingual-menu-forwarder';reason='Menu bar copies the host main-menu caption into TB_ADDSTRING; the root menus are bilingual and menu/toolbar commands remain IDs. Actual text length is queried before toolbar painting.'
            yield [relative,source.count('\n',0,match.start())+1,'toolbar.iString',state,expr,reason]


def collect():
    reviews=json.loads((ROOT/'localization/control-caption-reviews.json').read_text(encoding='utf-8'));digests={}
    def digest(relative):
        if relative not in digests:digests[relative]=hashlib.sha256((ROOT/relative).read_text(encoding='utf-8-sig').encode('utf-8')).hexdigest()
        return digests[relative]
    consumers_valid=bool(reviews.get('_consumers')) and all(digest(name)==value for name,value in reviews.get('_consumers',{}).items())
    for row in observations():
        relative,_,api,_,expr,_=row;review=reviews.get(relative,{})
        valid=consumers_valid and all(digest(name)==value for name,value in review.get('dependencies',{}).items())
        if not valid or digest(relative)!=review.get('sha256') or [api,expr] not in review.get('producers',[]):
            row[3]='control-caption-producer-pending';row[5]='New/changed caption input; review actual factory/setter/resource and preserve command identity.'
        yield row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    rows = list(collect())
    write_inventory(
        ROOT / 'localization/control-caption-inventory.csv',
        ['file', 'line', 'producer', 'source_review', 'caption', 'source_evidence'],
        rows, args.check,
    )
    print('Button/group/toolbar captions:', dict(collections.Counter((r[3] for r in rows))))


if __name__=='__main__':main()
