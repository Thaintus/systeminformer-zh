"""Generate checked-in UI resources and a review inventory (Python 3.11+).

Only resource captions/menu text and explicitly marked dynamic strings are
translated. Identifiers, control classes, API data and third-party code are
never rewritten. Run with --check in CI to detect stale generated files.
"""
from __future__ import annotations

import argparse
import collections
import csv
import io
import json
import re
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CATALOG = ROOT / "localization/zh-CN.json"
RC_STRING = re.compile(r'"(?:[^"\\]|\\.|"")*"')
C_STRING = re.compile(r'L"(?:[^"\\]|\\.)*"(?:\s+L?"(?:[^"\\]|\\.)*")*')
BLOCK = re.compile(r'^\w+\s+(?:DIALOGEX|DIALOG|MENU|MENUEX)\b|^STRINGTABLE\b')
TEXT = re.compile(r'^\s*(?:CAPTION|LTEXT|CTEXT|RTEXT|GROUPBOX|PUSHBUTTON|DEFPUSHBUTTON|'
                  r'CHECKBOX|AUTOCHECKBOX|RADIOBUTTON|AUTORADIOBUTTON|CONTROL|POPUP|MENUITEM)\s+"')
FORMAT = re.compile(r'%(?:%|(?:\d+\$)?[-+#0 ]*(?:\d+|\*)?(?:\.(?:\d+|\*))?'
                    r'(?:I64|I32|I|ll|hh|[hlwztLj])?[diuoxXfFeEgGaAcCsSpZn])')


def tracked(include_untracked: bool = False) -> list[Path]:
    command = ["git", "ls-files", "--cached", "-z"]
    if include_untracked:
        command.extend(["--others", "--exclude-standard"])
    paths = {ROOT / p for p in subprocess.check_output(
        command, cwd=ROOT).decode('utf-8').split("\0") if p}
    # Inspect the working tree without requiring callers to stage deletions or
    # renames. The index still lists the old path until those changes are staged.
    return sorted((path for path in paths if path.is_file()), key=lambda path: path.as_posix())


def resource_files() -> list[Path]:
    return [p for p in tracked(include_untracked=True) if p.suffix == ".rc" and p.name != "version.rc"
            and (p.name != "resource.rc" or p.parts[-2] == "CustomSetupTool")
            and p.parts[-2] != "KSystemInformer"]


def blocks(source: str):
    lines = source.splitlines(keepends=True)
    i = 0
    while i < len(lines):
        if not BLOCK.match(lines[i]):
            i += 1
            continue
        start = i
        depth = 0
        entered = False
        while i < len(lines):
            token = lines[i].strip()
            if token == "BEGIN":
                depth += 1
                entered = True
            elif token == "END":
                depth -= 1
            i += 1
            if entered and depth == 0:
                break
        if not entered or depth:
            raise ValueError(f"Unterminated resource block at line {start + 1}")
        yield start + 1, lines[start:i]


def decode_rc(token: str) -> str:
    return json.loads('"' + token[1:-1].replace('""', '\\"') + '"')


def text_tokens(lines: list[str]):
    stringtable = lines[0].startswith("STRINGTABLE")
    for index, line in enumerate(lines):
        if TEXT.match(line) or (stringtable and re.match(r'^\s*\w+\s+"', line)):
            match = RC_STRING.search(line)
            if match:
                yield index, match, decode_rc(match.group())


def cquote(value: str) -> str:
    return json.dumps(value, ensure_ascii=False)


def format_signature(text: str):
    expansion = re.compile(r'%\d+%')
    return expansion.findall(text), FORMAT.findall(expansion.sub('', text))


ASCII_SEGMENT_KEYS = {'%s (%s ago)', '%s (%s) (deterministic)'}

# Controlled list fragments inspected in procmtgn/tokprp: native consumers
# compare/trim the ASCII separator, so it is part of the formatting contract.
ASCII_LIST_SUFFIX_KEYS = {'Microsoft only, ', 'Non-inheritable, ', 'disallow stripped, ', 'low mandatory label images, ', 'force relocate, ', 'Use for deny only, ', 'Store only, ', 'Mandatory, ', 'Default disabled, ', 'Compare-ignore, ', 'Disabled, ', 'high entropy, ', 'Case-sensitive, ', 'remote images, '}



def validate_segment_delimiters(english, chinese):
    if english in ASCII_LIST_SUFFIX_KEYS and not chinese.endswith(", "):
        raise ValueError(f"Changed native list separator: {english!r}")
    # These shared annotations are split into colored slices at ASCII brackets.
    if english in ASCII_SEGMENT_KEYS and any(english.count(c) != chinese.count(c) for c in '()'):
        raise ValueError(f'Changed ASCII slice delimiter: {english!r}')


