"""Compile UI-only Win32 resource probes using an installed Windows SDK.

No executable is started, no driver is loaded and no installation is performed.
Outputs are stored in the supplied directory for later inspection.
"""
import argparse
import json
import subprocess
import struct
from pathlib import Path

from localize import ROOT, blocks, resource_files


def resource_languages(data: bytes):
    """Read actual .res headers, including named and ordinal resource IDs."""
    offset = 0
    entries = {}

    def identifier(position):
        word = struct.unpack_from('<H', data, position)[0]
        if word == 0xffff:
            return struct.unpack_from('<H', data, position + 2)[0], position + 4
        end = position
        while struct.unpack_from('<H', data, end)[0]:
            end += 2
        return data[position:end].decode('utf-16-le'), end + 2

    while offset < len(data):
        size, header_size = struct.unpack_from('<II', data, offset)
        kind, cursor = identifier(offset + 8)
        name, cursor = identifier(cursor)
        cursor = (cursor + 3) & ~3
        language = struct.unpack_from('<H', data, cursor + 6)[0]
        if size:
            if offset + header_size + size > len(data):
                raise ValueError('Resource extends past end of file')
            entries.setdefault((kind, name), set()).add(language)
        offset = (offset + header_size + size + 3) & ~3
    return entries


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk', type=Path, required=True, help='Windows Kits/10')
    parser.add_argument('--version', required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    compiler = args.sdk / 'bin' / args.version / 'x64/rc.exe'
    include = args.sdk / 'Include' / args.version
    results = []
    for original in resource_files():
        # Isolate UI resources from build-generated PNGs and unrelated assets.
        english = ''.join(''.join(lines) + '\n' for _, lines in blocks(original.read_text(encoding='utf-8-sig')))
        if not english:
            continue
        stem = original.relative_to(ROOT).as_posix().replace('/', '_')
        probe = args.output / (stem + '.rc')
        output = probe.with_suffix('.res')
        probe.write_text('#include <winres.h>\n' +
                         '#include "' + (original.parent / 'resource.h').as_posix() + '"\n' +
                         'LANGUAGE 0x09, 0x01\n' + english + '\n#include "' +
                         original.with_suffix('.zh-CN.rcinc').as_posix() + '"\n', encoding='utf-8')
        command = [str(compiler), '/nologo', '/c65001', '/i', str(include / 'um'),
                   '/i', str(include / 'shared'), '/fo', str(output), str(probe)]
        process = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        message = process.stdout.decode('utf-8', errors='replace')
        entries = resource_languages(output.read_bytes()) if process.returncode == 0 else {}
        # The actual project uses UTF-8-only /8. Validate that mode as well as
        # explicit codepage mode; #pragma code_page is rejected under /8.
        utf8_output = output.with_suffix('.utf8.res')
        utf8_command = [str(compiler), '/nologo', '/8', '/i', str(include / 'um'),
                        '/i', str(include / 'shared'), '/fo', str(utf8_output), str(probe)]
        utf8_process = subprocess.run(utf8_command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if utf8_process.returncode:
            raise RuntimeError('UTF-8-only resource compilation failed: ' + str(original) + '\n' + utf8_process.stdout.decode('utf-8',errors='replace'))
        if process.returncode == 0 and resource_languages(utf8_output.read_bytes()) != entries:
            raise ValueError('Resource languages differ between /8 and /c65001: '+str(original))
        if entries and any(languages != {0x0409, 0x0804} for languages in entries.values()):
            raise ValueError(f'Missing language resource: {original}')
        results.append({'resource': original.relative_to(ROOT).as_posix(),
                        'exit_code': process.returncode, 'output': str(output), 'diagnostics': message,
                        'resource_ids_with_both_languages': len(entries)})
        results[-1]['utf8_only_exit_code'] = utf8_process.returncode
        print(f'{original.relative_to(ROOT)}: exit={process.returncode}, bilingual IDs={len(entries)}')
        if message:
            print(message)
    (args.output / 'results.json').write_text(json.dumps(results, ensure_ascii=False, indent=2), encoding='utf-8')
    raise SystemExit(1 if any(r['exit_code'] for r in results) else 0)


if __name__ == '__main__':
    main()
