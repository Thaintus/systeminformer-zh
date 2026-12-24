"""List native drawing text arguments, including variables needing dataflow review."""
import argparse
import json
from functools import lru_cache

from csv_inventory import write_inventory
from localize import ROOT
from ui_strings import TOKEN, source_files, ui_literals

DRAW_APIS = {'DrawText': 1, 'DrawTextW': 1, 'DrawTextEx': 1, 'DrawTextExW': 1, 'TextOut': 3, 'TextOutW': 3}


@lru_cache(maxsize=1)
def column_producers_reviewed():
    from column_sources import collect
    return all(row[3] not in {'variable-producer-pending', 'literal-preserved-or-review'} for row in collect())


@lru_cache(maxsize=1)
def graph_axis_producers_reviewed():
    from graph_axes import collect
    return all(row[3] == 'reviewed-numeric-units' for row in collect())


@lru_cache(maxsize=1)
def choice_value_producers_reviewed():
    from choice_sources import collect
    return all(row[3] != 'choice-producer-pending' for row in collect())


@lru_cache(maxsize=1)
def group_heading_producers_reviewed():
    from group_sources import collect
    return all(row[3] != 'heading-producer-pending' for row in collect())


@lru_cache(maxsize=1)
def tab_caption_producers_reviewed():
    from tab_sources import collect
    return all(row[3] != 'tab-producer-pending' for row in collect())


@lru_cache(maxsize=1)
def graph_text_producers_reviewed():
    from graph_text_sources import collect
    return all(row[4] != 'producer-review-pending' for row in collect())


@lru_cache(maxsize=1)
def combo_producers_reviewed():
    from combo_sources import collect
    return all(row[3] != 'caption-and-reader-review-pending' for row in collect())


@lru_cache(maxsize=1)
def panel_producers_reviewed():
    from callback_text_sources import collect
    return all(row[3] != 'callback-review-pending' for row in collect())


@lru_cache(maxsize=1)
def menu_producers_reviewed():
    from menu_sources import collect
    return all(row[3] != 'menu-producer-pending' for row in collect())


@lru_cache(maxsize=1)
def control_producers_reviewed():
    from control_caption_sources import collect
    return all(row[3] != 'control-caption-producer-pending' for row in collect())


@lru_cache(maxsize=1)
def cell_producers_reviewed():
    from tree_cell_sources import collect
    rows = list(collect())
    reviews = json.loads((ROOT / 'localization/tree-cell-reviews.json').read_text(encoding='utf-8'))
    callbacks = {f'{row[0]}|{row[2]}' for row in rows}
    return bool(rows) and callbacks == reviews.keys() and all(row[3] == 'source-reviewed' for row in rows)


