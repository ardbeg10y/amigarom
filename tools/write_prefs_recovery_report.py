"""Validate every r22 crash/reboot link and publish compatibility evidence."""
from pathlib import Path
import argparse,hashlib,json
from prepare_recovery_media import ROOT,SAVE_POINTS,RECOVERY_POINTS,snapshot
def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def read(path):return json.loads(path.read_text())
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--revalidate-baseline',action='store_true');args=p.parse_args()
    if args.revalidate_baseline:
        from write_ntsc_prefs_report import write_ntsc_prefs_report
        write_ntsc_prefs_report()
    analysis=ROOT/'analysis';baseline_path=analysis/'emulator/ntsc-persistence.json';baseline=read(baseline_path)
    assert baseline['validated_runs']==58 and baseline['guest_checks_total']==2017 and baseline['all_final_runs_passed']
    retained=[r for r in baseline['cases'] if r['category']!='persistent_scsi']
    assert len(retained)==50 and sum(r['guest_checks_passed'] for r in retained)==1813
    package=ROOT/'artifacts/recovery-r22';manifest=read(package/'SCSIPrefs-manifest.json');metadata=read(analysis/'prefs-recovery-media.json')
    for name,identity in metadata['source_sha256'].items():
        source=ROOT/'artifacts/recovery-r22/sources'/name if name=='scsi_prefs.c' else ROOT/'tools'/name
        assert sha(source)==identity
    assert sha(package/'SCSIPrefs')==manifest['binary_sha256']==metadata['binaries']['SCSIPrefs']['sha256']
    for name,identity in manifest['source_files'].items():assert sha(package/'sources'/name)==identity
    assert metadata['binaries']['SCSIPrefsTest']['defines']==['-DSCSIPREFS_TEST']
    assert not metadata['binaries']['SCSIPrefs']['defines'] and not (package/'SCSIPrefsTest').exists()
    for sub,names,identities in [('',('aros-amiga-m68k-rom.bin','aros-amiga-m68k-ext.bin'),baseline['banks']['general']),('cdtv',('aros-cdtv-rom.bin','aros-cdtv-ext.bin'),baseline['banks']['cdtv'])]:
        assert [sha(package/sub/name) for name in names]==identities
    directory=analysis/'emulator/recovery-r22-copy-final';execution=read(directory/'execution.json');fixtures={f['name']:f for f in metadata['fixtures']}
    assert len(fixtures)==38 and len(execution)==74 and len({r['name'] for r in execution})==74
    for fixture in fixtures.values():assert sha(Path(fixture['image']))==fixture['sha256']
    rows=[];cuts=[]
    for record in execution:
        f=fixtures[record['fixture']];phase=record['phase'];path=directory/record['name'];run=read(path/'run.json')
        serial=(path/'guest-serial.log').read_text(errors='replace');log=(path/'emulator-stdout.log').read_text(errors='replace')
        assert record['launcher_returncode']==0 and run['profile']==f['profile'] and run['explicit_rom_load_verified']
        assert [run['rom_sha256'],run['ext_sha256']]==baseline['banks']['general']
        assert run['emulator_sha256']==baseline['emulator_build']['binary_sha256']
        assert not any(run[k] for k in ('storage_test_enabled','dma_test_enabled','irq_test_enabled','stress_test_enabled'))
        assert not run['guest_checks_failed'] and 'AMIGAROM_GUEST_TEST_FAIL' not in serial
        assert not any(s in serial+log for s in ('Software Failure!','Bus Error!'))
        assert sha(path/'input-main.bin')==run['rom_sha256'] and sha(path/'input-extension.bin')==run['ext_sha256']
        assert sha(path/'native-test.hdf')==record['output_sha256']==run['hardfile_output_sha256']
        assert record['input_sha256']==run['hardfile_input_sha256']
        if phase in ('restore','cold'):
            previous=directory/(f['name']+('-cut' if phase=='restore' else '-warm'))
            assert sha(previous/'native-test.hdf')==record['input_sha256']
        else:assert record['input_sha256']==f['sha256']
        expected_checks=7 if phase=='cut' and f['mode']=='save' else 5 if phase=='cut' else 14 if phase=='restore' else 20 if phase=='edges' else 41 if phase=='warm' else 10
        assert run['guest_checks_passed']==expected_checks==sum(s.startswith('PASS ') for s in serial.splitlines())
        assert sha(path/'partition-extracted/C/SCSIPrefs')==manifest['binary_sha256']
        if f['mode']!='persist':assert sha(path/'partition-extracted/C/SCSIPrefsTest')==metadata['binaries']['SCSIPrefsTest']['sha256']
        if f['mode']=='persist':assert sha(path/'partition-extracted/C/GuestPersistence')==metadata['binaries']['GuestPersistence']['sha256']
        else:assert sha(path/'partition-extracted/C/GuestPrefsRecovery')==metadata['binaries']['GuestPrefsRecovery']['sha256']
        for disk in run['extra_hardfiles']:assert disk['input_sha256']==disk['output_sha256']==f['sha256']
        for observation in run['observations']:assert sha(path/observation['screenshot'])==observation['sha256']
        row=dict(label=record['name'],category='interrupted_save' if phase=='cut' else 'persistent_scsi_r22',directory=str(path.relative_to(analysis)),
            fixture=record['fixture'],phase=phase,guest_checks_passed=expected_checks,profile=f['profile'],input_sha256=record['input_sha256'],output_sha256=record['output_sha256'])
        if phase=='cut':
            marker='PREFS_CRASH_READY '+f['point']
            assert run['simulated_powercut'] and record['cut'] and run['exit_code']==-9 and not run['guest_smoke_pass']
            assert run['powercut_marker']==marker and serial.splitlines().count(marker)==1
            assert 'AMIGAROM_GUEST_TEST_PASS' not in serial
            cuts.append(row)
        else:
            assert not run['simulated_powercut'] and run['exit_code']==0 and run['guest_smoke_pass']
            if phase in ('restore','warm','cold'):
                s=(path/'partition-extracted/S/SCSI.prefs').read_text()
                if phase=='restore':assert s==snapshot(f['device'],True)
                else:assert s==snapshot(f['device'],unit=f['unit'])
                assert not (path/'partition-extracted/S/SCSI.prefs.tmp').exists() and not (path/'partition-extracted/S/SCSI.prefs.bak').exists()
            if phase=='restore' and (path/'partition-extracted/S/SCSI.prefs.bad').exists():
                bad=(path/'partition-extracted/S/SCSI.prefs.bad').read_bytes()
                assert bad==(b'damaged main' if f['point']=='recover-quarantine' else (directory/(f['name']+'-cut')/'partition-extracted/S/SCSI.prefs').read_bytes())
            if phase=='warm':assert 'PERSIST_WARM_RESTORE_PASS' in serial and 'PERSIST_REBOOT_READY' in serial
            if phase=='cold':assert 'PERSIST_COLD_RESTORE_PASS' in serial
            rows.append(row)
    assert len(cuts)==32 and len(rows)==42
    assert sum(r['guest_checks_passed'] for r in cuts)==204 and sum(r['guest_checks_passed'] for r in rows)==692
    for machine in ('wd','ncr'):
        assert {r['fixture'] for r in cuts if r['fixture'].startswith(machine+'-save-')}=={machine+'-save-'+point for point in SAVE_POINTS}
        assert {r['fixture'] for r in cuts if r['fixture'].startswith(machine+'-recover-')}=={machine+'-recover-'+point for point in RECOVERY_POINTS}
    summary=dict(date='2026-11-19',current_build='artifacts/recovery-r22',rom_banks_unchanged_from='artifacts/prefs-r21',banks=baseline['banks'],
        emulator_build=baseline['emulator_build'],source_revision=baseline['source_revision'],persistent_utility=manifest,
        baseline_summary_sha256=sha(baseline_path),retained_rom_only_runs=50,retained_rom_only_checks=1813,
        new_completed_runs=42,new_completed_checks=692,deliberate_crash_runs=32,deliberate_crash_checks=204,new_launches=74,new_assertions=896,
        validated_runs=92,guest_checks_total=2505,all_final_runs_passed=True,expected_negative_controls=9,
        cases=retained+rows,deliberate_crashes=cuts,
        excluded_diagnostics=[dict(directory='emulator/recovery-r22-final',failed_expectations=4,reason='Unflushed OFS rename loses old candidate; source retention fixed.'),
            dict(directory='emulator/recovery-r22-fixed',failed_expectations=2,reason='Backup-only restoration succeeds; test corrected to accept and verify exact empty-main quarantine.'),
            dict(directory='emulator/recovery-r22-accepted',failed_guest_assertions=0,failed_host_metadata_audits=2,reason='Unflushed replacement rename leaves an unreadable temporary directory entry; replacement changed to copy.')],
        limits=['Exact r21 ROM/engine identities retain 50 ROM/timing runs; these were revalidated, not re-executed for r22. Eight old-utility persistence runs are replaced by eight r22 runs.',
            'SIGKILL at guest operation boundaries on emulated OFS is not host/physical-drive power loss, torn-sector or arbitrary-instruction crash coverage.',
            'Only one process may load/save/recover a given file at a time; concurrent writers/readers are unsupported.',
            'Injected handler/drive flush errors, other filesystems, directory rename, disk-full and physical flush durability need separate tests.',
            'Version-1 main/backup files remain supported without checksums; only sealed version-2 temporary snapshots may be promoted.',
            'This utility does not repair arbitrary filesystem hash-chain corruption. Legacy images damaged by interrupted renames can need filesystem repair; quarantined partial files may trigger extractor warnings.',
            'Post-DOS disk-backed restore; initial boot uses defaults. Existing classic hardware, NCR LUN and protocol limits remain unchanged.'])
    (analysis/'emulator/prefs-recovery.json').write_text(json.dumps(summary,indent=2))
    index_path=analysis/'emulator/compatibility.json';index=read(index_path)
    index['prefs_recovery']=summary
    if index.get('latest_validation') not in ('prefs_failures','prefs_space'):
        index.update(current_build=summary['current_build'],latest_validation='prefs_recovery')
    index_path.write_text(json.dumps(index,indent=2))
    lines=['# SCSIPrefs interrupted-save recovery','',
        'Validated **19 November 2026, r22**. **74 new emulator launches / 896 passing guest assertions**: 32 deliberate SIGKILL runs (204 pre-crash assertions), 32 successful fresh-process recoveries (448), two recovery/format edge-case runs (40), and eight save/reset/restart regression runs (204). Deliberately terminated runs are counted separately from completed guest workloads. No accepted case reports a failed guest assertion or an unexpected guest fault.','',
        'The package is [artifacts/recovery-r22](../artifacts/recovery-r22/), with the [tested utility](../artifacts/recovery-r22/SCSIPrefs), [installation/recovery guide](../artifacts/recovery-r22/SCSIPrefs-README.md), [frozen source](../artifacts/recovery-r22/sources/scsi_prefs.c), and [utility manifest](../artifacts/recovery-r22/SCSIPrefs-manifest.json). ROM banks and emulator are byte-for-byte unchanged from r21. This milestone changes the disk utility only.','',
        'The r21 validators were rerun against retained evidence: 50 ROM/classic/storage/timing runs / 1,813 checks remain applicable by exact ROM and engine identity. They were not newly executed for r22. The eight r21 utility runs are superseded by eight new r22 utility regressions. The combined completed-workload inventory is **92 runs / 2,505 checks**, plus the 32 deliberate cuts / 204 checks. Nine historical negative controls remain excluded. See [r21 baseline](NTSC-SCSI-PERSISTENCE.md), [machine-readable evidence](emulator/prefs-recovery.json), and [TODO](../TODO.md).','',
        '## Recovery behavior and fixes','',
        'r21 refused existing `.tmp`/`.bak` files and left interrupted rename sequences for manual recovery. r22 automatically repairs them before load/save and adds `SCSIPrefs recover FILE`. Explicit recovery changes files only. A validated main file wins; otherwise a validated backup wins; otherwise a complete version-2 temporary snapshot is the last fallback. This deliberately prefers the previous committed configuration over an uncommitted replacement.','',
        'New saves include a record count and FNV-1a checksum over the header and complete record bytes. A truncated file ending after a valid record cannot masquerade as a complete temporary snapshot. Version-1 LF/CRLF main/backup files remain readable, but version-1 temporary files are never promoted. Malformed or missing candidates fail without applying runtime settings. Invalid main files are retained as `.bad`; an existing quarantine collision fails closed without overwriting any evidence.','',
        'The first sweep exposed a filesystem assumption: on OFS, an unflushed rename can make its only source unreadable after SIGKILL. Four initial recovery runs therefore restored a complete newer temporary snapshot instead of the expected old backup. Those failed expectations remain in [initial evidence](emulator/recovery-r22-final/execution.json), with the [initial source](build/scsi-prefs-r22-initial.c) and [identities](prefs-recovery-media-initial.json), excluded from accepted totals. More seriously, a backup-only recovery could have lost its only candidate if it renamed that candidate and crashed before flushing.','',
        'The final fix retains the last trustworthy sources: save writes/closes and flushes temporary data, copies the valid main to backup and flushes it before deleting the main and copying the replacement. Backup and temporary are removed only after the new main has been flushed. Recovery also copies its selected candidate and flushes the main before deleting staging copies. The final sweep adds a crash after main removal and uses backup-only fixtures for interrupted copy/restoration, so a newer temporary fallback cannot hide loss of the old candidate. Load still validates and opens/queries every unit before applying policy, with best-effort rollback on later application failure.','',
        'The next [diagnostic sweep](emulator/recovery-r22-fixed/execution.json) restored the old configuration correctly, but two backup-only tests incorrectly expected no quarantine. OFS exposed an empty unflushed main copy, which recovery correctly preserved as `.bad`. The test now compares quarantine contents with the exact interrupted main (also checked by the host), instead of requiring its absence. Those two diagnostic expectations are excluded; the final sweep uses the corrected test on both controllers.','',
        'A subsequent [host metadata audit](emulator/recovery-r22-accepted/execution.json) rejected two otherwise guest-passing replacement-rename cases: directory enumeration retained a stale temporary entry that could not be opened by name. Consequently the final implementation copies the replacement too. It performs no rename of a valid preference candidate; only invalid-main quarantine uses rename with an immediate flush. Final validation requires no temporary/backup entries in either guest lookup or host directory extraction. The diagnostic images remain preserved and excluded from accepted totals.','',
        '## Actual crash tests','',
        'Each save run starts with two sealed records: primary 3000/800/1000 ms and peer target 2 at 6000/1100/1300 ms. The replacement changes only primary to 4000/900/1100 ms. A separately compiled `SCSIPrefsTest` uses the same I/O path with a checkpoint that emits `PREFS_CRASH_READY <point>` and blocks. The host requires that exact marker and SIGKILL exit -9, then boots an exact hash-linked copy of the resulting disk in a new emulator process. All recovery and subsequent save/load operations use the production binary, whose embedded disk hash is checked. The production binary does not expose crash commands, and the test binary is excluded from the release package.','',
        '| Operation boundary | A3000 68030/MMU, NTSC | A4000T 68040/MMU, NTSC | Required restoration |','|---|---|---|---|']
    for point in SAVE_POINTS:
        expected='new' if point in ('main-flushed','backup-removed','done') else 'old or new complete snapshot' if point=='main-copied' else 'old'
        lines.append(f'| save: `{point}` | pass | pass | {expected} |')
    for point in RECOVERY_POINTS:lines.append(f'| recovery: `{point}` | pass | pass | old; retained quarantine for quarantine case |')
    lines += ['',
        'The pre-flush main copy permits either complete snapshot because metadata may already have reached backing storage. After main-flushed, the new snapshot is required. Every recovery verifies primary policy, unchanged peer policy, exact two-record file, removal of staging files, quarantine state, idempotent repeated recovery and a subsequent successful save/reload. Host validation also checks disk/binary/ROM/engine/screenshot hashes and peer-disk byte identity.','',
        'Each controller passes 20 additional checks covering legacy load/backup, main-vs-backup-vs-temporary precedence, damaged-main quarantine, quarantine collision, absent candidates, unsealed/truncated temporary files, checksum/count mismatch, unchanged runtime on failure, save after automatic recovery and disabled production crash commands. The eight regression launches cover A3000 units 0 and 10 (LUN 1), and A4000T with/without MMU, each across guest reset and a second emulator process. These retain the r21 malformed-file, merge/replacement, unit-validation, CRLF and reset checks with version-2 output and automatic stale-file cleanup.','',
        '## Reproduction and limits','',
        'Build media with `tools/prepare_recovery_media.py` in WSL using the pinned AROS toolchain; run `tools/run_prefs_recovery.py` as WSL root, package with `tools/package_recovery_prefs.py`, and validate with `tools/write_prefs_recovery_report.py --revalidate-baseline`. Output/media/package directories must be fresh; use the runner output option and update validator evidence paths for a new accepted run. [Fixture identities](prefs-recovery-media.json), [execution records](emulator/recovery-r22-copy-final/execution.json), [engine manifest](emulator/emulator-deadline-build.json).','',
        'SIGKILL discards guest filesystem state without a normal emulator shutdown. The host filesystem/page cache remains running; this does not simulate a physical drive or host power failure. Tests stop at selected operation boundaries, not every instruction or torn-sector boundary. OFS is the tested filesystem. The utility does not repair arbitrary filesystem hash-chain corruption in older damaged images. Quarantined partial files can trigger unADF data-block warnings; the valid main snapshot and embedded program bytes are verified independently. Handler/drive flush-error injection, disk-full behavior and concurrent access remain open; use one process at a time for a given preference file. FNV-1a is an integrity checksum, not authentication. Existing physical-ROM delivery, accelerator MMU, NCR LUN/protocol and broader software limitations remain unchanged.','',
        '## Accepted run evidence','',
        '| Run | Checks | Outcome |','|---|---:|---|']
    for row in sorted(rows+cuts,key=lambda r:r['label']):
        lines.append(f'| [{row["label"]}]({row["directory"]}/run.json) | {row["guest_checks_passed"]} | '+('intentional SIGKILL; restoration paired' if row['phase']=='cut' else 'completed pass')+' |')
    (analysis/'SCSIPREFS-RECOVERY.md').write_text('\n'.join(lines)+'\n')
    print('Validated r22: 42 completed new runs / 692 checks; 32 deliberate cuts / 204 checks; retained ROM baseline 50 / 1813.')
if __name__=='__main__':main()
