"""Track fixed and dynamic TreeNew empty-message producers separately."""
import argparse
import collections
import csv
import io
import json
import re

from localize import C_STRING, ROOT, resolved_catalog
from ui_strings import source_files

DYNAMIC_REVIEW = {
    'SystemInformer/prpgenv.c': 'Display-only empty state and query prefix use lookup; Windows status message preserved.',
    'SystemInformer/prpghndl.c': 'Query error format/fallback use lookup; Windows status message preserved.',
    'SystemInformer/prpgmem.c': 'Query error format/fallback use lookup; Windows status message preserved.',
    'SystemInformer/prpgmod.c': 'Query error format/fallback use lookup; Windows status message preserved.',
    'SystemInformer/prpgwmi.c': 'Display-only empty state and query prefix use lookup; MI/Windows messages preserved.',
    'plugins/DotNetTools/asmpage.c': 'Loading/empty state and ETW error prefix use lookup; Win32 error message preserved.',
    'plugins/ExtendedTools/disktab.c': 'ETW error prefix uses lookup; status string/code preserve original values.',
    'plugins/ExtendedTools/fwtab.c': 'ETW error prefix uses lookup; status string/code preserve original values.',
    'plugins/ExtendedTools/waitchain.c': 'Empty/querying fixed states use lookup at PH_STRING construction.',
    'tools/peview/layout.c': 'Query error prefix/fallback use lookup; Windows status message preserved.',
}


def entries():
    sources = {p.relative_to(ROOT).as_posix(): p.read_text(encoding='utf-8-sig')
               for p in source_files()}
    definitions = collections.defaultdict(set)
    local = {}
    pattern = re.compile(r'\bPH_STRINGREF\s+(\w+)\s*=\s*PH_STRINGREF_INIT\(\s*(' + C_STRING.pattern + r')\s*\)')
    for relative, source in sources.items():
        for match in pattern.finditer(source):
            try:
                value = ''.join(json.loads(t) for t in re.findall(r'L?("(?:[^"\\]|\\.)*")', match[2]))
            except ValueError:
                continue  # Non-JSON C escapes stay unresolved for manual review.
            local[relative, match[1]] = value
            definitions[match[1]].add(value)
    calls = re.compile(r'\bTreeNew_SetLocalizedEmptyText\s*\(\s*[^,]+,\s*([^,]+),')
    for relative, source in sources.items():
        for match in calls.finditer(source):
            expression = match[1].strip()
            name = re.fullmatch(r'&\s*(\w+)', expression)
            value = None
            if name:
                key = name[1]
                value = local.get((relative, key))
                if value is None and len(definitions[key]) == 1:
                    value = next(iter(definitions[key]))
            yield relative, source.count('\n', 0, match.start()) + 1, expression, value


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    translations = resolved_catalog()
    output = io.StringIO(newline='')
    writer = csv.writer(output, lineterminator='\n')
    writer.writerow(['file', 'line', 'producer', 'status', 'english', 'zh-CN', 'source_evidence', 'runtime_layout_check'])
    counts = collections.Counter()
    for relative, line, expression, value in entries():
        target = translations.get(value, '')
        state = ('dynamic-source-reviewed' if value is None and relative in DYNAMIC_REVIEW else
                 'dynamic-source-review' if value is None else
                 'connected-display-entry' if target else 'needs-empty-text-translation')
        counts[state] += 1
        evidence = DYNAMIC_REVIEW.get(relative, '') if value is None else 'Fixed counted reference uses lookup; original English reference remains unchanged.'
        writer.writerow([relative, line, expression, state, value or '', target, evidence, 'not-run'])
    path = ROOT / 'localization/empty-text-inventory.csv'
    data = output.getvalue().encode('utf-8')
    if args.check:
        if not path.exists() or path.read_bytes() != data:
            raise SystemExit('Stale empty-text-inventory.csv')
    else:
        path.write_bytes(data)
    print('Empty-message producers:', dict(counts))


if __name__ == '__main__':
    main()