def source_review(relative, expression, literal_state, owner=''):
    # Evidence describes traced producers, not runtime visual acceptance. Generic
    # renderers deliberately retain a separate, open producer review status.
    if relative == 'SystemInformer/floatingball.c' and owner == 'PhpFbpDrawText':
        from graph_text_sources import review_valid
        review = json.loads((ROOT / 'localization/graph-text-reviews.json').read_text(encoding='utf-8')).get(relative, {})
        if expression in review.get('expressions', []) and review_valid((ROOT / relative).read_text(encoding='utf-8-sig'), review):
            return 'source-reviewed-data', review['reason']
    if literal_state == 'technical-glyph-preserved':
        return 'source-reviewed-data', 'Fixed glyph; keep its code point and original count.'
    if literal_state == 'literal-connected':
        return 'source-connected', 'Literal uses lookup; NUL-terminated DrawText count must be -1.'
    if relative in {'SystemInformer/miniinfo.c','SystemInformer/sysinfo.c','SystemInformer/notifico.c'} and panel_producers_reviewed():
        return 'source-connected', 'callback-text-inventory.csv individually traces built-in system-information Title/SubTitle/overflow callbacks, mini usage/default process titles/graph rows, and numeric tray painters. Fixed labels/prefixes use lookup; external descriptions/process names and numeric/technical text stay raw. Callback/producer hashes invalidate changes. Returned display references are counted/cleared; plugin-supplied captions fall through. Native layout and third-party callback behavior remain untested.'
    if relative == 'phlib/hexedit.c':
        return 'source-reviewed-data', 'Hex editor paints raw bytes, addresses and single decoded characters; preserve data/counts.'
    if relative == 'SystemInformer/chdlg.c' and choice_value_producers_reviewed():
        return 'source-reviewed-data', 'choice-source-inventory.csv traces all 16 first-party value callers: editable inputs/history/passwords retain exact user data, and the two fixed lists are LSA privilege identifiers and actual EnumDesktops names. Selected text is read back and used as the original identifier, so painting must not translate these values. Title/message/option are separate localized UI sinks; the painter retrieves the actual UTF-16 item length. Layout remains untested.'
    if relative == 'plugins/ExtendedTools/cacheprp.c':
        return 'source-reviewed-data', 'EtpCgDrawSizeLabels/EtpCgPaint format numeric size, axis and latency values; counts derive from those buffers.'
    if relative == 'SystemInformer/runaspkg.c':
        return 'source-reviewed-data', 'App model DisplayName/AppUserModelId come from Windows; PH_STRINGREF supplies actual length.'
    if relative in {'plugins/ExtendedTools/fwtab.c', 'plugins/NetworkTools/main.c', 'plugins/NetworkTools/tracetree.c'}:
        return 'source-reviewed-data', 'Country/process cells paint GeoIP or OS data; fixed missing-database caption is checked separately.'
    if relative == 'SystemInformer/plugman.c':
        return 'source-connected', 'AddPluginsNode copies plugin metadata; 24 built-in fields use lookup; external metadata falls through. PH_STRINGREF length is recalculated.'
    if relative == 'phlib/controls/graphbar.c':
        return 'source-connected', 'PhpGraphBarBuildSegments localizes five names; legend recomputes name length; valueBuffer is a formatted byte size.'
    if relative in {'phlib/theme.c','tools/peview/pvtheme.c'} and expression=='groupInfo.pszHeader' and group_heading_producers_reviewed():
        return 'source-connected', 'group-source-inventory.csv traces Win32/IListView/context group constructors, fixed/format headings, ACPI/SMBIOS adapters, recent-file categories and raw hardware/interface descriptions. Heading names use lookup; register/PE metadata identifiers and actual device/OEM data stay raw. Painter counts the retrieved text; DPI, long names and collapse/layout still require native QA.'
    if relative in {'SystemInformer/chcol.c', 'tools/peview/chcol.c'}:
        return 'source-connected', 'Column picker copies runtime column.Text from built-in literal/header adapters and plugin header display copies; external/user labels retain their values. Backing arrays and list-box item data identify column descriptors, so duplicate translated captions do not change identity. Label storage is owned until modal teardown; DrawText uses the actual string length/-1. Filtering/reorder and layout still require native QA.'
    if relative == 'phlib/treenew.c' and expression == 'Context->EmptyText.Buffer':
        return 'source-connected', '56 built-in empty-text callers use a counted lookup adapter; 40 fixed refs and 16 dynamic status producers are tracked separately in empty-text-inventory.csv. TNM_SETEMPTYTEXT copies the reference; drawing uses its actual length. External callers pass through; layout remains untested.'
    if relative == 'phlib/treenew.c' and expression == 'text.Buffer' and cell_producers_reviewed():
        return 'source-connected', 'tree-cell-source-inventory.csv traces first-party TreeNewGetCellText callbacks and their helper dependencies. The popup exposes process names and localized graph headings for keyboard search. Typed enum and fixed category labels use display adapters. Inspected file, process, network and user data and registered protocol, debug and NT identifiers remain raw. Shared handle friendly names use paired display queries, a private provider cache and UI-owned references. Application headers own their labels and typed aggregate caches. The renderer uses the returned counted reference. Native layout and interactions require runtime review.'
    if relative == 'phlib/treenew.c' and expression == 'textBuffer':
        if not column_producers_reviewed():
            return 'consumer-reviewed-producer-pending', 'Column-source inventory has a new or unreviewed producer; caption coverage must be reassessed.'
        return 'source-connected', 'Column captions traced in column-source-inventory.csv: direct literals, 224 device labels, plugin display copies and visibility/width-only mutations. Inline add wrappers preserve Text; renderer uses wcslen(column->Text). External fallback is intentional; actual header layout remains untested.'
    if relative == 'phlib/treenew.c' and expression == 'headerString.Buffer':
        return 'source-reviewed-data', 'PhTnpGetColumnHeaderText requests TreeNewGetHeaderText; the only built-in producer is proctree numeric column aggregates (counts, sizes and percentages). colmgr forwards plugin messages, with no current built-in plugin header-text handler. Display uses the returned counted reference; layout remains untested.'
    if relative in {'phlib/treehdr.c', 'SystemInformer/delayhook.c', 'tools/peview/delayhook.c'} and expression in {'text', 'headerText'} and column_producers_reviewed():
        if expression == 'headerText' or relative == 'phlib/treehdr.c':
            return 'source-connected', 'Native header caption path traced through TreeNew Header_InsertItem and Win32/IListView column constructors. column-source-inventory.csv now covers both control families, wrapper Text forwarding, device/plugin captions and CLR schema identifiers; caller IDs and numeric layout remain unchanged. Getter/painter uses the retrieved text count. External HDN_GETDISPINFO data is retained; actual layout and long callback text remain untested.'
    if relative == 'phlib/graph.c' and expression == 'label->Buffer' and graph_axis_producers_reviewed():
        return 'source-reviewed-data', 'All first-party LabelYFunction bindings are listed in graph-axis-inventory.csv. Fourteen manually reviewed definitions format only numeric values and technical units; recorded body hashes invalidate changed callbacks. PH_STRING length is used for measurement/drawing, and the result is released. Other graph text callbacks and runtime layout remain separate open items.'
    if relative == 'phlib/tabnew.c' and tab_caption_producers_reviewed():
        return 'source-connected', 'tab-source-inventory.csv traces main built-in/plugin pages, process resource captions, WindowExplorer builder captions, cache tabs and compatibility forwarding. Host boundaries look up display captions while Name/Id, numeric IDs and callbacks remain original. Insert copies text; measure and draw both use Item->Text.Length. External add/set-text input passes through. Reorder, restore, keyboard and DPI/layout are untested.'
    if relative == 'phlib/graph.c' and expression in {'DrawInfo->Text.Buffer','DrawInfo->Text2.Buffer','Text->Buffer'} and graph_text_producers_reviewed():
        return 'source-connected', 'graph-text-source-inventory.csv traces the first-party PhSetGraphText/2 overlays. Fixed CPU/I/O/node labels use lookup; numeric values, FPS/ms/GHz/size units and actual driver names retain their meaning. Producer/dependency hashes invalidate edited files; direct assignments are separately classified. Setter, measure and draw retain the same counted reference. External plugin callbacks fall through; runtime clipping/DPI and lifetimes remain untested.'
    if relative in {'SystemInformer/delayhook.c','tools/peview/delayhook.c'} and expression=='text' and graph_text_producers_reviewed():
        return 'source-connected', 'graph-text-source-inventory.csv traces both first-party SB_SETTEXT sites to StatusBarUpdate: localized fixed descriptions or an empty string, with actual process names/IDs/numbers preserved. Producer hash invalidates changed source. Renderer handles SBT_OWNERDRAW separately, queries LOWORD length, allocates for long text and draws actual count. External status text passes through. Long producer values, RTL and runtime layout remain untested.'
    if relative == 'plugins/AgentTools/consent.c':
        return 'source-connected', 'AtpCreateSessionPolicyControls measures localized items/long/short labels before placing and populating controls; DrawText uses -1.'
    if relative in {'plugins/ToolStatus/customizesb.c', 'plugins/ToolStatus/customizetb.c'}:
        return 'source-connected', 'StatusBarGetText/ToolbarGetText localize labels; count uses actual pointer length; separator literal uses -1.'
    if relative == 'tools/CustomSetupTool/wizard.c':
        return 'source-connected', 'Custom button painter reads GetWindowText; built-in setup resource and TaskDialog pszButtonText/PhSetDialogItemText producers are localized; draws the retrieved NUL-terminated caption. All wizard states/layout remain untested.'
    if relative == 'SystemInformer/runas.c':
        return 'source-connected', 'Checkbox custom draw reads PhGetWindowText from run-as controls; IDD_RUNAS resource/explicit title setters are bilingual; count comes from the retrieved PH_STRING, not the English resource.'
    if relative == 'phlib/controls/searchbox.c' and (
            (owner == 'PhpSearchControlGlyphOffsetY' and expression == 'Text') or
            (owner == 'PhSearchControlPaintButton' and expression == 'buttonText')):
        return 'source-reviewed-data', 'Search buttons draw fixed mode symbols. The measurement pass centers the not-equal glyph. Neither path renders the query or a translated caption.'
    if relative == 'phlib/controls/searchbox.c':
        return 'source-connected', 'CueBannerText copies BannerText from PhCreateSearchControl/2/Ex; built-in literal callers now translated. EM_SETCUEBANNER accepts caller data unchanged; draw count comes from PH_STRING.Length.'
    if relative == 'plugins/ToolStatus/menubar.c':
        return 'source-connected', 'ToolStatusMenuBarLoadMenu copies top-level SystemInformer_GetMainMenu item text through TB_ADDSTRING; host root menus are bilingual. Painter queries TB_GETBUTTONTEXT length and allocates it; external menu captions pass through.'
    if relative == 'phlib/theme.c' and expression == 'menuCheckText.Buffer':
        return 'source-reviewed-data', 'menuCheckText is the fixed U+2713 check glyph from PH_STRINGREF_INIT; draw count uses its reference length.'
    if relative == 'phlib/theme.c':
        if expression in {'comboText->Buffer'} and combo_producers_reviewed():
            return 'source-connected', 'combo-source-inventory.csv traces 79 constructors and readback paths; combo-label-inventory.csv covers 99 fixed label rows. Static translated captions retain original strings in item data, while commands/accounts/desktops/kernel types/publishers/history/units keep actual values. Initialization, readers, save paths and dependencies were reviewed; native sort/duplicate/editable/lifetime fixtures have passed; full GUI/DPI selection matrix remains open.'
        if expression in {'menuTextBuffer','firstPart.Buffer','secondPart.Buffer'} and menu_producers_reviewed():
            return 'source-connected', 'menu-source-inventory.csv traces constructor, modification and tray/graph metadata inputs, fixed/format labels, localized Ctrl+Enter prefixes, escaped external names, column-copy captions and plugin/native forwarders. Priority submenu uses a stable child command ID; ExtendedTools groups use a private context tag. Client-name Terminated annotations use explicit display adapters; original callback/protocol values remain unchanged. Measurement/splitting follows retrieved text; long native menu text, mnemonics, ownership and DPI require runtime QA.'
        if expression=='text->Buffer' and owner in {'ThemeWindowRenderTabControl','ThemeWindowRenderTabControlOld'} and tab_caption_producers_reviewed() and control_producers_reviewed():
            return 'source-connected', 'Native tab painter: tab-source-inventory.csv traces direct/main/plugin/process/WindowExplorer/cache captions, preserving original page identities. Legacy property sheets obtain captions from bilingual resources or explicit PSP_USETITLE inputs. PhGetTabControlItemText retries full buffers and returns owned text with actual length; each draw releases it. Long captions, callback text, keyboard, reorder and DPI require the prepared native tests and GUI QA.'
        if control_producers_reviewed() and ((expression=='text->Buffer' and owner in {'ThemeWindowRenderGroupBoxControl','ThemeWindowRenderClippedGroupBoxControl','PhThemeWindowGroupBoxExSubclassProc'}) or expression in {'buttonText->Buffer','buttonText'}):
            return 'source-connected', 'control-caption-inventory.csv traces button/group/check/radio resources, concrete WC_BUTTON factories, ID/handle-directed setters, optional choice checkbox forwarding and toolbar iString inputs. Fixed labels use lookup; control/command IDs and caller-owned external data keep identity. Painter/dependency hashes invalidate code changes. Group captions no longer use 128-character buffers; button/toolbar and group measurements use retrieved UTF-16 length. Selected/disabled/check/icon states, external controls, WM_GETTEXT behavior, font fallback and DPI remain untested.'
        if expression in {'comboText->Buffer', 'buttonText'}:
            return 'consumer-reviewed-producer-pending', 'Control text consumer now allocates actual combo/toolbar text length; no MAX_PATH skip or fixed toolbar destination. Each item/button producer still needs contextual review; values must not be blindly translated.'
        return 'consumer-reviewed-producer-pending', 'Reads native menu/control/group/tab text or split EMENU text; count follows the retrieved buffer. Renderer has no English label to replace; upstream column/tab/control producers remain open and layout is untested.'
    if relative == 'plugins/OnlineChecks/main.c':
        return 'source-connected', 'GetScanText translates disabled/seven fixed states at display only; scan.c model/cache retains English, numeric ratios and remote verdicts pass through; PH_STRINGREF length is recalculated.'
    if relative == 'tools/peview/peprp.c':
        return 'source-connected', 'PvpSetPeImageTimeStamp/DebugPdb and checksum annotations reviewed; colored PDB/timestamp/hash rendering still splits on unchanged ASCII parentheses/spaces and computes slice lengths from the actual buffer; runtime alignment remains untested.'
    if relative in {'SystemInformer/miniinfo.c', 'SystemInformer/sysinfo.c', 'SystemInformer/notifico.c'}:
        return 'consumer-reviewed-producer-pending', 'Core CPU/memory/I/O labels and tooltip formatters reviewed; callback/plugin-owned titles and additional graph producers remain open; counted references stay intact.'
    if relative=='tools/peview/pvtheme.c' and owner=='PvThemeDrawButton' and control_producers_reviewed():
        return 'source-connected', 'PE custom button painter reads the actual window caption. control-caption-inventory.csv traces built-in resources/factories/setters; commands remain control IDs. Glyph/icon decoration measures the same counted PH_STRING and releases it after drawing. Native layout, long captions and keyboard states are untested.'
    return 'consumer-reviewed-producer-pending', 'Generic drawing consumer inspected in inventory; trace each caller/control text producer and verify layout before acceptance.'