def context_catalog():
    def unique(pairs):
        result = {}
        for key, value in pairs:
            if key in result:
                raise ValueError(f'Duplicate context catalog key: {key!r}')
            result[key] = value
        return result
    result = json.loads((ROOT / 'localization/contexts-zh-CN.json').read_text(encoding='utf-8'), object_pairs_hook=unique)
    for context, values in result.items():
        if not re.fullmatch(r'[a-z][a-z0-9_.-]*', context) or not isinstance(values, dict):
            raise ValueError(f'Invalid display context: {context!r}')
        for english, chinese in values.items():
            if not isinstance(chinese, str) or not chinese or format_signature(english) != format_signature(chinese):
                raise ValueError(f'Invalid context translation: {context!r}, {english!r}')
            if any(english.count(c) != chinese.count(c) for c in '\r\n\t%'):
                raise ValueError(f'Changed context control characters: {english!r}')
    return result


def display_translation(value, api, translations):
    match = re.search(r'/context=([a-z][a-z0-9_.-]*)', api)
    if match:
        return context_catalog().get(match[1], {}).get(value, translations.get(value, ''))
    return translations.get(value, '')


def catalog() -> dict[str, str]:
    pairs = json.loads(CATALOG.read_text(encoding="utf-8"), object_pairs_hook=list)
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"Duplicate catalog key: {key!r}")
        if not isinstance(value, str) or not value:
            raise ValueError(f"Empty translation: {key!r}")
        # Service recovery uses literal %1% expansion, not printf formatting.
        if format_signature(key) != format_signature(value):
            raise ValueError(f"Changed format placeholders: {key!r}")
        validate_segment_delimiters(key, value)
        if key.count("\n") != value.count("\n") or key.count("\t") != value.count("\t"):
            raise ValueError(f"Changed line breaks/tabs: {key!r}")
        result[key] = value
    return result


def preserved(value: str) -> bool:
    return (not re.search(r'[A-Za-z]', value) or bool(re.fullmatch(r'CPU \d+', value)) or value in {
        "Static", "Dummy", "System Informer", "CPU", "GPU", "PID", "TID", "I/O", "OK", "/s", "UUID",
        "TCP", "UDP", "IPv4", "IPv6", "DNS", "HTTPS", "Microsoft .NET", "N/A", "-",
        "Alt", "Ctrl", "Shift", "AppUserModelId:", "CFG", "CLR", "CRT", "DPCs", "DRAM",
        "DRAM:", "FPS", "GPU:", "GetProcAddress", "Hybrid-Analysis", "L1", "L2", "L3",
        "LUID:", "Loadlibrary", "MVID:", "NPU", "NPU:", "NTVDM", "POGO", "PingGraphLayout",
        "PnP", "ProdID", "PublicKeyToken:", "RAPL", "SMART", "SMBIOS", "Tls", "UIAccess:",
        "URL:", "VirusTotal", "WMI", "Copyright (c) Winsider Seminars && Solutions, Inc.",
        "SM&BIOS", "&filescan.io", "&hybrid-analysis.com", "virusscan.&jotti.org", "&virustotal.com",
    })


def translate_ui(value: str, translations: dict[str, str]) -> str | None:
    if value in translations:
        return translations[value]
    if '\n' in value:
        # Some legacy task dialogs use CRCRLF; translate their logical lines
        # while preserving every original separator byte/character.
        normalize = lambda text: re.sub(r'\r+\n', '\n', text)
        normalized = {normalize(key): normalize(target) for key, target in translations.items()}
        translated = normalized.get(normalize(value))
        if translated is not None:
            separators = iter(re.findall(r'\r*\n', value))
            return re.sub(r'\n', lambda _: next(separators), translated)
    # Preserve the original mnemonic and the custom menu's backspace separator.
    # Only produce aliases for explicitly inventoried UI arguments.
    label, separator, shortcut = value.partition('\b')
    mnemonic = re.search(r'&(?!&)([A-Za-z0-9])', label)
    plain = re.sub(r'&(?!&)', '', label).replace('&&', '&')
    suffix = '...' if plain.endswith('...') else ''
    base = plain[:-3] if suffix else plain
    lookup = {key.casefold(): target for key, target in translations.items()}
    target = lookup.get(plain.casefold())
    if target is None and suffix:
        target = lookup.get(base.casefold())
        if target is not None:
            target += suffix
    if target is None:
        return None
    if mnemonic:
        target += '(&' + mnemonic[1].upper() + ')'
    return target + separator + shortcut


