"""Check source preservation, catalog invariants and saved static probe coverage."""
from pathlib import Path
import hashlib
import json
import subprocess
import sys

root = Path(__file__).resolve().parent.parent
d = json.loads((root / 'analysis/catalog.json').read_text(encoding='utf-8'))
source = Path(d['source_root'])
changed = []
for f in d['files']:
    path = source / f['path']
    if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != f['sha256']:
        changed.append(f['path'])
assert not changed, 'Source files changed: ' + repr(changed)
assert not d['errors'], d['errors']
assert len({i['sha256'] for i in d['images']}) == len(d['images'])
for i in d['images']:
    assert i['resident_count'] == len(i['residents'])
    for r in i['residents']:
        assert r['offset'] + int(r['inferred_base'], 16) == int(r['address'], 16)
        if r['autoinit']:
            vectors = r['autoinit']['vectors']
            assert vectors['status'] == 'terminated'
            assert vectors['count'] == len(vectors['entries'])
            assert [v['lvo'] for v in vectors['entries']] == [-6 * n for n in range(1, vectors['count'] + 1)]
tests = subprocess.run([sys.executable, '-m', 'unittest', 'discover', '-s', 'tools', '-v'], cwd=root, capture_output=True, text=True)
assert tests.returncode == 0, tests.stdout + tests.stderr
probes = []
for path in sorted((root / 'private').glob('*-boot.txt')):
    text = path.read_text(encoding='utf-8')
    facts = dict(line.split('=', 1) for line in text.splitlines() if '=' in line)
    instructions = [line for line in text.splitlines() if line and line[0].isdigit() and ' ' in line]
    assert facts['language'] == '68000:BE:32:default'
    assert instructions
    probes.append({'file': path.name, 'sha256': hashlib.sha256(path.read_bytes()).hexdigest(),
                   'mapped_bank_start': facts['mapped_bank_start'], 'header_jump': facts['header_jump'],
                   'instruction_count': len(instructions), 'coverage': facts['coverage'],
                   'authority': facts['authority']})
assert len(probes) == 7, 'Expected seven bounded static probes'
result = {'source_files_rehashed_unchanged': len(d['files']), 'catalog_invariants': 'pass',
          'synthetic_tests': tests.stderr.strip(), 'probes': probes,
          'full_aros_build': 'not-run', 'emulator_or_hardware_boot': 'not-run'}
(root / 'analysis/validation.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
print('Verified original source hashes, catalog invariants, synthetic tests and seven saved Ghidra startup probes.')
