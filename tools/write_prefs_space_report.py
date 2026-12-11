"""Audit the A3000/A4000T space and short-write suite and publish r24."""
import hashlib
import json
from pathlib import Path
import re
import shutil

from prepare_prefs_failure_media import ROOT, sha
from prepare_recovery_media import snapshot
from run_prefs_space import CASES, MACHINES


def read(path):
    return json.loads(path.read_text())


def first_snapshot(device):
    body = f'AMIGAROM-SCSI 2\n{device} 0 4000 900 1100\n'
    checksum = 2166136261
    for byte in body.encode():
        checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
    return f'{body}END 1 {checksum:08x}\n'


def audit_failure(serial, fixture):
    scenario, fault = fixture['scenario'], fixture['fault']
    if fault.isdigit():
        assert re.findall(r'^PREFS_VOLUME_FULL 0 (\d+)$', serial, re.M) in (['103'], ['221'])
        assert serial.splitlines().count(f'PREFS_FREE_BLOCKS {fault}') == 1
        phase, error = {
            ('first', '0'): ('temp-open', 221), ('first', '1'): ('temp-header', 103),
            ('first', '2'): ('main-copy', 221), ('replace', '0'): ('temp-open', 221),
            ('replace', '3'): ('backup-copy', 103), ('recover-bad', '0'): ('recover-copy', 221),
            ('recover-bad', '1'): ('recover-copy', 103),
        }[(scenario, fault)]
        assert 'PREFS_SHORT_WRITE' not in serial
    else:
        phase, error = fault, 0
        device = fixture['device']
        new = first_snapshot(device) if scenario == 'first' else snapshot(device, True)
        old = snapshot(device)
        if phase == 'temp-header':
            count = 15
        elif phase == 'temp-body':
            count = len(new) - 17
        elif phase == 'backup-copy':
            count = len(old) - 1
        elif scenario == 'recover-legacy':
            count = len(f'AMIGAROM-SCSI 1\n{device} 0 3000 800 1000\n')
        elif scenario == 'recover-bad':
            count = len(old) - 1
        else:
            count = len(new) - 1
        assert re.findall(r'^PREFS_SHORT_WRITE (\S+) (\d+)$', serial, re.M) == [(phase, str(count))]
        assert 'PREFS_VOLUME_FULL' not in serial
    assert f'SCSIPrefs: snapshot write failed at {phase} (DOS error {error})' in serial
    assert 'incomplete destination needs inspection' not in serial