def collect():
    for path in source_files():
        text = path.read_text(encoding='utf-8-sig')
        definitions=[(m.start(),m[1]) for m in __import__('re').finditer(r'(?m)^(?:static\s+)?(?:[A-Za-z_]\w*\s+)+([A-Za-z_]\w*)\s*\([^;{}]*\)\s*\{',text)]
        tokens = [t for t in TOKEN.finditer(text)
                  if not t.group().isspace() and not t.group().startswith(('//', '/*'))]
        for i, token in enumerate(tokens[:-1]):
            name = token.group()
            if name not in DRAW_APIS or tokens[i + 1].group() != '(':
                continue
            start, index, depth = i + 2, 0, 0
            for j in range(start, len(tokens)):
                value = tokens[j].group()
                if (value == ',' or value == ')') and depth == 0:
                    if index == DRAW_APIS[name] and j > start:
                        a, b = tokens[start].start(), tokens[j - 1].end()
                        expression = text[a:b]
                        literals = list(ui_literals(expression, a))
                        state = 'literal-connected' if literals and all(v[-1] for v in literals) else \
                                'literal-review' if literals else 'variable-producer-review'
                        relative = path.relative_to(ROOT).as_posix()
                        if literals and all(v[3] in {'V', 'Fz', '\u2611', '\u2610', '✓'} or
                                            (relative == 'SystemInformer/miniinfo.c' and v[3] in {'\u2193', '\u2026', '%'})
                                            for v in literals):
                            state = 'technical-glyph-preserved'
                        owner=next((name for location,name in reversed(definitions) if location<a),'unknown')
                        review, evidence = source_review(relative, expression, state, owner)
                        evidence=owner+': '+evidence
                        yield [relative, text.count('\n', 0, a) + 1,
                               name, state, expression, review, evidence, 'not-run']
                        break
                    index += 1
                    start = j + 1
                    if value == ')':
                        break
                elif value in ('(', '[', '{'):
                    depth += 1
                elif value in (')', ']', '}'):
                    depth -= 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    rows = list(collect())
    write_inventory(
        ROOT / 'localization/drawn-inventory.csv',
        ['file', 'line', 'draw_api', 'status', 'text_argument', 'source_review', 'source_evidence', 'runtime_layout_check'],
        rows, args.check,
    )
    print(f'Native draw calls inventoried: {len(rows)}; variables require producer and layout review.')


if __name__ == '__main__':
    main()
