"""Inventory project documentation separately from licenses and technical data."""
import argparse
import collections
import csv
import io

from localize import ROOT, tracked

COMPANIONS = {
    'CHANGELOG.txt': 'CHANGELOG.zh-CN.txt',
    'README.md': 'README.zh-CN.md', 'README.txt': 'README.zh-CN.txt',
    'CONTRIBUTING.md': 'CONTRIBUTING.zh-CN.md', 'HACKING.md': 'HACKING.zh-CN.md',
    'SECURITY.md': 'SECURITY.zh-CN.md', 'build/README.md': 'build/README.zh-CN.md',
    'KSystemInformer/README.md': 'KSystemInformer/README.zh-CN.md',
    'SystemInformer/sdk/readme.txt': 'SystemInformer/sdk/readme.zh-CN.txt',
    'plugins/readme.txt': 'plugins/readme.zh-CN.txt',
    'phnt/README.md': 'phnt/README.zh-CN.md',
}
for module in ('DotNetTools', 'ExtendedNotifications', 'ExtendedServices', 'ExtendedTools',
               'HardwareDevices', 'OnlineChecks', 'ToolStatus', 'Updater', 'UserNotes', 'WindowExplorer'):
    COMPANIONS[f'plugins/{module}/CHANGELOG.txt'] = f'plugins/{module}/CHANGELOG.zh-CN.txt'
DATA = {
    'SystemInformer/resources/capslist.txt', 'SystemInformer/resources/etwguids.txt',
    'SystemInformer/resources/pooltag.txt', 'phnt/zw_options.txt',
    'tools/CustomBuildTool/NativeImports.txt', 'tools/CustomBuildTool/NativeMethods.txt',
}


def entries():
    for path in tracked(include_untracked=True):
        if path.suffix.lower() not in {'.md', '.txt'}:
            continue
        relative = path.relative_to(ROOT).as_posix()
        companion = COMPANIONS.get(relative, '')
        if companion:
            if not (ROOT / companion).is_file():
                raise ValueError(f'Missing translated documentation: {companion}')
            state = 'translated-companion'
            evidence = 'Separate Chinese companion reviewed; English original retained. Runtime/package acceptance is separate.'
        elif path.name.lower() in {'license.txt', 'copying.txt', 'licence.txt', 'copyright.txt', 'cla.md', 'code_of_conduct.md'}:
            state = 'legal-or-standard-preserved'
            evidence = 'Original license, copyright, legal agreement or adopted Contributor Covenant text retained.'
        elif relative.startswith('tools/thirdparty/'):
            state = 'third-party-preserved'
            evidence = 'Third-party source documentation retained.'
        elif path.name == 'CMakeLists.txt' or relative in DATA:
            state = 'technical-source-or-data-preserved'
            evidence = 'Build code, API declarations, GUID/tag/capability dataset or code-generation input; not prose UI.'
        elif relative in {'model-switches.md', 'sessions.md'}:
            state = 'internal-history-preserved'
            evidence = 'Historical implementation/session records; outside application help and public user documentation.'
        elif relative == 'phnt/README.md':
            state = 'separate-component-documentation-review'
            evidence = 'Native API header component documentation; determine translated companion scope separately.'
        else:
            state = 'needs-documentation-translation'
            evidence = 'Historical changelog or other project prose still requires human review and translation.'
        yield relative, state, companion, evidence
    from schema_strings import generate
    _, rows = generate()
    complete = all(row[1] == 'translated-help' for row in rows)
    yield ('SystemInformer/resources/settings.schema.json',
           'translated-help-companion' if complete else 'needs-help-schema-translation',
           'SystemInformer/resources/settings.schema.zh-CN.json',
           '597 property descriptions plus 3 annotations tracked in schema-inventory.csv; validation rules/keys/examples are checked separately.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    output = io.StringIO(newline='')
    writer = csv.writer(output, lineterminator='\n')
    writer.writerow(['source', 'status', 'zh-CN-companion', 'evidence'])
    rows = list(entries())
    writer.writerows(rows)
    path = ROOT / 'localization/documentation-inventory.csv'
    data = output.getvalue().encode('utf-8')
    if args.check:
        if not path.exists() or path.read_bytes() != data:
            raise SystemExit('Stale documentation-inventory.csv')
    else:
        path.write_bytes(data)
    print('Documentation scope:', dict(collections.Counter(row[1] for row in rows)))


if __name__ == '__main__':
    main()