def main():
    analysis = ROOT/'analysis'
    directory = analysis/'emulator/prefs-r24-audited'
    media = read(directory/'media.json')
    execution = read(directory/'execution.json')
    baseline = read(analysis/'emulator/prefs-failures.json')
    fixtures = {fixture['name']: fixture for fixture in media['fixtures']}
    expected = {f'{machine}-{scenario}-{fault}' for machine, *_ in MACHINES
                for scenario, faults in CASES.items() for fault in faults}
    assert set(fixtures) == expected
    assert len(execution) == 2 * len(expected)
    results = {(run['fixture'], run['phase']): run for run in execution}
    assert set(results) == {(name, phase) for name in expected for phase in ('test', 'restart')}
    for source, digest in media['source_sha256'].items():
        frozen = ROOT/'artifacts/prefs-r24/sources'/source
        path = frozen if source == 'scsi_prefs.c' and frozen.exists() else ROOT/'tools'/source
        assert sha(path) == digest
    baseline_package = ROOT/'artifacts/prefs-r23'
    for sub, names, variant in [('', ('aros-amiga-m68k-rom.bin', 'aros-amiga-m68k-ext.bin'), 'general'),
                                 ('cdtv', ('aros-cdtv-rom.bin', 'aros-cdtv-ext.bin'), 'cdtv')]:
        assert [sha(baseline_package/sub/name) for name in names] == baseline['banks'][variant]
    release = media['binaries']['SCSIPrefs']
    release_path = Path(release['path'])
    assert sha(release_path) == release['sha256']
    assert b'PREFS_SHORT_WRITE' not in release_path.read_bytes()
    checks = 0
    rows = []
    for name, fixture in sorted(fixtures.items()):
        source = Path(fixture['image'])
        assert sha(source) == fixture['sha256']
        for phase in ('test', 'restart'):
            record = results[name, phase]
            run = directory/record['name']
            assert record['guest_smoke_pass'] and not record['guest_checks_failed'], record['name']
            assert record['exit_code'] == 0 and not record['simulated_powercut']
            assert record['explicit_rom_load_verified'] and record['profile'] == fixture['profile']
            assert record['native_controller'] == fixture['controller']
            assert not any(record[key] for key in ('storage_test_enabled', 'dma_test_enabled', 'irq_test_enabled', 'stress_test_enabled'))
            assert record['emulator_sha256'] == baseline['emulator_build']['binary_sha256']
            assert [record['rom_sha256'], record['ext_sha256']] == baseline['banks']['general']
            assert [sha(run/file) for file in ('input-main.bin', 'input-extension.bin')] == baseline['banks']['general']
            assert sha(run/'native-test.hdf') == record['hardfile_output_sha256']
            input_hash = fixture['sha256'] if phase == 'test' else results[name, 'test']['hardfile_output_sha256']
            assert record['hardfile_input_sha256'] == input_hash
            assert sha(run/f'extra-{fixture["peer"]}.hdf') == fixture['sha256']
            with source.open('rb') as original, (run/'native-test.hdf').open('rb') as resulting:
                assert original.read(65536) == resulting.read(65536)
            for observation in record['observations']:
                assert sha(run/observation['screenshot']) == observation['sha256']
            serial = (run/'guest-serial.log').read_text(errors='replace')
            assert not any(s in serial for s in ('FAIL ', 'Software Failure!', 'Bus Error!')), record['name']
            assert serial.splitlines().count('AMIGAROM_GUEST_TEST_PASS') == 1
            count = sum(line.startswith('PASS ') for line in serial.splitlines())
            assert count == record['guest_checks_passed'] and count >= (10 if phase == 'test' else 5)
            if phase == 'test':
                audit_failure(serial, fixture)
            else:
                assert count == 5 and 'PASS fresh emulator loads production snapshot' in serial
                assert 'PREFS_SHORT_WRITE' not in serial and 'PREFS_VOLUME_FULL' not in serial
            extracted = run/'partition-extracted'
            for binary, identity in media['binaries'].items():
                assert sha(extracted/'C'/binary) == identity['sha256']
            wanted = first_snapshot(fixture['device']) if fixture['scenario'] == 'first' else snapshot(fixture['device'], True)
            assert (extracted/'S/SCSI.prefs').read_bytes() == wanted.encode()
            assert not any((extracted/'S'/file).exists() for file in ('SCSI.prefs.tmp', 'SCSI.prefs.bak', 'filler', 'filler-tail'))
            bad = extracted/'S/SCSI.prefs.bad'
            if fixture['scenario'] == 'recover-bad':
                assert bad.read_bytes() == b'damaged main\n'
            else:
                assert not bad.exists()
            checks += count
            rows.append(dict(fixture=name, phase=phase, checks=count, run=str(run.relative_to(analysis)),
                             image_input=input_hash, image_output=record['hardfile_output_sha256']))

    package = ROOT/'artifacts/prefs-r24'
    if not package.exists():
        shutil.copytree(baseline_package, package)
        shutil.copyfile(ROOT/'tools/scsi_prefs.c', package/'sources/scsi_prefs.c')
    shutil.copyfile(release_path, package/'SCSIPrefs')
    manifest = read(baseline_package/'SCSIPrefs-manifest.json')
    manifest.update(date='2026-11-23', milestone='r24 disk-full and short-write recovery', binary_sha256=release['sha256'],
                    source_files={name: media['source_sha256'][name] for name in ('scsi_prefs.c', 'native_scsi_deadlines.h')},
                    recipe='tools/run_prefs_space.py and tools/write_prefs_space_report.py',
                    fault_injection='Short writes are injected only by SCSIPrefsTest, which is separate from this package.')
    (package/'SCSIPrefs-manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    guide = (baseline_package/'SCSIPrefs-README.md').read_text().replace('SCSIPrefs r23', 'SCSIPrefs r24')
    guide += ('\nA failed snapshot write identifies the affected step and includes the DOS error code. '
              'Free space before retrying a save or recovery. A failed write removes its new incomplete file '
              'and preserves the complete source. If removal fails, inspect that destination before retrying.\n')
    (package/'SCSIPrefs-README.md').write_text(guide)

    summary = dict(date='2026-11-23', current_build='artifacts/prefs-r24', banks=baseline['banks'],
                   emulator_sha256=baseline['emulator_build']['binary_sha256'], utility=manifest,
                   validated_runs=len(rows), guest_checks_total=checks, disk_full_cases=14, short_write_cases=18,
                   cold_restarts=32, all_final_runs_passed=True, cases=rows,
                   historical_report_sha256=hashlib.sha256((analysis/'emulator/prefs-failures.json').read_bytes()).hexdigest())
    (analysis/'emulator/prefs-space.json').write_text(json.dumps(summary, indent=2) + '\n')
    index_path = analysis/'emulator/compatibility.json'
    index = read(index_path)
    index.update(prefs_space=summary, current_build=summary['current_build'], latest_validation='prefs_space')
    index_path.write_text(json.dumps(index, indent=2) + '\n')

    report = [
        '# SCSIPrefs disk-full and short-write recovery', '',
        f'Tested 23 November 2026 on A3000 and A4000T with NTSC timing. All **{len(rows)} emulator launches passed {checks} guest checks**. The suite covers 14 real OFS out-of-space failures and 18 injected short writes. Each case ends with a fresh emulator process loading the recovered settings.', '',
        'An interrupted copy could leave a partial destination in place after the utility returned failure. When a damaged main file had already been quarantined, recovery refused to overwrite that quarantine and the partial main blocked retry. The utility now closes and removes the incomplete destination it created and keeps the source snapshot intact. It reports the step and DOS error, and flags cleanup errors for inspection. A short legacy version-1 copy can end at a valid record boundary, so cleanup also prevents a well-formed prefix from replacing the complete source during retry.', '',
        'The guest filled actual OFS partitions through DOS writes, checked the remaining free blocks, and ran the release utility against budgets of zero to three blocks. Exhaustion reached temporary file creation, header writing, backup copying, first-save main creation and backup restoration. OFS reported DOS error 221 for file creation and 103 for the tested data-block allocation failures. After freeing the filler blocks, the guest recovered the complete source or retried a first save, then wrote and loaded the expected final configuration.', '',
        'The test utility injects a positive short result by writing a prefix of the requested bytes. It exercises the temporary header and body, backup and main copies, and recovery from sealed backup, sealed temporary and legacy backup files. The legacy case writes one complete record from a two-record file. Both models verify that the failed operation leaves live settings intact, the recovered records are complete, and a peer disk remains byte-identical. The host audits the snapshots, directory entries, quarantine, program identities and exact disk lineage into the fresh process.', '',
        'The initial pilots used partitions too small for the host extractor to recognize. The audited suite uses 4 MiB RDB images with preallocated filler files, then exhausts the remaining blocks in the guest. The host extractor emits data-block warnings for the empty test stage marker. File-specific extraction reproduced those warnings on the marker, and the preference snapshot extracted with the expected bytes.', '',
        'Physical power loss during an incomplete copy, repeated storage transport errors and hard errors while removing a partial file remain open. The tests model short writes at the utility’s DOS write boundary and use actual filesystem exhaustion for the disk-full cases.', '',
        'Run `tools/run_prefs_space.py --output prefs-r24-audited --jobs 8` from WSL as root with the pinned SDK and FS-UAE. The output and media directories must be fresh. Run `tools/write_prefs_space_report.py` to audit and publish the accepted evidence.', '',
        '[Release package](../artifacts/prefs-r24/) · [Previous flush-error report](SCSIPREFS-FAILURES.md) · [Initial failing short writes](emulator/prefs-r24-pilot/) · [Fixture identities](emulator/prefs-r24-audited/media.json) · [Machine-readable validation](emulator/prefs-space.json) · [TODO](../TODO.md)', '',
        '| Fixture | Phase | Checks |', '|---|---|---:|',
    ]
    report.extend(f'| [{row["fixture"]}]({row["run"]}/run.json) | {row["phase"]} | {row["checks"]} |' for row in rows)
    (analysis/'SCSIPREFS-SPACE.md').write_text('\n'.join(report) + '\n', encoding='utf-8')
    print(f'Validated r24 on A3000 and A4000T with {len(rows)} launches and {checks} guest checks.')


if __name__ == '__main__':
    main()
