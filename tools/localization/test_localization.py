"""Localization invariants, independent of the Visual Studio toolchain."""
import json
import re
import unittest
import xml.etree.ElementTree as ET
from html import escape

from localize import ROOT, blocks, catalog, outputs, resolved_catalog, text_tokens, translate_ui
from ui_strings import TOKEN, arguments, mark_ranges, source_files
from reviewed_tables import entries


class LocalizationTests(unittest.TestCase):
    def test_csv_inventory_preserves_encoding_and_check_is_read_only(self):
        import tempfile
        from pathlib import Path
        from csv_inventory import write_inventory

        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'inventory.csv'
            header, rows = ['label', 'value'], [['中文', 'a,"b"\nc'], ['末尾', '值 ']]
            with self.assertRaisesRegex(SystemExit, 'Stale inventory.csv'):
                write_inventory(path, header, rows, check=True)
            self.assertFalse(path.exists())
            write_inventory(path, header, rows)
            expected = 'label,value\n中文,"a,""b""\nc"\n"末尾","值 "\n'.encode('utf-8')
            self.assertEqual(path.read_bytes(), expected)
            modified = path.stat().st_mtime_ns
            write_inventory(path, header, rows, check=True)
            self.assertEqual(path.stat().st_mtime_ns, modified)
            with self.assertRaisesRegex(SystemExit, 'Stale inventory.csv'):
                write_inventory(path, header, [], check=True)
            self.assertEqual(path.read_bytes(), expected)

    def test_worktree_inventory_handles_unstaged_renames_and_new_files(self):
        import subprocess
        import tempfile
        from pathlib import Path
        from unittest.mock import patch
        import localize

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            subprocess.run(['git', 'init', '-q', str(root)], check=True, capture_output=True)
            (root / 'SystemInformer').mkdir()
            original = root / 'SystemInformer/old.c'
            original.write_text('old source\n', encoding='utf-8')
            (root / '.gitignore').write_text('ignored.c\n', encoding='utf-8')
            subprocess.run(['git', '-C', str(root), 'add', '.'], check=True, capture_output=True)
            original.rename(root / 'SystemInformer/new.c')
            (root / 'SystemInformer/new.rc').write_text('', encoding='utf-8')
            (root / 'new.md').write_text('new documentation\n', encoding='utf-8')
            (root / 'ignored.c').write_text('ignored\n', encoding='utf-8')

            with patch.object(localize, 'ROOT', root):
                files = [path.relative_to(root).as_posix() for path in localize.tracked(True)]
                self.assertEqual(files, ['.gitignore', 'SystemInformer/new.c',
                                         'SystemInformer/new.rc', 'new.md'])
                self.assertEqual(localize.resource_files(), [root / 'SystemInformer/new.rc'])
                self.assertEqual(localize.tracked(), [root / '.gitignore'])

    def test_one_time_message_wrapper_scans_only_title_and_format(self):
        fixtures = [
            'PhShowMessageOneTime(NULL, flags, icon, L"Fixed title", L"%s", L"wire.dll");',
            'PhShowMessageOneTime2(NULL, flags, icon, L"Fixed title", (PBOOLEAN)L"wire.setting", L"%s", L"wire.dll");']
        for fixture in fixtures:
            self.assertEqual([r[4] for r in arguments(fixture)], ['Fixed title', '%s'])

    def test_plugin_error_production_capture_fixture_is_current_and_display_only(self):
        from plugin_error_fixture import OUTPUT, generated
        self.assertEqual(OUTPUT.read_text(encoding='utf-8-sig'), generated())
        source = (ROOT / 'SystemInformer/plugin.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhGetStringOrDefault(loadError->ErrorMessage, PhLocalizeString(L"An unknown error occurred."))', source)
        self.assertIn('PhLocalizeString(L"Unable to load the following plugin(s)")', source)
        self.assertNotIn('PhLocalizeString(PhGetStringOrDefault', source)
        self.assertIn('L"%s: %s (0x%lx)\\n\\n"', source)
        self.assertEqual(resolved_catalog()['Unable to load the following plugin(s)'], '无法加载以下插件')

    def test_recovery_labels_have_a_shared_unobstructed_label_column(self):
        source = (ROOT / 'plugins/ExtendedServices/ExtendedServices.rc').read_text(encoding='utf-8-sig')
        start = source.index('IDD_SRVRECOVERY DIALOGEX')
        page = source[start:source.index('\nEND', start)]
        labels = re.findall(r'LTEXT\s+"([^"]+)",\w+,(\d+),(\d+),(\d+),(\d+)', page)
        inputs = re.findall(r'(?:COMBOBOX|EDITTEXT)\s+(IDC_\w+),(\d+),(\d+),(\d+),(\d+)', page)
        pairs = [('First failure:', 'IDC_FIRSTFAILURE'), ('Second failure:', 'IDC_SECONDFAILURE'),
                 ('Third failure:', 'IDC_THIRDFAILURE'), ('Subsequent failures:', 'IDC_SUBSEQUENTFAILURES'),
                 ('Reset fail count after:', 'IDC_RESETFAILCOUNT'), ('Restart service after:', 'IDC_RESTARTSERVICEAFTER')]
        edges = []
        for label, control in pairs:
            _, x, y, width, height = next(r for r in labels if r[0] == label)
            _, cx, cy, cw, ch = next(r for r in inputs if r[0] == control)
            self.assertLess(int(x) + int(width), int(cx), label)
            self.assertLessEqual(abs(int(y) - int(cy)), 1, label)
            self.assertLessEqual(int(cx) + int(cw), 275, control)
            edges.append((x, width, cx))
        self.assertEqual(len(set(edges)), 1)

    def test_window_search_row_is_separate_and_resizes_with_the_page(self):
        source = (ROOT / 'plugins/WindowExplorer/WindowExplorer.rc').read_text(encoding='utf-8-sig')
        start = source.index('IDD_WNDLIST DIALOGEX')
        page = source[start:source.index('\nEND', start)]
        search = re.search(r'EDITTEXT\s+IDC_SEARCHEDIT,(\d+),(\d+),(\d+),(\d+)', page)
        tree = re.search(r'0x2,(\d+),(\d+),(\d+),(\d+)', page)
        buttons = re.findall(r'PUSHBUTTON\s+"[^"]+",\w+,(\d+),(\d+),(\d+),(\d+)', page)
        self.assertTrue(search and tree)
        self.assertTrue(all(int(y)+int(h) < int(search[2]) for x,y,w,h in buttons))
        self.assertLess(int(search[2])+int(search[4]), int(tree[2]))
        self.assertEqual(int(tree[2])+int(tree[4]), 307)
        code = (ROOT / 'plugins/WindowExplorer/wnddlg.c').read_text(encoding='utf-8-sig')
        live = '\n'.join(l for l in code.splitlines() if not l.strip().startswith('//'))
        self.assertEqual(live.count('IDC_SEARCHEDIT), NULL, PH_ANCHOR_TOP | PH_ANCHOR_LEFT | PH_ANCHOR_RIGHT)'), 2)

    def test_informer_capture_caption_routes_both_states_through_localization(self):
        source = (ROOT / 'SystemInformer/informerwnd.c').read_text(encoding='utf-8-sig')
        self.assertIn('Button_SetText(Context->CaptureHandle, PhLocalizeString(L"Pause"))', source)
        self.assertIn('Context->Capturing ? PhLocalizeString(L"Pause") : PhLocalizeString(L"Resume")', source)
        self.assertNotIn('Button_SetText(Context->CaptureHandle, L"Pause")', source)

    def test_compact_property_search_cues_preserve_keyboard_hint(self):
        self.assertEqual(resolved_catalog()['Search (Ctrl+K)'], '搜索 (Ctrl+K)')
        for name, count in [('SystemInformer/prpgthrd.c', 1),
                            ('SystemInformer/prpgmod.c', 1),
                            ('SystemInformer/prpgmem.c', 1),
                            ('plugins/WindowExplorer/wnddlg.c', 2),
                            ('SystemInformer/informerwnd.c', 1)]:
            source = (ROOT / name).read_text(encoding='utf-8-sig')
            self.assertEqual(source.count('PhLocalizeString(L"Search (Ctrl+K)")'), count, name)
            self.assertNotRegex(source, r'PhLocalizeString\(L"Search (?:Threads|Modules|Memory|Windows) \(Ctrl\+K\)"\)')

    def test_statistic_priority_display_adapters_preserve_numeric_identity(self):
        source = (ROOT / 'SystemInformer/prpgstat.c').read_text(encoding='utf-8-sig')
        helper = (ROOT / 'SystemInformer/include/statpriorityp.h').read_text(encoding='utf-8-sig')
        self.assertIn('PhpStatisticsIoPriorityDisplay(Value)', source)
        self.assertIn('PhpStatisticsPagePriorityDisplay(statisticsContext->PagePriority)', source)
        self.assertNotIn('PhIoPriorityHintNames[', source)
        self.assertNotIn('PhPagePriorityNames[', source)
        self.assertIn('Value < MaxIoPriorityTypes', helper)
        self.assertIn('Value <= MEMORY_PRIORITY_NORMAL', helper)
        self.assertEqual(helper.count('return PhLocalizeStringRef(&value);'), 2)
        self.assertIn('PhCopyStringZ(display.Buffer', source)

    def test_process_statistic_group_items_localize_only_display_names(self):
        fixture = 'PhListView_AddGroupItem(c, 0, COUNTER_ID, L"Cycles", (PVOID)L"wire.counter");'
        observations = list(arguments(fixture))
        self.assertEqual([r[4] for r in observations], ['Cycles'])
        source = (ROOT / 'SystemInformer/prpgstat.c').read_text(encoding='utf-8-sig')
        rows = list(arguments(source, {'PhListView_AddGroupItem': {3}}, False))
        self.assertEqual(len(rows), 103)
        translations = resolved_catalog()
        for _, _, _, _, value, marked in rows:
            if value == 'CPU':
                continue  # Technical abbreviation; the numeric ID remains the identity.
            self.assertIn(value, translations, value)
            self.assertTrue(marked, value)

    def test_pool_limit_statuses_are_localized_at_display_producer(self):
        source = (ROOT / 'SystemInformer/sysscmem.c').read_text(encoding='utf-8-sig')
        translations = resolved_catalog()
        for english, chinese in [('no driver', '无驱动'), ('no symbols', '无符号')]:
            self.assertEqual(translations.get(english), chinese)
            # Both the initialized-limit fallback and the pre-initialization
            # fallback must reach the language adapter; a catalog-only fix is insufficient.
            self.assertEqual(source.count(f'PhLocalizeString(L"{english}")'), 2)
            self.assertNotRegex(source, rf'pagedLimit\s*=\s*L"{english}"')

    def test_mixed_adjacent_wide_ui_strings_keep_every_fragment(self):
        from ui_strings import ui_literals
        value=list(ui_literals('L"The kernel driver " "cannot connect."',0))
        self.assertEqual([row[3] for row in value],['The kernel driver cannot connect.'])
        # Narrow protocol strings alone are outside the wide UI catalog.
        self.assertFalse(list(ui_literals('"protocol-field"',0)))

    def test_setup_private_wizard_buttons_reach_caption_inventory(self):
        from control_caption_sources import observations
        rows=[r for r in observations() if r[2].startswith('SetupSetWizardButtonText:')]
        self.assertEqual(len(rows),6)
        self.assertTrue(all(r[3]=='localized-caption-input' for r in rows))
        self.assertTrue(any('IDC_PROPSHEET_FINISH' in r[2] for r in rows))
        self.assertTrue(any('IDC_PROPSHEET_CANCEL' in r[2] for r in rows))

    def test_agent_tool_display_registry_keeps_protocol_identities(self):
        from agent_options import collect
        rows=collect();tools=[r for r in rows if r[2]]
        self.assertEqual(len(tools),121)
        self.assertFalse([r for r in rows if r[5]=='review-required'])
        self.assertEqual(len({r[2] for r in tools}),121)
        self.assertTrue(all(r[2]!=r[4] for r in tools))
        source=(ROOT/'plugins/AgentTools/options.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhSearchControlMatchZ(context->SearchMatchHandle, node->Tool->DisplayName)',source)
        self.assertIn('PhZeroExtendToUtf16(node->Tool->Name)',source)

    def test_header_wrappers_are_included_in_ui_audit(self):
        headers={p.relative_to(ROOT).as_posix() for p in source_files(include_headers=True)}
        self.assertIn('SystemInformer/include/ksisup.h',headers)
        code='PhShowKsiMessage(hwnd, flags, L"Controlled title", L"%s", L"Payload explanation");'
        found={row[4] for row in arguments(code)}
        self.assertTrue({'Controlled title','%s','Payload explanation'} <= found)
        header=(ROOT/'SystemInformer/include/ksisup.h').read_text(encoding='utf-8-sig')
        self.assertIn('PhLocalizeString(L"Kernel driver not connected")',header)

    def test_reviewed_memory_and_alpc_producers_have_complete_ledgers(self):
        from reviewed_presentation import collect
        rows,deps=collect()
        self.assertFalse([row for row in rows if row[5]=='review-required'])
        for producer,count in [('memory progress',9),('ALPC captured flag',15),('ALPC captured type',4)]:
            self.assertEqual(sum(row[2]==producer for row in rows),count,producer)
        import hashlib
        self.assertIn('SystemInformer/include/memlistcommandp.h',deps)
        for path, digest in deps.items():
            content = (ROOT / path).read_bytes().replace(b'\r\n', b'\n')
            self.assertEqual(digest, hashlib.sha256(content).hexdigest(), path)
        # The native fixtures execute these shared production formatters/worker loop.
        native=(ROOT/'tools/tests/phlib-test/t_localization.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhpRunMemoryListCommands(',native)
        self.assertIn('PhpFormatAlpcStateForDisplay(',native)

    def test_alpc_type_ledger_rejects_each_missing_context_entry(self):
        from unittest.mock import patch
        from localize import context_catalog
        from reviewed_presentation import collect
        for english in ('Unconnected', 'Server connection', 'Client communication', 'Server communication'):
            with self.subTest(english=english):
                contexts=context_catalog()
                del contexts['alpc-state'][english]
                with patch('reviewed_presentation.context_catalog', return_value=contexts):
                    rows,_=collect()
                row=next(r for r in rows if r[2]=='ALPC captured type' and r[3]==english)
                self.assertEqual(row[4], '')
                self.assertEqual(row[5], 'review-required')

    def test_alpc_type_ledger_rejects_empty_fallback_or_wrong_translation(self):
        from reviewed_presentation import alpc_type_rows
        source=(ROOT/'SystemInformer/include/uipresentation.h').read_text(encoding='utf-8-sig')
        expected={'Unconnected':'未连接','Server connection':'服务端连接',
                  'Client communication':'客户端通信','Server communication':'服务端通信'}
        for english in expected:
            for bad in ('', english, '错误译文'):
                with self.subTest(english=english, translation=bad):
                    values={**expected,english:bad}
                    row=next(r for r in alpc_type_rows(source,values) if r[3]==english)
                    self.assertEqual(row[5],'review-required')

    def test_alpc_type_ledger_rejects_each_missing_state_mapping(self):
        from reviewed_presentation import alpc_type_rows
        source=(ROOT/'SystemInformer/include/uipresentation.h').read_text(encoding='utf-8-sig')
        expected={'Unconnected':'未连接','Server connection':'服务端连接',
                  'Client communication':'客户端通信','Server communication':'服务端通信'}
        for english in expected:
            with self.subTest(english=english):
                altered=source.replace('type = L"'+english+'";', 'type = L"unreviewed";')
                self.assertNotEqual(source,altered)
                row=next(r for r in alpc_type_rows(altered,expected) if r[3]==english)
                self.assertEqual(row[5],'review-required')
        # A complete catalog is insufficient when the display lookup is removed.
        altered=source.replace('type = PhLocalizeStringContext(L"alpc-state", type);','')
        self.assertTrue(all(r[5]=='review-required' for r in alpc_type_rows(altered,expected)))
        for fragment in ('State, type, flags->Buffer', 'State, type);'):
            altered=source.replace(fragment,fragment.replace('type','L"raw"'))
            self.assertNotEqual(source,altered)
            self.assertTrue(all(r[5]=='review-required' for r in alpc_type_rows(altered,expected)))

    def test_menu_review_tracks_the_client_display_adapter(self):
        from menu_sources import observations
        rows=[r for r in observations() if r[0]=='SystemInformer/mainwnd.c' and r[4]=='escapedName->Buffer']
        self.assertTrue(rows)
        self.assertTrue(all(r[3]=='localized-client-name-display' for r in rows))

    def test_legacy_error_sinks_include_the_literal_payload(self):
        from ui_strings import ARGUMENTS
        source='PhShowError(hwnd, L"%s", L"Unable to open the process.");'
        rows=list(arguments(source, ARGUMENTS, False))
        self.assertTrue(any(value=='Unable to open the process.' for _,_,_,_,value,_ in rows))
        source='PhShowMessage(hwnd, flags, L"App failed: %s", L"A human explanation");'
        rows=list(arguments(source, ARGUMENTS, False))
        self.assertTrue(any(value=='A human explanation' for _,_,_,_,value,_ in rows))

    def test_native_list_fragments_keep_the_consumed_separator(self):
        from localize import ASCII_LIST_SUFFIX_KEYS, validate_segment_delimiters
        values=resolved_catalog()
        for key in ASCII_LIST_SUFFIX_KEYS:
            self.assertTrue(values[key].endswith(', '),key)
        with self.assertRaises(ValueError):
            validate_segment_delimiters('high entropy, ', '高熵， ')

    def test_tree_cell_sources_trace_helpers_and_paired_names(self):
        from tree_cell_sources import collect
        rows=list(collect())
        self.assertEqual(len(rows),49)
        self.assertEqual([r[2] for r in rows if r[0]=='SystemInformer/miniinfo.c'], ['1', '2'])
        self.assertEqual(sorted(r[0] for r in rows if r[0].startswith('tools/peview/pehot')),
                         ['tools/peview/pehotpatchprp.c', 'tools/peview/pehotswapprp.c'])
        self.assertTrue(any(r[0] == 'SystemInformer/appgroup.c' for r in rows))
        self.assertFalse([r for r in rows if r[3]!='source-reviewed'])
        provider=(ROOT/'SystemInformer/hndlprv.c').read_text(encoding='utf-8-sig')
        cells=(ROOT/'SystemInformer/hndllist.c').read_text(encoding='utf-8-sig')
        self.assertIn('data->Status = PhGetHandleInformationExWithDisplay(',provider)
        self.assertIn('&data->DisplayBestObjectName',provider)
        self.assertIn('PhReferenceHandleItemNameForDisplay(HandleItem)',cells)
        self.assertIn('getCellText->Text = PhGetStringRef(node->DisplayBestObjectName)',cells)
        from drawn_strings import collect as drawings
        cell=next(r for r in drawings() if r[0]=='phlib/treenew.c' and r[4]=='text.Buffer')
        self.assertEqual(cell[5],'source-connected')


    def test_access_display_wrapper_reuses_masks_without_touching_model_names(self):
        source=(ROOT/'phlib/secdata.c').read_text(encoding='utf-8-sig')
        self.assertEqual(source.count('qsort(accessEntries,'),1)
        self.assertEqual(source.count('((Access & accessEntries[i].Access) == accessEntries[i].Access)'),1)
        self.assertIn('PhLocalizeStringContext(L"security-access", accessEntries[i].Name)',source)
        self.assertIn('else if (accessEntries[i].ShortName)',source)
        for file in ['hndllist','findobj','proctree','informerwnd','hndlprp']:
            self.assertIn('PhGetAccessStringForDisplay(', (ROOT/f'SystemInformer/{file}.c').read_text(encoding='utf-8-sig'))

    def test_protection_display_does_not_change_raw_output_or_lazy_shared_cache(self):
        source=(ROOT/'SystemInformer/appsup.c').read_text(encoding='utf-8-sig')
        self.assertIn('return PhpGetProcessProtectionString(Protection, IsSecureProcess, IsTamperProtected, FALSE);',source)
        self.assertIn('return PhpGetProcessProtectionString(Protection, IsSecureProcess, IsTamperProtected, TRUE);',source)
        self.assertNotIn('PhpProtectionSecureIUMString',source)
        self.assertNotIn('PhpProtectionNoneString',source)
        self.assertIn('PhInitFormatS(&format[count++], signer);',source)
        self.assertIn('ForDisplay ? PhLocalizeStringContext(L"process-protection", type) : type', source)
        self.assertIn('ForDisplay ? PhLocalizeStringContext(L"process-protection", L"Secure (IUM)") : L"Secure (IUM)"', source)
        self.assertIn('ForDisplay ? PhLocalizeString(L"Anti-tamper") : L"Anti-tamper"', source)
        self.assertTrue(resolved_catalog().get('Anti-tamper'))

    def test_typed_enum_display_context_preserves_provider_identity(self):
        from typed_value_labels import entries, TECHNICAL
        from localize import context_catalog
        values=context_catalog()['typed-value']
        self.assertEqual(len(list(entries())),295)
        for _,_,_,text in entries():
            self.assertIn(text,values)
            if text in TECHNICAL:self.assertEqual(values[text],text)
            elif text=='APLC':self.assertEqual(values[text],'ALPC')
            else:self.assertNotEqual(values[text],text)
        for relative in ['proctree','modlist','srvlist','memlist','thrdlist']:
            source=(ROOT/f'SystemInformer/{relative}.c').read_text(encoding='utf-8-sig')
            self.assertIn('PhLocalizeStringRefContext(L"typed-value",',source,relative)
        source=(ROOT/'SystemInformer/thrdlist.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhConcatStringRef2(&waitDisplay, (PPH_STRINGREF)&PhKWaitReasonNames[',source)
        source=(ROOT/'SystemInformer/memprv.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhAppendStringBuilder2(&stringBuilder, L"Private, ");',source)
        self.assertNotIn('PhLocalizeString(L"Private, ")',source)

    def test_counted_context_lookup_preserves_context_and_global_fallback(self):
        source=(ROOT/'phlib/localization.c').read_text(encoding='utf-8-sig')
        self.assertIn('return PhLocalizeStringRefContext(NULL, EnglishText);',source)
        body=source[source.index('PH_STRINGREF NTAPI PhLocalizeStringRefContext('):]
        self.assertLess(body.index('PhpLocalizationContextTable'),body.index('PhpLocalizationTable'))
        self.assertIn('EnglishText->Length % sizeof(WCHAR) != 0',body)
        native=(ROOT/'tools/tests/phlib-test/t_localization.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhLocalizeStringRefContext(contexts[i].Context, &text)',native)
        self.assertIn('PhLocalizeStringRefContext(L"missing-test-context", &text)',native)
        self.assertIn('PhLocalizeStringRefContext', (ROOT/'SystemInformer/SystemInformer.def').read_text(encoding='utf-8-sig'))

    def test_control_caption_resources_factories_and_setters_are_traced(self):
        from control_caption_sources import collect
        rows=list(collect())
        self.assertEqual(len(rows),710)
        for name, text in [('IDC_TRAYICON_TOGGLE', 'Icon click toggles visibility'),
                           ('IDC_ENABLE_WINDOW_BORDER_COLOR', 'Use colored window borders'),
                           ('IDC_VIEWCOMMANDLINE', 'View command line and arguments'),
                           ('IDC_ENABLE_SEARCHBOX', 'Search box')]:
            self.assertTrue(any(row[2] == 'resource:' + name and row[4] == text and
                                row[3] == 'bilingual-resource-caption' for row in rows), name)
        self.assertFalse([r for r in rows if r[3]=='control-caption-producer-pending'])
        self.assertEqual(sum(r[2]=='toolbar.iString' for r in rows),5)
        migrated_buttons = [r for r in rows if r[0]=='plugins/ToolStatus/toolbar.c' and
                            r[2]=='toolbar.iString' and r[4]=='(INT_PTR)(PVOID)ToolbarGetText(button.idCommand)']
        self.assertEqual(len(migrated_buttons),1)
        self.assertEqual(migrated_buttons[0][3],'localized-toolbar-label')
        preserved={r[4] for r in rows if r[3]=='resource-caption-preserved'}
        self.assertTrue(all(not text or text.startswith('CPU ') or text in {'Alt','CLR','CPU','Ctrl','DRAM','FPS','GPU','Hybrid-Analysis','I/O','L1','L2','L3','NPU','Shift','VirusTotal'} for text in preserved))
        for relative,ids in {
                'plugins/ToolStatus/ToolStatus.rc':['IDC_TEXTOPTIONS','IDC_SEARCHOPTIONS'],
                'plugins/NetworkTools/NetworkTools.rc':['IDC_GEODBCOMBO'],
                'plugins/ExtendedTools/ExtendedTools.rc':['IDC_TEMPERATUREUNIT'],
                'plugins/ExtendedServices/ExtendedServices.rc':['IDC_ACTION'],
                'SystemInformer/SystemInformer.rc':['IDC_THEMEMODE','IDC_GSE_FILL','IDC_INTERFACE_LANGUAGE'],
                'tools/peview/peview.rc':['IDC_THEMEMODE','IDC_INTERFACE_LANGUAGE'],
                'plugins/AgentTools/AgentTools.rc':['IDC_CONFIG_TARGET'],
                'plugins/Updater/Updater.rc':['IDC_UPDATE_INTERVAL']}.items():
            source=(ROOT/relative).read_text(encoding='utf-8-sig')
            for control in ids:
                lines=[line for line in source.splitlines() if line.lstrip().startswith('COMBOBOX') and re.search(r'\b'+control+r'\b',line)]
                self.assertTrue(lines,(relative,control))
                self.assertTrue(all('CBS_SORT' not in line for line in lines),(relative,control))
        graph=(ROOT/'SystemInformer/graphstyledlg.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhFormatString(PhLocalizeString(L"Reset to %s"), PhpGsDisplayName(base))',graph)
        self.assertIn('Style->BuiltIn ? PhLocalizeString(Style->Name->Buffer) : Style->Name->Buffer',graph)
        self.assertEqual([r[3] for r in rows if r[0]=='SystemInformer/graphstyledlg.c'],['localized-caption-input']*2)
        mini=(ROOT/'SystemInformer/miniinfo.c').read_text(encoding='utf-8-sig')
        pause = [r for r in rows if r[0]=='SystemInformer/miniinfo.c' and r[2]=='PhSetDialogItemText:setter:IDC_PAUSE']
        self.assertEqual([r[3] for r in pause], ['localized-caption-input'])
        from localize import display_translation
        from ui_strings import ui_literals
        values = resolved_catalog()
        self.assertEqual([display_translation(text, suffix, values) for suffix, _, _, text, _ in ui_literals(pause[0][4], 0)],
                         ['已暂停', '暂停', '继续'])
        self.assertIn('PhLocalizeString(PhMipQuickSections[i].Label)',mini)
        self.assertIn('PhMipChangeSectionByName(PhMipQuickSections[Id - MIP_ID_QUICK_SECTION_FIRST].Name)',mini)
        self.assertIn('{ L"Physical memory", L"Memory" }',mini)
        self.assertIn('{ L"Commit charge", L"Commit charge" }',mini)
        self.assertIn('PhLocalizeString(PhMipQuickSections[i].Name)',mini)
        details = [r for r in rows if r[0]=='SystemInformer/miniinfo.c' and r[2]=='CreateWindowEx:factory:WC_BUTTON'
                   and r[4]=='PhLocalizeString(L"System information")']
        self.assertEqual([r[3] for r in details], ['localized-caption-input'])
        for device in ['GPU','NPU']:
            path='plugins/ExtendedTools/'+device.lower()+'prprp.c'
            captions=[(r[3],r[4]) for r in rows if r[0]==path and r[2]=='PhCreateWindow:factory:WC_BUTTON']
            self.assertEqual(captions,[('empty-or-technical-input','L"'+device+'"')]+[
                ('localized-caption-input','PhLocalizeString(L"'+text+'")')
                for text in ['Dedicated memory','Shared memory','Commit memory']])

    def test_panel_mini_and_tray_sources_keep_data_and_counted_prefixes(self):
        from callback_text_sources import collect
        rows=list(collect())
        self.assertEqual(len(rows), 48)
        for path, api, count in (('SystemInformer/include/notifico.h', 'PhDrawTrayIconText', 1),
                                 ('SystemInformer/notifico.c', 'PhNfDrawIconValue', 4),
                                 ('plugins/ExtendedTools/iconext.c', 'PhNfDrawIconValue', 5)):
            self.assertEqual(sum(r[0] == path and r[2].startswith(api + ':') for r in rows), count)
        reviewed = json.loads((ROOT / 'localization/callback-text-reviews.json').read_text(encoding='utf-8'))
        self.assertCountEqual((f'{r[0]}|{r[2]}' for r in rows), reviewed.keys())
        for callback in ('PhMipGraphsInitCpuFormat', 'PhMipUpdateSectionText', 'PhMipOnDrawItem',
                         'PhMipOnNotify', 'PhpMipDrawGroupCount', 'PhMipGetGroupNodeTooltip', 'PhpMipGroupName',
                         'PhMipOnInitDialog', 'PhpMipDrawColumns', 'PhpMipDrawButton', 'PhpMipDrawSymbol',
                         'PhpMipDrawDisclosure', 'PhMipGraphsTreeNewCallback', 'PhpMipDrawGraphCard'):
            self.assertIn('SystemInformer/miniinfo.c|' + callback, reviewed)
        self.assertFalse([r for r in rows if r[3]=='callback-review-pending'])
        source=(ROOT/'SystemInformer/miniinfo.c').read_text(encoding='utf-8-sig')
        self.assertIn('PH_STRINGREF displayPrefix = PhLocalizeStringRef(&hungPrefix);',source)
        self.assertIn('PH_STRINGREF displayPrefix = PhLocalizeStringRef(&terminatedPrefix);',source)
        self.assertIn('node->Title = PhLocalizeStringRef(&Definition->Title);',source)
        self.assertIn('PhSetReference(&getTitleText.Title, PhpMipGroupName(node));', source)
        self.assertIn('return Node->ProcessGroup->ApplicationName;', source)
        self.assertIn('return process->VersionInfo.FileDescription;', source)
        self.assertIn('return process->ProcessName;', source)
        self.assertIn('PhpMipGroupName((PPH_MIP_GROUP_NODE)cell->Node)', source)
        for text in ['System information', 'Processes', 'Threads', 'Commit', 'CPU usage', 'I/O deltas']:
            self.assertIn('PhLocalizeString(L"' + text + '")', source)
            self.assertTrue(resolved_catalog().get(text), text)
        self.assertEqual(source.count('PhConcatStringRef2(&displayPrefix, &getTitleText.Title->sr)'), 2)
        self.assertIn('valueLength = (ULONG)(length / sizeof(WCHAR)) - 1;', source)
        self.assertIn('DrawText(hdc, valueText, valueLength,', source)
        for title in ('Performance', 'Performance overview'):
            self.assertIn(f'PhSetDialogItemText(PhMipWindow, IDC_SECTION, PhLocalizeString(L"{title}"))', source)
            self.assertTrue(resolved_catalog().get(title))
        self.assertIn('DrawText(Dc, buffer, (INT)length,', source)
        self.assertIn('PhAppendFormatStringBuilder(&sb, PhLocalizeString(L"%s (%u processes)")', source)
        for text in ['(Not responding) ','(Terminated) ','Private bytes','Working set','Performance','%s (%u processes)']:
            self.assertTrue(resolved_catalog().get(text),text)

    def test_menu_sources_keep_command_identity_and_localized_search_keys(self):
        from menu_sources import collect
        rows=list(collect())
        self.assertTrue(rows)
        self.assertFalse([r for r in rows if r[3]=='menu-producer-pending'])
        self.assertCountEqual(
            [r[4] for r in rows if r[0]=='plugins/OnlineChecks/main.c' and r[2]=='CreateScanMenuItem'],
            ['L"VirusTotal"', 'L"Hybrid-Analysis"'] * 3,
        )
        self.assertEqual(
            [r[4] for r in rows if r[0]=='SystemInformer/floatingball.c' and r[2]=='PhCreateEMenuItem'],
            ['PhLocalizeString(L"'+text+'")' for text in
             ('Show main window', 'Floating monitor settings', 'Hide floating monitor')],
        )
        source=(ROOT/'SystemInformer/prpgthrd.c').read_text(encoding='utf-8-sig')
        self.assertIn('ID_PRIORITY_TIMECRITICAL, &menuItem, NULL)',source)
        self.assertNotIn('PH_EMENU_FIND_DESCEND, PhLocalizeString(L"&Priority")',source)
        source=(ROOT/'plugins/ExtendedTools/main.c').read_text(encoding='utf-8-sig')
        self.assertIn('candidate->Context == &EtSystemMenuContextTag',source)
        self.assertIn('PhCreateEMenuItem(0, 0, PhLocalizeString(L"&System"), NULL, &EtSystemMenuContextTag)',source)
        self.assertFalse('PhFindEMenuItem(menuInfo->Menu, 0, PhLocalizeString(L"&System")' in source,
                         'The System popup must be selected by its private context, not its translated caption')
        self.assertFalse('PhFindEMenuItem(menuInfo->Menu, 0, L"System"' in source,
                         'The System popup must not depend on the original English caption')
        source=(ROOT/'plugins/ExtendedTools/disktab.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhModifyEMenuItem(item, PH_EMENU_MODIFY_TEXT, 0,',source)
        self.assertIn('(PWSTR)PhLocalizeString(L"Process Properties")',source)

    def test_native_tab_caption_getter_retries_and_keeps_actual_length(self):
        source=(ROOT/'phlib/include/guisup.h').read_text(encoding='utf-8-sig')
        start=source.index('FORCEINLINE PPH_STRING PhGetTabControlItemText(')
        end=source.index('\n}',start)
        body=source[start:end]
        self.assertIn('item.cchTextMax = capacity + 1;',body)
        self.assertIn('if (length < capacity)',body)
        self.assertIn('capacity *= 2;',body)
        self.assertIn('text->Length = length * sizeof(WCHAR);',body)
        theme=(ROOT/'phlib/theme.c').read_text(encoding='utf-8-sig')
        start=theme.index('VOID ThemeWindowRenderTabControl(\n',theme.index('VOID PhInitializeThemeWindowProgressBar('))
        end=theme.index('LRESULT CALLBACK PhpThemeWindowTabControlWndSubclassProc(',start)
        self.assertEqual(theme[start:end].count('PhGetTabControlItemText('),3)
        self.assertNotIn('tabHeaderText',theme[start:end])

    def test_combo_static_labels_and_original_readers_are_separate(self):
        from combo_labels import entries as combo_entries
        from combo_sources import collect
        from localize import preserved
        values=resolved_catalog()
        entries=list(combo_entries())
        self.assertEqual(len(entries),111)
        for _,_,_,text in entries:
            self.assertTrue(values.get(text) or preserved(text),text)
        rows=list(collect())
        self.assertEqual(len(rows),87)  # Includes Explorer in the theme selector.
        self.assertEqual(sum(row[4]=='AtClientConfigs[i].Name' for row in rows),1)
        self.assertFalse([row for row in rows if row[3]=='caption-and-reader-review-pending'])
        self.assertEqual(sum(row[3]=='localized-original-identity' for row in rows),38)
        self.assertEqual(values['Auto'],values['Automatic'])
        helper=(ROOT/'phlib/include/guisup.h').read_text(encoding='utf-8-sig')
        self.assertIn('ComboBox_SetItemData(WindowHandle, index, (LPARAM)OriginalString)',helper)
        self.assertIn('ComboBox_DeleteString(WindowHandle, index);',helper)
        self.assertIn('return PhCreateString(original);',helper)
        self.assertIn('return PhGetWindowText(WindowHandle);',helper)
        self.assertIn('PhEqualStringZ(original, OriginalString, TRUE)',helper)
        for relative in ['SystemInformer/hidnproc.c','SystemInformer/runas.c','SystemInformer/sessmsg.c',
                'SystemInformer/srvcr.c','SystemInformer/srvprp.c','plugins/ExtendedServices/other.c',
                'plugins/ExtendedServices/recovery.c','plugins/ExtendedServices/trigger.c','plugins/ToolStatus/options.c',
                'SystemInformer/findobj.c']:
            source=(ROOT/relative).read_text(encoding='utf-8-sig')
            self.assertIn('PhGetComboBoxOriginalString(',source,relative)
            self.assertIn('PhAddComboBox',source,relative)
        source=(ROOT/'phlib/svcsup.c').read_text(encoding='utf-8-sig')
        self.assertNotIn('PhLocalize',source,'Public service parsers and original tables must remain unchanged')
        source=(ROOT/'plugins/ExtendedServices/trigger.c').read_text(encoding='utf-8-sig')
        self.assertIn('ComboBox_AddString(subTypeComboBox, entries[i].PublisherName->Buffer)',source)
        self.assertNotIn('PhAddComboBoxStringForDisplay(subTypeComboBox, entries[i].PublisherName',source)
        self.assertIn('typeString = PH_AUTO(PhGetComboBoxOriginalString(GetDlgItem(WindowHandle, IDC_TYPE)));',source)
        self.assertIn('subTypeString = PH_AUTO(PhGetComboBoxOriginalString(GetDlgItem(WindowHandle, IDC_SUBTYPE)));',source)
        self.assertEqual([r[3] for r in rows if r[4]=='AtClientConfigs[i].Name'],['product-name-preserved'])
        source=(ROOT/'plugins/AgentTools/options.c').read_text(encoding='utf-8-sig')
        clients=source.split('AtClientConfigs[] =',1)[1].split('};',1)[0]
        self.assertEqual(re.findall(r'\{\s*L"([^"]+)",\s*AtSnippet',clients),[
            'Claude Code','Codex CLI','Gemini CLI','Google Antigravity','GitHub Copilot CLI',
            'VS Code','Cursor','Windsurf','Claude Desktop','OpenCode','Pi','Oh-My-Pi (omp)',
            'Hermes Agent','OpenClaw'])
        self.assertIn('target = ComboBox_GetCurSel(GetDlgItem(WindowHandle, IDC_CONFIG_TARGET));',source)
        self.assertIn('if (target < 0 || (ULONG)target >= RTL_NUMBER_OF(AtClientConfigs))',source)
        self.assertIn('config = &AtClientConfigs[target];',source)
        self.assertEqual([r[3] for r in entries if r[2]=='PhpGseFillNames'],['None','Solid','Translucent','Gradient'])

    def test_numeric_combo_labels_keep_numeric_settings_and_raw_values(self):
        from combo_sources import collect
        rows=list(collect())
        self.assertTrue(rows)
        self.assertFalse([r for r in rows if r[3]=='caption-and-reader-review-pending'])
        self.assertEqual(sum(r[3]=='language-autonym-preserved' for r in rows),4)
        self.assertEqual(sum(r[3]=='raw-object-type-identifier' for r in rows),1)
        source=(ROOT/'SystemInformer/options.c').read_text(encoding='utf-8-sig')
        for name in ['Automatic','Light','Dark','Custom','Explorer']:
            self.assertIn('PhLocalizeStringContext(L"theme-mode", L"'+name+'")',source)
        self.assertIn('mode = ComboBox_GetCurSel(GetDlgItem(hwndDlg, IDC_THEMEMODE));',source)
        self.assertIn('PhSetIntegerSetting(SETTING_THEME_MODE, mode);',source)
        source=(ROOT/'plugins/Updater/options.c').read_text(encoding='utf-8-sig')
        for name in ['1 day','1 week','1 month']:
            self.assertIn('PhLocalizeStringContext(L"update-interval", L"'+name+'")',source)
        self.assertIn('switch (ComboBox_GetCurSel(GET_WM_COMMAND_HWND(wParam, lParam)))',source)
        for value in [1,7,30]:
            self.assertIn('updateInterval = '+str(value)+';',source)
        self.assertIn('PhSetIntegerSetting(SETTING_NAME_UPDATE_INTERVAL, updateInterval);',source)
        for relative in ['SystemInformer/options.c','tools/peview/options.c']:
            source=(ROOT/relative).read_text(encoding='utf-8-sig')
            self.assertIn('== 1 ? PH_LANGUAGE_CHINESE_SIMPLIFIED : PH_LANGUAGE_ENGLISH;',source)
            self.assertIn('PhSetIntegerSetting(SETTING_INTERFACE_LANGUAGE, language);',source)
        pe=(ROOT/'tools/peview/options.c').read_text(encoding='utf-8-sig')
        self.assertEqual([r[4] for r in rows if r[0]=='tools/peview/options.c' and r[3]=='localized-caption'],
                         ['PhLocalizeString(L"'+name+'")' for name in ['Automatic','Light','Dark']])
        self.assertIn('ComboBox_SetCurSel(Context->ThemeModeHandle, PhGetIntegerSetting(L"PvThemeMode"));',pe)
        self.assertIn('themeMode = ComboBox_GetCurSel(Context->ThemeModeHandle);',pe)
        self.assertIn('PhSetIntegerSetting(L"PvThemeMode", themeMode);',pe)
        graph=(ROOT/'SystemInformer/graphstyledlg.c').read_text(encoding='utf-8-sig')
        self.assertEqual([r[3] for r in rows if r[0]=='SystemInformer/graphstyledlg.c'],['localized-numeric-selection'])
        self.assertIn('PhpGseFillOrder[] = { PhGraphFillNone, PhGraphFillSolid, PhGraphFillTranslucent, PhGraphFillGradient }',graph)
        self.assertIn('if (PhpGseFillOrder[i] == style->Fill)',graph)
        self.assertIn('index = ComboBox_GetCurSel(GetDlgItem(hwndDlg, IDC_GSE_FILL));',graph)
        self.assertIn('context->Style.Fill = PhpGseFillOrder[index];',graph)

    def test_graph_and_status_producers_require_current_reviewed_sources(self):
        from graph_text_sources import collect,review_valid
        rows=list(collect())
        self.assertTrue(rows)
        self.assertFalse([r for r in rows if r[4]=='producer-review-pending'])
        self.assertEqual(sum(r[3]=='statusbar' for r in rows),2)
        self.assertEqual(sum(r[4]=='counted-forwarder' for r in rows),2)
        reviews=json.loads((ROOT/'localization/graph-text-reviews.json').read_text(encoding='utf-8'))
        for relative,review in reviews.items():
            source=(ROOT/relative).read_text(encoding='utf-8-sig')
            self.assertTrue(review_valid(source,review),relative)
            self.assertFalse(review_valid(source+'\n',review),relative)
            if review.get('dependencies'):
                bad=dict(review,dependencies={name:'0'*64 for name in review['dependencies']})
                self.assertFalse(review_valid(source,bad),relative)

    def test_hardware_gpu_engine_cache_preserves_driver_names_and_engine_ids(self):
        from localize import context_catalog
        source=(ROOT/'plugins/HardwareDevices/graphics.c').read_text(encoding='utf-8-sig')
        start=source.index('PPH_STRING GraphicsGetNodeEngineTypeString(')
        end=source.index('\n}',start)
        body=source[start:end]
        self.assertIn('PhBeginInitOnce(&initOnce)',body)
        self.assertIn('PhEndInitOnce(&initOnce)',body)
        self.assertIn('const D3DKMT_NODEMETADATA* NodeMetaData', body)
        self.assertIn('switch (NodeMetaData->NodeData.EngineType)', body)
        self.assertRegex(body, r'case DXGK_ENGINE_TYPE_OTHER:\s*return PhCreateString\(NodeMetaData->NodeData.FriendlyName\);')
        self.assertRegex(body, r'case DXGK_ENGINE_TYPE_3D:\s*return PhReferenceObject\(name3D\);')
        self.assertIn('name3D = PhCreateString2(&name3DString);',body)
        for variable,label in [('Decode','Video Decode'),('Encode','Video Encode'),('Processing','Video Processing'),
                ('Assembly','Scene Assembly'),('Copy','Copy'),('Overlay','Overlay'),('Crypto','Crypto')]:
            self.assertIn('PhLocalizeStringContext(L"gpu-engine", name'+variable+'String.Buffer)',body)
            self.assertIn(f'name{variable}String = PH_STRINGREF_INIT(L"{label}");', body)
            engine_id = label.upper().replace(' ', '_')
            self.assertRegex(body, rf'case DXGK_ENGINE_TYPE_{engine_id}:\s*return PhReferenceObject\({variable.lower()}\);')
            self.assertTrue(context_catalog()['gpu-engine'].get(label),label)
        self.assertIn('case DXGK_ENGINE_TYPE_OTHER:',body)
        self.assertIn('case DXGK_ENGINE_TYPE_3D:',body)

    def test_security_editor_labels_preserve_raw_access_tables_and_masks(self):
        from access_strings import entries as access_entries
        from localize import context_catalog
        rows=list(access_entries())
        self.assertEqual(len(rows),423)
        context=context_catalog()['security-access']
        self.assertEqual(len({row[2] for row in rows}),208)
        for _,_,name,_ in rows:
            self.assertTrue(context.get(name),name)
        raw=(ROOT/'phlib/secdata.c').read_text(encoding='utf-8-sig')
        # Original immutable tables and raw formatter remain English; GUI uses
        # a dedicated wrapper over exactly the same numeric matching logic.
        self.assertNotIn('PhLocalize',raw[:raw.index('static PPH_STRING PhpGetAccessString(')])
        self.assertIn('return PhpGetAccessString(Access, AccessEntries, NumberOfAccessEntries, FALSE);',raw)
        self.assertIn('return PhpGetAccessString(Access, AccessEntries, NumberOfAccessEntries, TRUE);',raw)
        source=(ROOT/'phlib/secedit.c').read_text(encoding='utf-8-sig')
        self.assertIn('IS_INTRESOURCE(info->AccessEntriesArray[i].Name)',source)
        self.assertIn('PhLocalizeStringContext(L"security-access", info->AccessEntriesArray[i].Name)',source)
        self.assertIn('info->AccessEntries[i].mask = info->AccessEntriesArray[i].Access;',source)
        self.assertIn('*InheritTypes = this->InheritTypes;',source)
        self.assertNotIn('static const SI_INHERIT_TYPE inheritTypes[]',source)
        for name in ['This namespace only','This namespace and subnamespaces','Subnamespaces only',
                     'This folder only','This folder, subfolders and files','Subfolders and files only']:
            self.assertIn('PhLocalizeString(L"'+name+'")',source)
            self.assertTrue(resolved_catalog().get(name))
        self.assertIn('info->InheritTypes[1].dwFlags = CONTAINER_INHERIT_ACE;',source)
        self.assertIn('info->InheritTypes[2].dwFlags = INHERIT_ONLY_ACE | CONTAINER_INHERIT_ACE;',source)

    def test_custom_tab_caption_sources_keep_original_page_identity(self):
        from tab_sources import collect
        rows=list(collect())
        self.assertTrue(rows)
        self.assertFalse([r for r in rows if r[3]=='tab-producer-pending'])
        source=(ROOT/'SystemInformer/mainwnd.c').read_text(encoding='utf-8-sig')
        self.assertIn('page->Name = Template->Name;',source)
        self.assertIn('item.Text = (PWSTR)PhLocalizeString(name->Buffer);',source)
        self.assertIn('PhEqualStringRef(&page->Name, Name, TRUE)',source)
        source=(ROOT/'phlib/controls/propwnd.c').read_text(encoding='utf-8-sig')
        self.assertIn('item.Text = (PWSTR)PhLocalizeString(page->Name);',source)
        self.assertIn('page->Id = PhCreateString(Descriptor->Id ? Descriptor->Id : Descriptor->Name);',source)
        source=(ROOT/'phlib/tabnew.c').read_text(encoding='utf-8-sig')
        self.assertIn('item->Text = PhCreateString(InsertItem->Text);',source)
        self.assertEqual(source.count('(Item->Text->Length / sizeof(WCHAR))'),2)

    def test_group_heading_sources_and_recent_ids(self):
        from group_sources import collect
        rows=list(collect())
        self.assertTrue(rows)
        self.assertFalse([r for r in rows if r[3]=='heading-producer-pending'])
        source=(ROOT/'tools/peview/start.c').read_text(encoding='utf-8-sig')
        self.assertIn('case PV_RECENT_GROUP_TODAY:',source)
        self.assertIn('return PhLocalizeString(L"Today");',source)

    def test_acpi_display_preserves_signatures_oem_and_numeric_data(self):
        from acpi_strings import entries as acpi_entries,TECHNICAL
        values=resolved_catalog()
        for _,_,text in acpi_entries():
            self.assertTrue(values.get(text) or text in TECHNICAL,text)
        source=(ROOT/'plugins/ExtendedTools/acpitable.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhAddListViewGroup(Context->ListViewHandle, group, PhLocalizeString(Name))',source)
        self.assertIn('PhSetListViewSubItem(Context->ListViewHandle, index, 1, Value)',source)
        self.assertIn('return PhConvertUtf8ToUtf16(ansi);',source)
        self.assertIn('Value ? L"true" : L"false"',source)
    def test_choice_value_sources_preserve_identifiers_and_user_input(self):
        from choice_sources import collect
        rows=list(collect())
        self.assertEqual(len(rows),13)
        self.assertEqual(sum(r[3]=='raw-editable-values' for r in rows),10)
        self.assertEqual(sum(r[3]=='raw-password-values' for r in rows),1)
        self.assertFalse([r for r in rows if r[3]=='choice-producer-pending'])
        self.assertEqual(sum(r[3]=='raw-privilege-identifiers' for r in rows),1)
        self.assertEqual(sum(r[3]=='raw-desktop-names' for r in rows),1)
        # Window Explorer replaced its three editable DPI prompts with a slider.
        source=(ROOT/'plugins/WindowExplorer/wnddlg.c').read_text(encoding='utf-8-sig')
        self.assertEqual(source.count('WeShowWindowDpiDialog('),3)
        slider=(ROOT/'plugins/WindowExplorer/utils.c').read_text(encoding='utf-8-sig')
        self.assertIn('LONG dpi = (LONG)WepSupportedDpiValues[position];',slider)

    def test_file_filter_descriptions_preserve_patterns_and_input_structures(self):
        from filter_strings import entries as filter_entries
        values=resolved_catalog()
        rows=list(filter_entries())
        self.assertEqual(len(rows),61)
        for file,line,name,pattern in rows:
            target=values.get(name,'')
            self.assertTrue(target,(file,line,name))
            self.assertEqual(re.findall(r'\*\.[\w*]+',name), re.findall(r'\*\.[\w*]+',target))
        source=(ROOT/'phlib/util.c').read_text(encoding='utf-8-sig')
        start=source.index('VOID PhSetFileDialogFilter(')
        end=source.index('\n}',start)
        body=source[start:end]
        self.assertIn('PhLocalizeString(Filters[i].Name)',body)
        self.assertIn('PhAppendStringBuilder2(&builder, Filters[i].Filter)',body)
        self.assertNotRegex(body,r'Filters\[i\]\.(?:Name|Filter)\s*=')
        self.assertIn('if (SUCCEEDED(result))',body)
        free=source[source.index('VOID PhFreeFileDialog('):]
        free=free[:free.index('\n}')]
        self.assertLess(free.index('IFileDialog_Release('),free.index('PhClearReference(&fileDialog->FilterText)'))

    def test_column_caption_source_inventory_separates_layout_and_plugin_inputs(self):
        from column_sources import collect
        rows=list(collect())
        self.assertFalse([r for r in rows if r[3] in {'variable-producer-pending','literal-preserved-or-review'}])
        layout_sources = [r[0] for r in rows if r[3] == 'layout-only']
        self.assertEqual(len(layout_sources), 14)
        for relative in ('SystemInformer/appgroup.c', 'SystemInformer/miniinfo.c',
                         'SystemInformer/proctree.c', 'plugins/ExtendedTools/treeext.c'):
            self.assertIn(relative, layout_sources)
        self.assertTrue(any(r[3]=='table-lookup' for r in rows))
        self.assertTrue(any(r[3]=='forwarded-display-copy' for r in rows))

    def test_graph_axis_callback_reviews_match_current_definitions(self):
        from graph_axes import collect
        rows=list(collect())
        self.assertTrue(rows)
        self.assertEqual(len({r[2] for r in rows}),15)
        self.assertIn(('SystemInformer/graphstyledlg.c', 'PhpGsLabelYFunction'), {(r[0], r[2]) for r in rows})
        self.assertTrue(all(r[3]=='reviewed-numeric-units' for r in rows))

    def test_device_column_labels_preserve_property_identity(self):
        from device_strings import entries as device_entries
        labels = list(device_entries())
        self.assertEqual(len(labels), 224)
        values = resolved_catalog()
        for _, _, _, english in labels:
            self.assertTrue(values.get(english), english)
        tree = (ROOT / 'plugins/HardwareDevices/devicetree.c').read_text(encoding='utf-8-sig')
        properties = (ROOT / 'plugins/HardwareDevices/deviceprops.c').read_text(encoding='utf-8-sig')
        self.assertIn('entry->PropClass,', tree)
        self.assertIn('PhLocalizeString(entry->ColumnName),', tree)
        self.assertIn('name = PhLocalizeString(DeviceItemPropertyTable[propClass].ColumnName);', properties)
        self.assertIn('PhLocalizeString(entry->ColumnName), NULL);', properties)
        self.assertIn('valueString = PhGetDevicePropertyStringForDisplay(Context->DeviceItem, propClass);', properties)

    def test_device_power_display_does_not_change_shared_model(self):
        source = (ROOT / 'SystemInformer/devprv.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhpDevSysPowerPowerDataString((PCM_POWER_DATA)Property->Binary.Buffer, FALSE)', source)
        self.assertIn('PhpDevSysPowerPowerDataString((PCM_POWER_DATA)property->Binary.Buffer, TRUE)', source)
        self.assertIn('property->Binary.Size >= sizeof(CM_POWER_DATA)', source)
        self.assertIn('memcpy(displayCapabilities, pdCap, sizeof(pdCap))', source)
        self.assertIn('displayCapabilities[i].ShortName = PhLocalizeString(displayCapabilities[i].ShortName)', source)
        tree = (ROOT / 'plugins/HardwareDevices/devicetree.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhClearReference(&node->DisplayText[j]);', tree)
        self.assertIn('DeviceTreeGetDisplayText(node, getCellText->Id)', tree)
        self.assertIn('ToolStatusInterface->WordMatch(&displayText->sr)', tree)

    def test_dia_display_preserves_raw_sdk_and_symbol_identity(self):
        source = (ROOT / 'phlib/symprv.c').read_text(encoding='utf-8-sig')
        self.assertIn('return PhpGetDiaSymbolExtraInformation(Symbol, FALSE);', source)
        self.assertIn('return PhpGetDiaSymbolInformation(SymbolProvider, Address, SymbolInformation, FALSE);', source)
        self.assertIn('return PhpGetDiaSymbolInformation(SymbolProvider, Address, SymbolInformation, TRUE);', source)
        self.assertIn('symbolInfo.UndecoratedName = PhCreateString(symbolUndecoratedName);', source)
        self.assertIn('PhRemoveEndStringBuilder(&stringBuilder, 2);', source)
        self.assertIn('PhGetDiaSymbolInformationForDisplay(SymbolProvider, Address, &symbolInformation)',
            (ROOT / 'SystemInformer/thrdstk.c').read_text(encoding='utf-8-sig'))

    def test_conditional_ui_formats_preserve_condition_and_data_branches(self):
        from ui_strings import ui_literals
        source = 'future ? PhLocalizeString(L"in %u h") : PhLocalizeString(L"%u h ago")'
        values = list(ui_literals(source, 0))
        self.assertEqual([(r[3], r[4]) for r in values], [('in %u h', True), ('%u h ago', True)])
        source = 'PhFormatString(flag ? L"\\\\Device\\\\%s" : L"%s.dat", name)'
        values = list(arguments(source, {'PhFormatString': {0}}, False))
        self.assertEqual([r[4] for r in values], ['\\Device\\%s', '%s.dat'])
        self.assertFalse(any(r[5] for r in values))
        values = list(ui_literals('a ? L"one" : b ? L"two" : L"three"', 0))
        self.assertEqual([r[3] for r in values], ['one', 'two', 'three'])

    def test_cfg_chinese_summary_omits_english_plural_suffix(self):
        source = (ROOT / 'SystemInformer/memcfg.c').read_text(encoding='utf-8-sig')
        self.assertIn('(count == 1 || PhGetCurrentLanguage() == PH_LANGUAGE_CHINESE_SIMPLIFIED) ? L"" : L"s"', source)
        english = '%s bitmap @ 0x%I64x: claimed %s, committed %s (%lu region%s), uncommitted %s.\r\n'
        target = catalog()[english]
        self.assertIn('%lu 个区域%s', target)

    def test_log_ui_preserves_sdk_text_and_stored_names(self):
        source = (ROOT / 'SystemInformer/log.c').read_text(encoding='utf-8-sig')
        self.assertRegex(source, r'PhFormatLogEntry\([^)]*\)\s*\{\s*return PhpFormatLogEntry\(Entry, FALSE\);')
        self.assertRegex(source, r'PhFormatLogEntryForDisplay\([^)]*\)\s*\{\s*return PhpFormatLogEntry\(Entry, TRUE\);')
        self.assertIn('PhInitFormatSR(&format[0], Entry->Process.Name->sr)', source)
        self.assertIn('PhInitFormatSR(&format[4], Entry->Process.ParentName->sr)', source)
        self.assertIn('return Entry->Message;', source)
        table = source[source.index('static CONST PH_KEY_VALUE_PAIR PhpLogEntryTypePairs[]'):]
        self.assertNotIn('PhLocalizeString(', table)
        window = (ROOT / 'SystemInformer/logwnd.c').read_text(encoding='utf-8-sig')
        self.assertEqual(window.count('PhLocalizeStringRef(PhFormatLogType(entry))'), 2)
        self.assertEqual(window.count('PhFormatLogEntryForDisplay(entry)'), 2)
        filelog = (ROOT / 'plugins/ExtendedNotifications/filelog.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhFormatLogEntry(logEntry)', filelog)

    def test_toast_templates_keep_protocol_and_escape_human_text(self):
        source = (ROOT / 'plugins/Updater/toastmain.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhFormatString_V(PhLocalizeString(EnglishFormat), args)', source)
        self.assertIn('PhEscapeStringForXml(text->Buffer)', source)
        templates = re.findall(r'xml = PhFormatString\((.*?)\n        \);', source, re.S)
        self.assertEqual(len(templates), 4)
        for index, expression in enumerate(templates):
            # Extract the actual C template, leaving action macro values as
            # symbolic stable identifiers. Parse translated text as XML data.
            template_part = expression.split('\n        );')[0].split('\n        titleEsc->Buffer')[0]
            template_part = template_part.split('\n        bodyEsc->Buffer')[0]
            template_part = template_part.split('\n        PhGetStringOrEmpty(versionEsc)')[0]
            tokens = [t.group() for t in TOKEN.finditer(template_part) if t.group().startswith('L"')
                      or t.group() in {'UPDATER_TOAST_ACTION_DOWNLOAD', 'UPDATER_TOAST_ACTION_INSTALL'}]
            template = ''.join(json.loads(t[1:]) if t.startswith('L"') else t for t in tokens)
            expected_slots = [3, 2, 4, 2][index]
            self.assertEqual(template.count('%s'), expected_slots)
            for label in ['English <tag> & "quoted"', '中文 <标签> & "引号"']:
                document = ET.fromstring(template % tuple([escape(label, quote=True)] * expected_slots))
                self.assertEqual(document.tag, 'toast')
                for text in document.findall('./visual/binding/text'):
                    if text.text.startswith('System Informer '):
                        self.assertEqual(text.text, 'System Informer ' + label)
                    else:
                        self.assertEqual(text.text, label)
                for action in document.findall('./actions/action'):
                    self.assertEqual(action.attrib['content'], label)
            if index == 0:
                self.assertIn('arguments="UPDATER_TOAST_ACTION_DOWNLOAD"', template)
            elif index == 1:
                self.assertEqual(document.find('./visual/binding/progress').attrib,
                    {'title': '', 'status': '{progressStatus}', 'value': '{progressValue}',
                     'valueStringOverride': '{progressValueString}'})
            elif index == 2:
                self.assertIn('arguments="UPDATER_TOAST_ACTION_INSTALL"', template)
        self.assertEqual(source.count('arguments=\\"dismiss\\"'), 2)

    def test_agent_confirmation_translates_annotations_only(self):
        source = (ROOT / 'plugins/AgentTools/mcp.c').read_text(encoding='utf-8-sig')
        part = source[source.index('PVOID AtpCreateElicitationParams('):]
        part = part[:part.index('\nBOOLEAN ', 1)] if '\nBOOLEAN ' in part else part
        self.assertIn('AtJsonAddStringZ(confirm, "title", PhLocalizeString(L"Allow"))', part)
        self.assertIn('AtJsonAddStringZ(confirm, "description", PhLocalizeString(', part)
        self.assertIn('PhAddJsonObjectBoolean(confirm, "default", FALSE)', part)
        self.assertIn('PhAddJsonObjectValue(properties, "confirm", confirm)', part)
        self.assertIn('PhAddJsonObject(confirm, "type", "boolean")', part)
        self.assertIn('PhLocalizeStringContext(L"agent-prompt", L" to ")', part)

    def test_format_arguments_and_links(self):
        for source, target in resolved_catalog().items():
            with self.subTest(source=source):
                # Link destinations and embedded examples are data, not translations.
                self.assertEqual(re.findall(r'href="([^"]*)"', source),
                                 re.findall(r'href="([^"]*)"', target))
                self.assertEqual(source.count('\b'), target.count('\b'))
                self.assertEqual(source.count('\r'), target.count('\r'))

    def test_resource_structure_and_nontext_fields(self):
        for path, content in outputs(resolved_catalog()).items():
            if path.suffix != '.rcinc':
                continue
            original = path.with_name(path.name.replace('.zh-CN.rcinc', '.rc'))
            left = list(blocks(original.read_text(encoding='utf-8-sig')))
            right = list(blocks(content))
            self.assertEqual(len(left), len(right), str(original))
            for (_, english), (_, chinese) in zip(left, right):
                self.assertEqual(len(english), len(chinese))
                # IDs, classes, fonts, sizes, styles and all unlocalized fields
                # must survive generation byte-for-byte (apart from newlines).
                for lines in (english, chinese):
                    for i, match, _ in text_tokens(lines):
                        lines[i] = lines[i][:match.start()] + '"<caption>"' + lines[i][match.end():]
                self.assertEqual(english, chinese, str(original))

    def test_mnemonic_and_shortcut_aliases(self):
        values = {'Properties': '属性', 'Open': '打开'}
        self.assertEqual(translate_ui('Prope&rties\bEnter', values), '属性(&R)\bEnter')
        self.assertEqual(translate_ui('&Open...', values), '打开...(&O)')
        self.assertIsNone(translate_ui('External process name', values))

    def test_legacy_line_separators_are_preserved(self):
        values = {'Name: %s\r\nModule: %hs': '名称：%s\r\n模块：%hs'}
        self.assertEqual(translate_ui('Name: %s\r\r\nModule: %hs', values),
                         '名称：%s\r\r\n模块：%hs')

    def test_nested_ui_formats_exclude_protocol_formats(self):
        code = '''PhSetWindowText(hwnd, PhaFormatString(L"Processes: %u", count)->Buffer);
        config.pszContent = PhFormatString(L"Failed: %s", reason)->Buffer;
        packet = PhFormatString(L"protocol=%s", value);
        DrawText(hdc, L"Paused", -1, &rect, flags);'''
        selected = list(arguments(code))
        self.assertEqual([v[4] for v in selected], ['Processes: %u', 'Paused', 'Failed: %s'])
        marked = mark_ranges(code, [(a, b) for _, _, a, b, _, _ in selected])
        self.assertTrue(all(v[5] for v in arguments(marked)))
        self.assertIn('PhFormatString(L"protocol=%s", value)', marked)

    def test_only_literal_ui_arguments_are_selected(self):
        code = r'''// PhSetWindowText(hwnd, L"not code");
        PhCreateEMenuItem(0, id, L"&Open", NULL, NULL);
        PhSetWindowText(hwnd, externalName);
        PhSetStringSetting(L"Name", L"Open");
        PhShowMessage2(hwnd, flags, icon, L"Title", L"Failed %s", name);
        PhSetDialogItemText(hwnd, id, PhLocalizeString(L"Close"));'''
        selected = list(arguments(code))
        self.assertEqual([v[4] for v in selected], ['&Open', 'Title', 'Failed %s', 'Close'])
        self.assertEqual([v[5] for v in selected], [False, False, False, True])

    def test_catalog_is_nonempty_and_utf8(self):
        self.assertGreater(len(catalog()), 500)
        self.assertEqual(catalog()['General'], '常规')

    def test_mixed_call_and_field_edits_preserve_source(self):
        source = '''config.pszMainInstruction = L"General";
        PhSetWindowText(hwnd, L"Close");
        config.pszContent = L"Options";
        PhSetWindowText(hwnd, L"Name");'''
        ranges = [(a, b) for _, _, a, b, _, _ in arguments(source)]
        marked = mark_ranges(source, ranges)
        self.assertEqual(marked.count('PhLocalizeString('), 4)
        self.assertEqual([v[4] for v in arguments(marked)], ['Close', 'Name', 'General', 'Options'])
        self.assertTrue(all(v[5] for v in arguments(marked)))

    def test_counted_ui_fragments_exclude_config_and_count(self):
        code = '''config.pszMainInstruction = PhaConcatStrings (3, L"Do you want to ", action, L"?")->Buffer;
        packet = PhaConcatStrings(2, L"protocol=", identifier);
        PhSetWindowText(hwnd, PhConcatStrings2(L"Unable to ", name)->Buffer);'''
        selected = list(arguments(code))
        self.assertEqual(sorted(v[4] for v in selected), ['?', 'Do you want to ', 'Unable to '])
        changed = mark_ranges(code, [(a, b) for _, _, a, b, _, _ in selected])
        self.assertIn('PhaConcatStrings (3, PhLocalizeString(', changed)
        self.assertIn('packet = PhaConcatStrings(2, L"protocol=", identifier)', changed)

    def test_setting_schema_language_values(self):
        schema = json.loads((ROOT / 'SystemInformer/resources/settings.schema.json').read_text(encoding='utf-8'))
        self.assertEqual(schema['properties']['InterfaceLanguage']['enum'], ['804', '409'])

    def test_floating_monitor_choices_keep_numeric_identity_and_localized_labels(self):
        from combo_labels import TABLES
        from localize import preserved
        header = (ROOT / 'SystemInformer/include/floatingball.h').read_text(encoding='utf-8-sig')
        enum = re.search(r'typedef enum _PH_FLOATINGBALL_METRIC\s*\{(.*?)\}', header, re.S)[1]
        self.assertEqual(re.findall(r'PhFloatingBallMetric\w+', enum), [
            'PhFloatingBallMetricCpu', 'PhFloatingBallMetricMemory', 'PhFloatingBallMetricIoRead',
            'PhFloatingBallMetricIoWrite', 'PhFloatingBallMetricProcesses',
            'PhFloatingBallMetricNone', 'PhFloatingBallMetricMax'])
        self.assertNotIn('=', enum, 'Persisted metric values must keep their sequential numeric identity')
        source = (ROOT / 'SystemInformer/options.c').read_text(encoding='utf-8-sig')
        self.assertEqual(TABLES['SystemInformer/options.c'], ['metricLabels', 'sectionLabels'])
        values = resolved_catalog()
        for table, expected in {
                'metricLabels': ['CPU usage', 'Physical memory usage', 'System I/O read rate',
                                 'System I/O write rate', 'Process count'],
                'sectionLabels': ['CPU', 'Physical memory', 'I/O']}.items():
            body = re.search(r'\b' + table + r'\[\]\s*=\s*\{(.*?)\};', source, re.S)[1]
            labels = [json.loads(token[1:]) for token in re.findall(r'L"(?:[^"\\]|\\.)*"', body)]
            self.assertEqual(labels, expected)
            for label in labels:
                self.assertTrue(values.get(label) or preserved(label), label)
        for control, table in [('PRIMARY', 'metricLabels'), ('SECONDARY', 'metricLabels'),
                               ('RING', 'metricLabels'), ('CLICK_SECTION', 'sectionLabels')]:
            self.assertIn(f'ComboBox_AddString(GetDlgItem(hwndDlg, IDC_FLOATING_{control}), PhLocalizeString({table}[i]));', source)
        self.assertIn('ComboBox_AddString(GetDlgItem(hwndDlg, IDC_FLOATING_SECONDARY), PhLocalizeString(L"Do not show"));', source)
        self.assertNotIn('ComboBox_AddString(GetDlgItem(hwndDlg, IDC_FLOATING_PRIMARY), PhLocalizeString(L"Do not show"));', source)
        self.assertIn('IDC_FLOATING_PRIMARY, PhFloatingBallMetricProcesses, PhFloatingBallMetricCpu', source)
        self.assertIn('IDC_FLOATING_SECONDARY, PhFloatingBallMetricNone, PhFloatingBallMetricMemory', source)
        self.assertIn('selection >= 0 && (ULONG)selection <= Maximum', source)
        self.assertIn('PhOptionsCreateSection(L"Floating monitor", PhInstanceHandle, MAKEINTRESOURCE(IDD_OPTFLOATINGBALL), PhpOptionsFloatingBallDlgProc, NULL);', source)

    def test_floating_monitor_setting_defaults_and_constraints_agree(self):
        header = (ROOT / 'SystemInformer/include/phsettings.h').read_text(encoding='utf-8-sig')
        code = (ROOT / 'SystemInformer/settings.c').read_text(encoding='utf-8-sig')
        source = json.loads((ROOT / 'SystemInformer/resources/settings.schema.json').read_text(encoding='utf-8'))['properties']
        chinese = json.loads((ROOT / 'SystemInformer/resources/settings.schema.zh-CN.json').read_text(encoding='utf-8'))['properties']
        names = dict(re.findall(r'#define\s+(SETTING_FLOATING_BALL_\w+)\s+L"([^"]+)"', header))
        defaults = dict(re.findall(r'PhpAddIntegerSetting\((SETTING_FLOATING_BALL_\w+), L"([^"]+)"\)', code))
        size_setting = 'SETTING_FLOATING_BALL_INFO_WINDOW_SIZE'
        window_size = source[names[size_setting]]['default']
        self.assertEqual(window_size, '@96|368,384')
        self.assertIn(f'PhpAddScalableIntegerPairSetting({size_setting}, L"{window_size}")', code)
        choices = {'PRIMARY_METRIC': (0, 4), 'SECONDARY_METRIC': (1, 5), 'RING_METRIC': (0, 1),
                   'CLICK_SECTION': (0, 2), 'DOCK_EDGE': (0, 4)}
        for suffix, (default, maximum) in choices.items():
            with self.subTest(setting=suffix):
                key = names['SETTING_FLOATING_BALL_' + suffix]
                prop = source[key]
                self.assertEqual(int(defaults['SETTING_FLOATING_BALL_' + suffix], 16), default)
                self.assertEqual(int(prop['default'], 16), default)
                string = next(item for item in prop['anyOf'] if item['type'] == 'string')
                number = next(item for item in prop['anyOf'] if item['type'] == 'integer')
                self.assertEqual([int(value, 16) for value in string['enum']], list(range(maximum + 1)))
                self.assertEqual((number['minimum'], number['maximum']), (0, maximum))
        for suffix, default, minimum, maximum in [('SIZE', 84, 56, 84), ('OPACITY', 100, 40, 100)]:
            key = names['SETTING_FLOATING_BALL_' + suffix]
            prop = source[key]
            self.assertEqual(int(defaults['SETTING_FLOATING_BALL_' + suffix], 16), default)
            self.assertEqual(int(prop['default'], 16), default)
            number = next(item for item in prop['anyOf'] if item['type'] == 'integer')
            self.assertEqual((number['minimum'], number['maximum']), (minimum, maximum))
        size_header = (ROOT / 'SystemInformer/include/floatingball.h').read_text(encoding='utf-8-sig')
        sizes = dict(re.findall(r'#define\s+PH_FLOATING_BALL_(MIN|MAX|DEFAULT)_SIZE\s+(\d+)', size_header))
        self.assertEqual(sizes, {'MIN': '56', 'MAX': '84', 'DEFAULT': '84'})
        for key in names.values():
            self.assertEqual({k: v for k, v in source[key].items() if k != 'description'},
                             {k: v for k, v in chinese[key].items() if k != 'description'}, key)
            self.assertRegex(chinese[key]['description'], r'[\u4e00-\u9fff]', key)
        options = (ROOT / 'SystemInformer/options.c').read_text(encoding='utf-8-sig')
        callback = re.search(r'static NTSTATUS NTAPI PhpOptionsNotifyChangeCallback\([^;]+?\)\s*\{(.*?)\n\}', options, re.S)[1]
        self.assertLess(callback.index('PhUpdateCachedSettings();'), callback.index('PhApplyFloatingBallSettings();'))
        self.assertLess(callback.index('PhApplyFloatingBallSettings();'), callback.index('SystemInformer_SaveAllSettings();'))

    def test_floating_monitor_bilingual_dialog_keeps_controls_and_unsorted_choices(self):
        pages = []
        for name in ['SystemInformer.rc', 'SystemInformer.zh-CN.rcinc']:
            source = (ROOT / 'SystemInformer' / name).read_text(encoding='utf-8-sig')
            page = next(lines for _, lines in blocks(source) if lines[0].startswith('IDD_OPTFLOATINGBALL DIALOGEX'))
            pages.append(page)
        english, chinese = pages
        english_text = list(text_tokens(english))
        chinese_text = list(text_tokens(chinese))
        self.assertEqual(len(english_text), len(chinese_text))
        values = resolved_catalog()
        for (index, match, caption), (zh_index, zh_match, translated) in zip(english_text, chinese_text):
            self.assertEqual(index, zh_index)
            self.assertEqual(translated, translate_ui(caption, values) or caption)
            english[index] = english[index][:match.start()] + '"<caption>"' + english[index][match.end():]
            chinese[index] = chinese[index][:zh_match.start()] + '"<caption>"' + chinese[index][zh_match.end():]
        self.assertEqual(english, chinese, 'Translation must preserve control IDs, sizes and styles')
        page = ''.join(english)
        for control in ['PRIMARY', 'SECONDARY', 'RING', 'CLICK_SECTION']:
            line = next(line for line in english if re.match(r'\s*COMBOBOX\s+IDC_FLOATING_' + control + r'\b', line))
            self.assertIn('CBS_DROPDOWNLIST', line)
            self.assertNotIn('CBS_SORT', line, 'Alphabetic sorting would change the persisted metric value')
        resource_header = (ROOT / 'SystemInformer/resource.h').read_text(encoding='utf-8-sig')
        ids = dict(re.findall(r'#define\s+((?:IDC_FLOATING_\w+|IDD_OPTFLOATINGBALL))\s+(\d+)', resource_header))
        used = set(re.findall(r'\bIDC_FLOATING_\w+', page)) | {'IDD_OPTFLOATINGBALL'}
        self.assertEqual(used, set(ids))
        self.assertEqual(len(ids), len(set(ids.values())), 'Floating monitor control IDs must remain distinct')
        options = (ROOT / 'SystemInformer/options.c').read_text(encoding='utf-8-sig')
        size_header = (ROOT / 'SystemInformer/include/floatingball.h').read_text(encoding='utf-8-sig')
        for name, value in re.findall(r'#define\s+(PH_FLOATING_BALL_\w+_SIZE)\s+(\d+)', size_header):
            options = re.sub(r'\b' + name + r'\b', value, options)
        self.assertIn('Size (56-84):', [caption for _, _, caption in english_text])
        self.assertIn('IDC_FLOATING_SIZE,"msctls_trackbar32"', page)
        self.assertIn('IDC_FLOATING_SIZE_VALUE,', page)
        self.assertIn('IDC_FLOATING_OPACITY_SPIN,"msctls_updown32"', page)
        options = ' '.join(options.split())
        self.assertIn('IDC_FLOATING_SIZE, TBM_SETRANGE, TRUE, MAKELONG(56, 84)', options)
        self.assertIn('value = min(max(PhGetIntegerSetting(SETTING_FLOATING_BALL_SIZE), 56), 84);', options)
        self.assertIn('IDC_FLOATING_SIZE, TBM_SETPOS, TRUE, value', options)
        self.assertIn('IDC_FLOATING_SIZE, TBM_GETPOS, 0, 0', options)
        self.assertIn('return (ULONG)min(max(value, 56), 84);', options)
        self.assertIn('PhpUpdateFloatingBallSizeLabel(hwndDlg, value); PhPreviewFloatingBallSize(value);', options)
        self.assertIn('PhSetIntegerSetting(SETTING_FLOATING_BALL_SIZE, PhpFloatingBallSliderValue(hwndDlg));', options)
        self.assertIn('IDC_FLOATING_OPACITY_SPIN, UDM_SETRANGE32, 40, 100', options)
        self.assertIn('PhSetIntegerSetting(SETTING_FLOATING_BALL_OPACITY, '
                      'PhpFloatingBallNumericValue(hwndDlg, IDC_FLOATING_OPACITY, 40, 100, 100));', options)

    def test_reviewed_static_tables_have_exact_catalog_keys(self):
        from localize import context_catalog
        translations = catalog()
        for path, line, table, value in entries():
            with self.subTest(file=str(path), line=line, table=table):
                self.assertIn(value, context_catalog()[table[:-len('/context')]] if table.endswith('/context') else translations)

    def test_socket_display_preserves_raw_sdk_and_queries(self):
        source = (ROOT / 'phlib/nativesocket.c').read_text(encoding='utf-8-sig')
        self.assertIn('return PhpAfdFormatSharedInfoFlags(SharedInfo, FALSE);', source)
        self.assertIn('return PhpAfdFormatSharedInfoFlags(SharedInfo, TRUE);', source)
        self.assertIn('return PhpAfdFormatInterfaceOption(Interface, FALSE);', source)
        self.assertIn('return PhpAfdFormatInterfaceOption(Interface, TRUE);', source)
        page = (ROOT / 'SystemInformer/ntobjprp.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhEqualString(English, fallback, FALSE)', page)
        self.assertIn('PhCallPhAfdQuerySocketAddressInfoWithTimeout(socketHandle, &addressInfo)', page)
        self.assertEqual(len(re.findall(r'itemString = PhpSocketDisplayEnum\(PhAfdFormat', page)),8)
        self.assertNotIn('PhpSocketDisplayEnum(PhAfdFormatAddress(', page)

    def test_options_and_pe_section_titles_keep_original_identity(self):
        from section_sources import collect
        rows=list(collect())
        self.assertFalse([r for r in rows if r[3]=='section-title-pending'])
        self.assertTrue(any(r[4]=='Agent Tools - Agents' and r[3]=='localized-title-stable-name' for r in rows))
        self.assertTrue(any(r[4]=='Load Config' and r[3]=='localized-title-stable-name' for r in rows))
        self.assertTrue(any(r[4]=='GetProcAddress' and r[3]=='technical-title' for r in rows))
        source=(ROOT/'SystemInformer/options.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhLocalizeStringContext(L"options-section", Text)',source)
        self.assertIn('PhInitializeStringRefLongHint(&section->Name, Name)',source)
        self.assertEqual(len(rows),68)
        for name in ('Advanced', 'External tools'):
            self.assertTrue(any(r[0] == 'SystemInformer/options.c' and r[4] == name and
                                r[3] == 'localized-title-stable-name' and r[5] != name for r in rows))
        self.assertTrue(any(r[4]=='DVRT' and r[3]=='localized-title-stable-name' and r[5]!=r[4] for r in rows))
        pe=(ROOT/'tools/peview/peprpwnd.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhInitializeStringRefLongHint(&section->Name, Name)',pe)
        self.assertIn('insert.item.pszText = (PWSTR)PhLocalizeString(Text);',pe)
        self.assertIn('legacyDvrtName = PH_STRINGREF_INIT(L"Dynamic Relocations")',pe)
        self.assertIn('dvrtName = PH_STRINGREF_INIT(L"DVRT")',pe)
        self.assertIn('PhEqualStringRef(&startPage->sr, &legacyDvrtName, TRUE) ? &dvrtName : &startPage->sr',pe)

    def test_friendly_socket_formatter_reuses_the_captured_address(self):
        source=(ROOT/'phlib/nativesocket.c').read_text(encoding='utf-8-sig')
        self.assertIn('return PhpAfdFormatSocketBestName(AddressInfo, FALSE);',source)
        self.assertIn('return PhpAfdFormatSocketBestName(AddressInfo, TRUE);',source)
        start=source.index('static PPH_STRING PhpAfdFormatSocketBestName(')
        end=source.index('\n}',start)
        self.assertNotIn('PhAfdQuery',source[start:end])
        raw=(ROOT/'phlib/hndlinfo.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhAfdFormatSocketBestName(&addressInfo)',raw)
        self.assertIn('PhAfdFormatSocketBestNameForDisplay(&addressInfo)',raw)
        self.assertEqual(raw.count('PhCallPhAfdQuerySocketAddressInfoWithTimeout(dupHandle, &addressInfo)'),1)

    def test_ui_argument_parser_stops_after_final_literal(self):
        # The rest of the file must not be traversed as more arguments after
        # a literal overwrites the loop's local value variable.
        source = 'PhSetWindowText(window, L"caption"); PhFormatString(L"data path");'
        values=list(arguments(source, {'PhSetWindowText': {1}}, False))
        self.assertEqual([(r[4],r[2],r[3]) for r in values], [('caption',source.index('L"caption"'),source.index('L"caption"')+len('L"caption"'))])
        values=list(arguments('PhConcatStrings(1, L"only"); PPH_STRING data = PhaFormatString(L"machine"), other;', {'PhConcatStrings':set(range(1,17))},False))
        self.assertEqual([r[4] for r in values],['only'])

    def test_device_flag_context_preserves_numeric_flags_and_sdk_output(self):
        from localize import context_catalog
        self.assertEqual(context_catalog()['device-flags']['Disabled'], '可禁用')
        self.assertNotEqual(context_catalog()['device-flags']['Disabled'], catalog()['Disabled'])
        source = (ROOT / 'SystemInformer/devprv.c').read_text(encoding='utf-8-sig')
        self.assertIn('PH_DEVICE_FLAG(DN_DISABLEABLE, L"Disabled")', source)
        self.assertIn('Property->AsString = PhpFormatDeviceFlags(PropertyKey, Property->UInt32, FALSE)', source)
        self.assertIn('return PhpFormatDeviceFlags(flagKey, property->UInt32, TRUE);', source)
        self.assertIn('PhAllocateCopy(entries, count * sizeof(PH_ACCESS_ENTRY))', source)
        self.assertNotIn('displayEntries[i].Name =', source)

    def test_translated_draw_literals_use_runtime_length(self):
        # The translated buffer may be shorter than its English key. Passing an
        # English sizeof/count can read beyond it, even when text is clipped.
        from drawn_strings import collect
        for relative, line, api, state, expression, *_ in collect():
            if state != 'literal-connected':
                continue
            source = (ROOT / relative).read_text(encoding='utf-8-sig')
            offset = sum(len(s) for s in source.splitlines(keepends=True)[:line - 1])
            start = source.index(expression, offset)
            following = source[start + len(expression):].lstrip()
            self.assertTrue(following.startswith(',\n') or following.startswith(','))
            self.assertRegex(following, r'^,\s*-1\s*,', f'{relative}:{line}: {api}')

    def test_lookup_calls_have_one_balanced_argument(self):
        for path in source_files():
            source = path.read_text(encoding='utf-8-sig')
            if 'PhLocalizeString(' not in source:
                continue
            tokens = [t for t in TOKEN.finditer(source)
                      if not t.group().isspace() and not t.group().startswith(('//', '/*'))]
            for i, token in enumerate(tokens[:-1]):
                if token.group() != 'PhLocalizeString' or tokens[i + 1].group() != '(':
                    continue
                depth = 0
                arguments_count = 1
                closed = False
                for value in tokens[i + 2:]:
                    item = value.group()
                    if item == ')' and depth == 0:
                        closed = True
                        break
                    if item == ',' and depth == 0:
                        arguments_count += 1
                    if item in {'(', '[', '{'}:
                        depth += 1
                    elif item in {')', ']', '}'}:
                        depth -= 1
                where = f'{path.relative_to(ROOT)}:{source.count(chr(10), 0, token.start()) + 1}'
                self.assertTrue(closed, where)
                self.assertEqual(arguments_count, 1, where)

    def test_pe_annotations_preserve_delimiters_used_by_consumers(self):
        from localize import validate_segment_delimiters
        with self.assertRaisesRegex(ValueError, 'ASCII slice delimiter'):
            validate_segment_delimiters('%s (%s ago)', '%s（%s前）')
        from composed_strings import collect
        for relative, line, api, state, context, english, chinese in collect():
            if relative not in {'tools/peview/peprp.c', 'tools/peview/ldprp.c'} or not chinese:
                continue
            if english.endswith(', '):
                self.assertTrue(chinese.endswith(', '), f'{relative}:{line}')
            # The colored timestamp/PDB cells split into slices at ASCII
            # parentheses, and reproducible-build hashes end at an ASCII space.
            if api == 'PhFormatString' and ('deterministic' in english or 'ago)' in english):
                self.assertEqual(english.count('('), chinese.count('('))
                self.assertEqual(english.count(')'), chinese.count(')'))

    def test_memory_formatter_separates_ui_and_machine_output(self):
        source = (ROOT / 'SystemInformer/memlist.c').read_text(encoding='utf-8-sig')
        self.assertIn('return ForDisplay ? PhLocalizeString(Text) : Text;', source)
        self.assertRegex(source, r'PhGetMemoryRegionUseText\([^)]*\)\s*\{\s*return PhpGetMemoryRegionUseText\(MemoryItem, FALSE\);')
        self.assertRegex(source, r'PhGetMemoryRegionUseTextForDisplay\([^)]*\)\s*\{\s*return PhpGetMemoryRegionUseText\(MemoryItem, TRUE\);')
        machine = (ROOT / 'plugins/AgentTools/toolmem.c').read_text(encoding='utf-8-sig')
        self.assertIn('use = PhGetMemoryRegionUseText(item);', machine)
        self.assertNotIn('PhGetMemoryRegionUseTextForDisplay(', machine)
        display = (ROOT / 'SystemInformer/prpgmem.c').read_text(encoding='utf-8-sig')
        self.assertIn('PhGetMemoryRegionUseTextForDisplay(memoryItem)', display)
        # Counted/custom text and real filenames bypass the label translator.
        self.assertIn('return MemoryItem->u.Custom.Text;', source)
        self.assertIn('return MemoryItem->u.MappedFile.FileName;', source)

    def test_internal_memory_declaration_is_outside_structs(self):
        source = (ROOT / 'SystemInformer/include/memlist.h').read_text(encoding='utf-8-sig')
        position = source.index('PPH_STRING PhGetMemoryRegionUseTextForDisplay(')
        tokens = [t.group() for t in TOKEN.finditer(source[:position])
                  if not t.group().startswith(('//', '/*'))]
        self.assertEqual(tokens.count('{'), tokens.count('}'))

    def test_choice_text_does_not_translate_values_or_saved_setting(self):
        code = '''PhChoiceDialog(hwnd, L"Title", L"Message", L"choice value", 1, L"Option", 0, &choice, NULL, L"SettingKey");'''
        self.assertEqual([r[4] for r in arguments(code)], ['Title', 'Message', 'Option'])
        code = 'PhFormatString(PhpMemoryUseText(L"Stack%s (thread %lu)", ForDisplay), suffix, tid);'
        from composed_strings import FORMAT_APIS
        result = list(arguments(code, FORMAT_APIS, False))
        self.assertEqual([r[4] for r in result], ['Stack%s (thread %lu)'])
        self.assertTrue(result[0][5])

    def test_theme_does_not_discard_long_control_labels(self):
        source = (ROOT / 'phlib/theme.c').read_text(encoding='utf-8-sig')
        self.assertNotIn('WCHAR comboText[MAX_PATH]', source)
        self.assertNotIn('WCHAR buttonText[MAX_PATH]', source)
        self.assertIn('PhGetComboBoxString(DrawInfo->hwndItem, DrawInfo->itemID)', source)
        self.assertIn('PhGetComboBoxString(WindowHandle, index)', source)
        self.assertIn('PhAllocateZero(((SIZE_T)textLength + 1) * sizeof(WCHAR))', source)

    def test_agent_target_audit_keeps_english_identity(self):
        source = (ROOT / 'plugins/AgentTools/target.c').read_text(encoding='utf-8-sig')
        self.assertIn('return ForDisplay ? PhLocalizeString(Text) : Text;', source)
        audit = source[source.index('PPH_STRING AtFormatTargetAudit('):]
        self.assertIn('headline = AtpFormatTargetHeadline(Target, FALSE);', audit)
        self.assertNotIn('headline = AtFormatTargetHeadline(Target);', audit)
        self.assertRegex(source, r'AtFormatTargetHeadline\([^)]*\)\s*\{\s*return AtpFormatTargetHeadline\(Target, TRUE\);')

    def test_smbios_macro_translation_does_not_modify_firmware_values(self):
        code = '''ET_SMBIOS_STRING(L"Vendor", L"firmware value");
        ET_SMBIOS_UINT32_UNITS(L"Speed", 3000, L"MHz");
        ET_SMBIOS_FLAG(FLAG, L"constant initializer");'''
        result = list(arguments(code))
        self.assertEqual([r[4] for r in result], ['Vendor', 'Speed'])

    def test_smbios_display_tables_remain_immutable(self):
        source = (ROOT / 'plugins/ExtendedTools/smbios.c').read_text(encoding='utf-8-sig')
        self.assertIn('localizedEntries = PhAllocateCopy((PVOID)Entries, Count * sizeof(PH_ACCESS_ENTRY));', source)
        self.assertIn('localizedEntries[i].ShortName = PhLocalizeString(Entries[i].ShortName);', source)
        self.assertNotRegex(source, r'\bEntries\[i\]\.ShortName\s*=')
        self.assertIn('EtAddSMBIOSItem(Context, Group, Name, PhLocalizeString(string));', source)
        from ui_strings import SMBIOS_TABLE_ARGUMENTS
        self.assertTrue(all(not r[5] for r in arguments(source, SMBIOS_TABLE_ARGUMENTS, False)))

    def test_plugin_header_localization_preserves_descriptor_and_ids(self):
        source = (ROOT / 'SystemInformer/plugin.c').read_text(encoding='utf-8-sig')
        start = source.index('BOOLEAN PhPluginAddTreeNewColumn(')
        end = source.index('\n}', start)
        body = source[start:end]
        self.assertIn('PH_TREENEW_COLUMN displayColumn = *Column;', body)
        self.assertIn('displayColumn.Text = PhLocalizeString(Column->Text);', body)
        self.assertIn('&displayColumn,', body)
        self.assertNotRegex(body, r'\bColumn->\w+\s*=')
        self.assertIn('SubId,', body)
        self.assertIn('SortFunction', body)

    def test_ui_default_placeholders_do_not_rewrite_model_defaults(self):
        source = '''PhSetWindowText(hwnd, PhGetStringOrDefault(name, L"Unknown"));
        config.pszContent = PhGetStringOrDefault(details, PhaFormatString(L"Count %u", n)->Buffer);
        packet = PhGetStringOrDefault(data, L"protocol-default");
        PhSetStringSetting(L"Key", PhGetStringOrDefault(value, L"setting-default"));'''
        selected = list(arguments(source))
        self.assertEqual([row[4] for row in selected], ['Unknown', 'Count %u'])
        self.assertEqual(len({row[2:4] for row in selected}), 2)

    def test_counted_localization_retains_borrowed_miss(self):
        source = (ROOT / 'phlib/localization.c').read_text(encoding='utf-8-sig')
        body = source[source.index('PH_STRINGREF NTAPI PhLocalizeStringRef('):]
        self.assertIn('result = *EnglishText;', body)
        self.assertNotIn('PhCreateString', body)
        self.assertNotIn('PhAllocate', body)
        native = (ROOT / 'tools/tests/phlib-test/t_localization.c').read_text(encoding='utf-8-sig')
        self.assertIn('PAGE_NOACCESS', native)
        self.assertIn('result.Buffer == embedded', native)
        header = (ROOT / 'phlib/include/treenew.h').read_text(encoding='utf-8-sig')
        self.assertIn('PH_STRINGREF displayText = PhLocalizeStringRef(EnglishText);', header)
        tree = (ROOT / 'phlib/treenew.c').read_text(encoding='utf-8-sig')
        self.assertIn('Context->EmptyText = *text;', tree)

    def test_empty_fixed_and_dynamic_producers_remain_distinct(self):
        from empty_strings import DYNAMIC_REVIEW, entries
        rows = list(entries())
        self.assertEqual(len(rows), 62)
        fixed = [row for row in rows if row[3] is not None]
        self.assertEqual(len(fixed), 46)
        translations = resolved_catalog()
        self.assertTrue(all(row[3] in translations for row in fixed))
        self.assertTrue(any('StatusMessage->sr' in row[2] and row[3] is None for row in rows))
        self.assertEqual({row[0] for row in rows if row[3] is None}, set(DYNAMIC_REVIEW))
        for table in ['HotPatch', 'HotSwap']:
            path = 'tools/peview/pe' + table.lower() + 'prp.c'
            refs = [row[2] for row in fixed if row[0] == path]
            self.assertCountEqual(refs, ['&Loading' + table + 'Text'] + ['&Empty' + table + 'Text'] * 2)

    def test_message_string_carrier_excludes_other_format_values(self):
        source = '''PhShowInformation2(hwnd, L"Title", L"%s", L"Help text");
        PhShowError2(hwnd, L"Title", L"Failed: %s", L"object-name");
        PhShowMessage2(hwnd, 0, icon, L"Title", L"%s", L"Body");'''
        values = [row[4] for row in arguments(source)]
        self.assertIn('Help text', values)
        self.assertIn('Body', values)
        self.assertNotIn('object-name', values)

    def test_relative_time_display_does_not_change_public_formatter(self):
        source = (ROOT / 'phlib/util.c').read_text(encoding='utf-8-sig')
        self.assertRegex(source, r'PhFormatTimeSpanRelative\([^)]*\)\s*\{\s*return PhpFormatTimeSpanRelative\(TimeSpan, FALSE\);')
        self.assertRegex(source, r'PhFormatTimeSpanRelativeForDisplay\([^)]*\)\s*\{\s*return PhpFormatTimeSpanRelative\(TimeSpan, TRUE\);')
        self.assertIn('!ForDisplay || PhGetCurrentLanguage() != PH_LANGUAGE_CHINESE_SIMPLIFIED', source)
        self.assertEqual(len(re.findall(r'PPH_STRING NTAPI PhFormatTimeSpanRelative\(', source)), 1)

    def test_help_uses_saved_language_without_resetting_bad_settings(self):
        source = (ROOT / 'SystemInformer/main.c').read_text(encoding='utf-8-sig')
        self.assertIn('status == STATUS_FILE_CORRUPT_ERROR && !PhStartupParameters.Help', source)
        start = source.index('// Help exits before the normal startup path.')
        end = source.index('PhExitApplication(STATUS_SUCCESS);', start)
        body = source[start:end]
        self.assertLess(body.index('PhStartupParameters.Help = TRUE;'), body.index('PhInitializeAppSettings();'))
        self.assertLess(body.index('PhInitializeAppSettings();'), body.index('PhShowInformation2('))

    def test_com_display_copy_keeps_raw_ole_constants(self):
        source = (ROOT / 'SystemInformer/thrdlist.c').read_text(encoding='utf-8-sig')
        self.assertIn('displayEntries = PhAllocateCopy((PVOID)oleTlsflags, sizeof(oleTlsflags));', source)
        self.assertIn('displayEntries[i].ShortName = PhLocalizeString(oleTlsflags[i].ShortName);', source)
        self.assertNotRegex(source, r'oleTlsflags\[i\]\.\w+\s*=')

    def test_whois_interface_keeps_raw_response_and_wire_query(self):
        source = (ROOT / 'plugins/NetworkTools/whois.c').read_text(encoding='utf-8-sig')
        self.assertIn('return NetworkToolspQueryWhois(Address, Ipv6Support, FALSE, Progress, Context, Response);', source)
        self.assertIn('return NetworkToolsQueryWhois(Address, Ipv6Support, NULL, NULL, Response);', source)
        self.assertIn('context->Ipv6Support,\n        TRUE,', source)
        self.assertNotIn('PhLocalizeString(L"n ")', source)
        self.assertNotIn('NetworkToolspWhoisText(L"n "', source)

    def test_settings_help_keeps_validation_and_example_data(self):
        from schema_strings import generate, SOURCE
        original = json.loads(SOURCE.read_text(encoding='utf-8'))
        translated, rows = generate()
        def remove_annotations(value):
            if isinstance(value, dict):
                return {key: remove_annotations(item) for key, item in value.items()
                        if key not in {'title', 'description', '$id'}}
            if isinstance(value, list):
                return [remove_annotations(item) for item in value]
            return value
        self.assertEqual(remove_annotations(original), remove_annotations(translated))
        self.assertEqual(translated['$id'], original['$id'].replace('settings.schema.json', 'settings.schema.zh-CN.json'))
        self.assertEqual(len(original['properties']), len(translated['properties']))
        self.assertTrue(any(row[1] == 'translated-help' for row in rows))

    def test_translated_history_preserves_version_order(self):
        from documentation import COMPANIONS
        for original, translated in COMPANIONS.items():
            if original.endswith('CHANGELOG.txt'):
                source = (ROOT / original).read_text(encoding='utf-8-sig')
                target = (ROOT / translated).read_text(encoding='utf-8-sig')
                self.assertEqual(re.findall(r'^\d+\.\d+$', source, re.M),
                                 re.findall(r'^\d+\.\d+$', target, re.M), original)

    def test_counted_display_output_excludes_model_references(self):
        code = '''PhInitializeStringRef(&getCellText->Text, L"Ready");
        PhInitializeStringRef(&config.Key, L"model-key");
        PhInitializeStringRef(&GetCellText->Text, L"Empty");'''
        self.assertEqual([row[4] for row in arguments(code)], ['Ready', 'Empty'])

    def test_context_labels_are_distinct_and_do_not_create_global_aliases(self):
        from localize import context_catalog, display_translation, format_signature
        contexts = context_catalog()
        self.assertNotEqual(contexts['disk']['R: '], contexts['network']['R: '])
        self.assertFalse('R: ' in resolved_catalog(), 'Ambiguous R: must stay context-scoped')
        for path in source_files():
            self.assertNotIn('PhLocalizeString(L"R: ")', path.read_text(encoding='utf-8-sig'), str(path))
        source = 'PhInitFormatS(&f, PhLocalizeStringContext(L"network", L"R: "));'
        from composed_strings import FORMAT_APIS
        rows = list(arguments(source, FORMAT_APIS, False))
        self.assertEqual(len(rows), 1)
        self.assertTrue(rows[0][5])
        self.assertEqual(display_translation(rows[0][4], rows[0][0], resolved_catalog()), '收: ')
        for values in contexts.values():
            for english, chinese in values.items():
                self.assertEqual(format_signature(english), format_signature(chinese))
                self.assertEqual(english.count('%'), chinese.count('%'))

    def test_catalog_audit_does_not_count_fallback_or_technical_as_chinese(self):
        from catalog_audit import classification
        from localize import format_signature
        self.assertEqual(classification('TCP', 'TCP'), 'technical-unchanged-not-translated')
        self.assertEqual(classification(' of ', ' / '), 'technical-or-format-only-not-translated')
        self.assertEqual(classification('Ready', '就绪'), 'chinese-text')
        self.assertEqual(format_signature('Append /fail=%1% to pass the fail count to the program.'),
                         format_signature('附加 /fail=%1% 可将失败次数传递给程序。'))

    def test_advanced_help_prefers_english_constraints_and_localized_annotations(self):
        source = (ROOT / 'SystemInformer/options.c').read_text(encoding='utf-8-sig')
        self.assertIn('L"resources\\\\settings.schema.json"', source)
        self.assertIn('L"settings.schema.json"', source)
        self.assertIn('L"resources\\\\settings.schema.zh-CN.json"', source)
        self.assertIn('L"settings.schema.zh-CN.json"', source)
        self.assertIn('Context->SchemaProperties ? PhGetJsonObject(Context->SchemaProperties, name->Buffer) : NULL;', source)
        self.assertIn('if (!description && SettingSchema)', source)
        self.assertIn('PhFreeJsonObject(Context->LocalizedSchemaObject);', source)

    def test_advanced_language_enum_uses_stored_hex_strings(self):
        source = (ROOT / 'SystemInformer/options.c').read_text(encoding='utf-8-sig')
        self.assertEqual(source.count('PhGetJsonObjectType(element) == PH_JSON_OBJECT_TYPE_STRING ? 16 : 10'), 2)
        values = json.loads((ROOT / 'SystemInformer/resources/settings.schema.json').read_text(encoding='utf-8'))['properties']['InterfaceLanguage']['enum']
        self.assertEqual([int(value, 16) for value in values], [0x804, 0x409])

    def test_diagnostic_ui_keeps_public_english_report(self):
        source = (ROOT / 'SystemInformer/about.c').read_text(encoding='utf-8-sig')
        self.assertRegex(source, r'PhGetDiagnosticsString\([^)]*\)\s*\{\s*return PhpGetDiagnosticsString\(FALSE\);')
        self.assertIn('PhpGetDiagnosticsString(TRUE)', source)
        self.assertIn('TEXT(#Type), PhpGetObjectTypeObjectCount(Type)', source)

    def test_column_picker_identity_is_independent_of_translated_caption(self):
        for relative, prefix in [('SystemInformer/chcol.c', 'Php'), ('tools/peview/chcol.c', 'Pv')]:
            source = (ROOT / relative).read_text(encoding='utf-8-sig')
            self.assertNotIn('IndexOfStringInList', source, relative)
            self.assertIn('PhFindItemList(context->ActiveListArray, column)', source)
            self.assertIn('PhAddItemList(context->ActiveListArray, copy);', source)
            self.assertIn('item->DisplayText = PhCreateString(Column->Text ? Column->Text : L"");', source)
            self.assertIn('PhDereferenceObject(item->DisplayText);', source)
            self.assertIn(prefix + 'ColumnsGetItem(', source)
            caller = source[source.index('VOID ' + ('PhShow' if prefix == 'Php' else 'PvShow') + 'ChooseColumnsDialog('):]
            self.assertLess(caller.index('PhDialogBox('), caller.index(prefix + 'ColumnsFreeColumn('))
        source = (ROOT / 'tools/peview/chcol.c').read_text(encoding='utf-8-sig')
        self.assertIn('arrayTo = PhFindItemList(Context->ActiveListArray, targetColumn);', source)
        self.assertNotIn('PhInsertItemList(context->ActiveListArray, index + 1, item)', source)


if __name__ == '__main__':
    unittest.main(verbosity=2)