def resolved_catalog() -> dict[str, str]:
    translations = catalog()
    from display_values import technical_display
    from ui_strings import SMBIOS_TABLE_ARGUMENTS, arguments, source_files
    for path in source_files():
        source = path.read_text(encoding='utf-8-sig')
        selected = list(arguments(source))
        if path.relative_to(ROOT).as_posix() == 'plugins/ExtendedTools/smbios.c':
            selected.extend(arguments(source, SMBIOS_TABLE_ARGUMENTS, False))
        for api, _, _, _, value, _ in selected:
            if '/context=' in api or technical_display(path.relative_to(ROOT).as_posix(), value):
                continue  # Context entries must never become ambiguous global aliases.
            translated = translate_ui(value, translations)
            if translated is not None:
                translations[value] = translated
    from plugin_columns import entries as plugin_column_entries
    for _, _, _, value in plugin_column_entries():
        translated = translate_ui(value, translations)
        if translated is not None:
            translations[value] = translated
    return translations


def outputs(translations: dict[str, str]) -> dict[Path, str]:
    result = {}
    inventory = []
    counts = collections.Counter()
    for path in resource_files():
        generated = ["// Generated by tools/localization/localize.py; edit localization/zh-CN.json.\n",
                     "// Compile the parent resource with /8 or /c65001.\n", "LANGUAGE 0x04, 0x02 // zh-CN\n\n"]
        for line_number, lines in blocks(path.read_text(encoding="utf-8-sig")):
            for index, match, value in text_tokens(lines):
                state = "translated" if value in translations else "preserved" if preserved(value) else "pending"
                counts[state] += 1
                inventory.append([path.relative_to(ROOT).as_posix(), line_number + index,
                                  lines[0].split()[0], state, value, translations.get(value, "")])
                if value in translations:
                    encoded = cquote(translations[value]).replace('\\"', '""')
                    lines[index] = lines[index][:match.start()] + encoded + lines[index][match.end():]
            generated.extend(lines)
            generated.append("\n")
        if len(generated) > 3:
            result[path.with_suffix(".zh-CN.rcinc")] = "".join(generated)
            original = path.read_text(encoding='utf-8-sig')
            include = f'#include "{path.with_suffix(".zh-CN.rcinc").name}"'
            if include not in original:
                original = original.rstrip() + '\n\n#ifndef APSTUDIO_INVOKED\n' + include + '\n#endif\n'
            result[path] = original
    header = ["// Generated by tools/localization/localize.py; do not edit.\n"]
    header.append('#ifdef PHP_LOCALIZATION_CONTEXT_ENTRIES\n')
    context_inventory = []
    for context, values in sorted(context_catalog().items(), key=lambda item: item[0].encode('utf-16-be')):
        for english, chinese in sorted(values.items(), key=lambda item: item[0].encode('utf-16-be')):
            header.append(f'    {{ L{cquote(context)}, L{cquote(english)}, L{cquote(chinese)} }},\n')
            context_inventory.append([context, english, chinese, 'translated-display-context'])
    header.append('#else\n')
    # Windows wcscmp compares UTF-16 code units, including surrogate pairs.
    for english, chinese in sorted(translations.items(), key=lambda item: item[0].encode('utf-16-be')):
        header.append(f"    {{ L{cquote(english)}, L{cquote(chinese)} }},\n")
    header.append('#endif\n')
    result[ROOT / "phlib/localization_table.h"] = "".join(header)
    context_csv = io.StringIO(newline='')
    context_writer = csv.writer(context_csv, lineterminator='\n')
    context_writer.writerow(['context', 'english', 'zh-CN', 'status'])
    context_writer.writerows(context_inventory)
    result[ROOT / 'localization/context-inventory.csv'] = context_csv.getvalue()
    csvfile = io.StringIO(newline="")
    writer = csv.writer(csvfile, lineterminator="\n")
    writer.writerow(["file", "line", "resource", "status", "english", "zh-CN"])
    writer.writerows(inventory)
    result[ROOT / "localization/resource-inventory.csv"] = csvfile.getvalue()
    print(f"Resource captions: {dict(counts)}; catalog entries: {len(translations)}")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    stale = []
    for path, content in outputs(resolved_catalog()).items():
        data = content.replace("\r\n", "\n").encode("utf-8")
        if args.check:
            if not path.exists() or path.read_bytes().replace(b"\r\n", b"\n") != data:
                stale.append(str(path.relative_to(ROOT)))
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            if path.suffix == '.rc':
                data = data.replace(b'\n', b'\r\n')
            path.write_bytes(data)
    if stale:
        raise SystemExit("Stale generated files:\n" + "\n".join(stale))


if __name__ == "__main__":
    main()
