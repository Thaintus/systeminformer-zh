"""Record existing build/test provenance and freshly hash this finite closeout.
Does not build, test, launch applications, or modify production inputs.
Run --record before editing reports; run --manifest after reports are final.
"""
import argparse, csv, hashlib, json, re, subprocess
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'localization/validation'


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def utc(stamp):
    return datetime.fromtimestamp(stamp, timezone.utc).isoformat()


def item(path):
    return {'sha256': digest(path), 'bytes': path.stat().st_size,
            'modified_utc': utc(path.stat().st_mtime)}


def save(name, data):
    (OUT / name).write_text(json.dumps(data, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')


def sources():
    data = subprocess.run(['git', 'ls-files', '-z', '--cached', '--others', '--exclude-standard'],
                          cwd=ROOT, capture_output=True, check=True).stdout
    return sorted({ROOT / s.decode('utf-8') for s in data.split(b'\0') if s
                   and not s.startswith((b'.idea/', b'localization/validation/'))
                   and b'__pycache__' not in s})


def binaries():
    bases = ['bin/Release64', 'bin/Debug64', 'bin/Debug32',
             'phlib/bin', 'kphlib/bin', 'tools/CustomSetupTool/bin/Debug32']
    return sorted({p for base in bases for p in (ROOT / base).rglob('*')
                   if p.is_file() and p.suffix.lower() in {'.exe', '.dll', '.lib', '.pdb', '.exp', '.bin'}})


def production(paths):
    return [p for p in paths if p.suffix.lower() in {'.c', '.h', '.cpp', '.rc', '.rcinc', '.props', '.targets', '.vcxproj', '.sln', '.slnx'}
            and 'tools/localization' not in p.as_posix()]


def record():
    paths = sources()
    prod = production(paths)
    current = {p.relative_to(ROOT).as_posix(): item(p) for p in prod}
    save('closeout-production-baseline.json', current)
    builds = json.loads((OUT / 'review-build-results.json').read_text('utf-8-sig'))
    jobs = []
    for job in builds:
        log = ROOT / job['Log']
        # The existing log names actual outputs; no fabricated inference from configuration alone.
        targets = re.findall(r' -> (.+\.(?:exe|dll))', log.read_text('utf-8-sig'))
        outputs = []
        for target in targets:
            p = Path(target.strip())
            data = item(p)
            data['path'] = p.relative_to(ROOT).as_posix()
            data['modified_before_job_completed'] = datetime.fromisoformat(data['modified_utc']) <= datetime.fromisoformat(job['CompletedUtc'].replace('Z', '+00:00'))
            outputs.append(data)
        jobs.append({**job, 'log_sha256': digest(log), 'outputs': outputs})
    # Archive the actual compiler/resource/link dependency logs, with current input hashes.
    tlogs = [p for base in ['SystemInformer', 'plugins', 'phlib', 'kphlib', 'tools/peview', 'tools/CustomSetupTool', 'obj']
             for p in (ROOT / base).rglob('*.tlog') if p.is_file() and any(config in p.parts for config in ['Debug32', 'Debug64', 'Release64'])]
    dependency_records = {}
    local_inputs = set()
    for p in tlogs:
        relative = p.relative_to(ROOT).as_posix()
        dependency_records[relative] = item(p)
        if '.read.' in p.name.lower():
            raw_log = p.read_bytes()
            encoding = 'utf-16' if raw_log.startswith((b'\xff\xfe', b'\xfe\xff')) else ('utf-16-le' if b'\0' in raw_log[:200] else 'utf-8-sig')
            for line in raw_log.decode(encoding, errors='replace').splitlines():
                for raw in line.lstrip('^').split('|'):
                    q = Path(raw)
                    if q.is_file() and q.is_relative_to(ROOT):
                        local_inputs.add(q)
    local_source = {p.relative_to(ROOT).as_posix(): item(p) for p in local_inputs if p.suffix.lower() in {'.c', '.h', '.cpp', '.rc', '.rcinc', '.props', '.targets', '.vcxproj'}}
    save('closeout-build-dependencies.json', {'tracking_logs': dependency_records, 'current_local_source_inputs': local_source,
          'limitation': 'Tracking logs and mtimes support local provenance; they do not contain historical input SHA-256 attestations.'})
    native = []
    for arch, folder in [('32', 'Debug32'), ('64', 'Debug64')]:
        result = json.loads((OUT / f'review-native-result-{arch}.json').read_text('utf-8-sig'))
        exe = ROOT / 'bin' / folder / 'phlib-test.exe'
        native.append({**result, 'binary': exe.relative_to(ROOT).as_posix(), **item(exe),
                       'log_sha256': digest(OUT / f'review-native-tests-{arch}.txt')})
    python_log = OUT / 'review-python-checks.txt'
    text = python_log.read_text('utf-8-sig')
    assert 'Ran 81 tests in 163.480s' in text and 'Portable checks passed.' in text
    latest = sorted(prod, key=lambda p: p.stat().st_mtime, reverse=True)[:20]
    old = json.loads((OUT / 'checkpoint-before-closeout/checkpoint-sha256.json').read_text('utf-8-sig'))
    old_hashes = old.get('source', {})
    stale = [name for name, sha in old_hashes.items() if (ROOT / name).is_file() and digest(ROOT / name) != sha]
    report = {'recorded_utc': datetime.now(timezone.utc).isoformat(), 'builds': jobs,
              'native': native, 'portable': {'tests': 81, 'seconds': 163.480, 'log': python_log.relative_to(ROOT).as_posix(), **item(python_log)},
              'latest_production_inputs': [{'path': p.relative_to(ROOT).as_posix(), **item(p)} for p in latest],
              'old_manifest_changed_source_files': stale,
              'production_input_count': len(prod), 'compiler_dependency_source_count': len(local_source),
              'historical_hash_binding': False,
              'necessary_reverification': [
                  'Provider queue diagnostics ran at 12:50 UTC before the final 13:18 rebuild. Rerun the two isolated Debug diagnostics against the frozen Debug32/Debug64 binaries if accepting them for this checkpoint; no real driver or high-frequency OS reuse claim follows.',
                  'Standalone 15-group dual-encoding resource checks predate the 13:17 catalog/resource regeneration. Repeat only compile_resources.py against frozen inputs if accepting that separate dual-encoding claim; final normal builds already compile the current resource inputs.',
                  'The existing 81-test/build/native logs have no run-time source/binary hash attestations. Timeline and dependency evidence are consistent, but a strict historical hash binding cannot be reconstructed. If required, rerun only the relevant check against this frozen manifest and record input/output hashes.'
              ]}
    save('closeout-provenance.json', report)
    print(json.dumps({'production_inputs': len(prod), 'dependencies': len(local_source), 'build_jobs': len(jobs),
                      'outputs': sum(len(j['outputs']) for j in jobs), 'stale_old_hashes': len(stale)}, indent=2))


def manifest():
    paths = sources()
    original = json.loads((OUT / 'closeout-production-baseline.json').read_text('utf-8'))
    now = {p.relative_to(ROOT).as_posix(): item(p) for p in production(paths)}
    assert {k: v['sha256'] for k, v in now.items()} == {k: v['sha256'] for k, v in original.items()}, 'Production input changed during closeout'
    dependencies = json.loads((OUT / 'closeout-build-dependencies.json').read_text('utf-8'))
    for group in ['tracking_logs', 'current_local_source_inputs']:
        for name, metadata in dependencies[group].items():
            assert digest(ROOT / name) == metadata['sha256'], name
    provenance = json.loads((OUT / 'closeout-provenance.json').read_text('utf-8'))
    for job in provenance['builds']:
        assert digest(ROOT / job['Log']) == job['log_sha256']
        for output in job['outputs']:
            assert digest(ROOT / output['path']) == output['sha256'], output['path']
    for result in provenance['native']:
        assert digest(ROOT / result['binary']) == result['sha256'], result['binary']
    modules = json.loads((OUT / 'closeout-loaded-modules-en.json').read_text('utf-8-sig'))
    assert len(modules['Modules']) == 13
    for module in modules['Modules']:
        assert digest(Path(module['Path'])) == module['Sha256'].lower(), module['Path']
    sections = {'source': {p.relative_to(ROOT).as_posix(): digest(p) for p in paths if p.is_file()},
                'binaries': {p.relative_to(ROOT).as_posix(): digest(p) for p in binaries()},
                'evidence': {p.relative_to(ROOT).as_posix(): digest(p) for p in OUT.rglob('*') if p.is_file()
                             and p.name != 'checkpoint-sha256.json' and '__pycache__' not in p.parts}}
    # Historical manifests are evidence too; only the live output excludes itself.
    for p in OUT.rglob('checkpoint-sha256.json'):
        if p != OUT / 'checkpoint-sha256.json':
            sections['evidence'][p.relative_to(ROOT).as_posix()] = digest(p)
    result = {'frozen_utc': datetime.now(timezone.utc).isoformat(),
              'baseline_commit': subprocess.run(['git', 'rev-parse', 'HEAD'], cwd=ROOT, capture_output=True, text=True, check=True).stdout.strip(),
              'production_source_frozen': True, 'production_unchanged_during_closeout': True,
              'historical_hash_binding': False,
              'exclusions': ['user .idea/', 'ignored build intermediates (selected dependency logs individually hashed in closeout-build-dependencies.json)', 'live checkpoint-sha256.json self hash'],
              **sections}
    save('checkpoint-sha256.json', result)
    # Verify every written hash by a second read; no new evidence file creates a cycle.
    for values in sections.values():
        for name, sha in values.items():
            assert digest(ROOT / name) == sha, name
    print(json.dumps({'sections': {k: len(v) for k, v in sections.items()},
                      'manifest_sha256': digest(OUT / 'checkpoint-sha256.json')}, indent=2))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--record', action='store_true')
    parser.add_argument('--manifest', action='store_true')
    args = parser.parse_args()
    assert args.record != args.manifest
    record() if args.record else manifest()
