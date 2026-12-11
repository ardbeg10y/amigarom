"""Validate r23 first-save/failure/restart chains and update compatibility."""
from pathlib import Path
import argparse,json,re
from prepare_prefs_failure_media import ROOT,SAVE_FLUSH,RECOVER_FLUSH,sha
from prepare_recovery_media import SAVE_POINTS,snapshot
def read(p):return json.loads(p.read_text())
def one_snapshot(device):
    text=f'AMIGAROM-SCSI 2\n{device} 0 4000 900 1100\n';value=2166136261
    for b in text.encode():value=((value^b)*16777619)&0xffffffff
    return text+f'END 1 {value:08x}\n'
def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--revalidate-baseline',action='store_true');parser.add_argument('--audit-partial',action='store_true');args=parser.parse_args()
    if args.revalidate_baseline:
        from write_prefs_recovery_report import main as validate_r22
        import sys
        saved=sys.argv;sys.argv=[sys.argv[0],'--revalidate-baseline']
        try:validate_r22()
        finally:sys.argv=saved
    analysis=ROOT/'analysis';metadata=read(analysis/'prefs-failure-media.json');baseline=read(analysis/'emulator/prefs-recovery.json')
    retained=[r for r in baseline['cases'] if r['category']!='persistent_scsi_r22']
    assert len(retained)==50 and sum(r['guest_checks_passed'] for r in retained)==1813
    package=ROOT/'artifacts/prefs-r23';manifest=read(package/'SCSIPrefs-manifest.json')
    for name,identity in metadata['source_sha256'].items():
        source = package/'sources'/name if name=='scsi_prefs.c' else ROOT/'tools'/name
        assert sha(source)==identity
    for name,identity in manifest['source_files'].items():assert sha(package/'sources'/name)==identity
    assert sha(package/'SCSIPrefs')==metadata['binaries']['SCSIPrefs']['sha256']==manifest['binary_sha256']
    assert metadata['binaries']['SCSIPrefsTest']['defines']==['-DSCSIPREFS_TEST'] and not metadata['binaries']['SCSIPrefs']['defines']
    assert not (package/'SCSIPrefsTest').exists()
    assert b'PREFS_FAULT' not in (package/'SCSIPrefs').read_bytes() and b'PREFS_CRASH_READY' not in (package/'SCSIPrefs').read_bytes()
    assert [sha(package/n) for n in ('aros-amiga-m68k-rom.bin','aros-amiga-m68k-ext.bin')]==baseline['banks']['general']
    assert [sha(package/'cdtv'/n) for n in ('aros-cdtv-rom.bin','aros-cdtv-ext.bin')]==baseline['banks']['cdtv']
    directory=analysis/'emulator/prefs-r23-accepted-final';execution=read(directory/'execution.json');fixtures={f['name']:f for f in metadata['fixtures']}
    assert len(fixtures)==80 and len({r['name'] for r in execution})==len(execution)
    if not args.audit_partial:assert len(execution)==182
    records={r['name']:r for r in execution};completed=[];cuts=[]
    for f in fixtures.values():assert sha(Path(f['image']))==f['sha256']
    for record in execution:
        f=fixtures[record['fixture']];phase=record['phase'];path=directory/record['name'];run=read(path/'run.json')
        serial=(path/'guest-serial.log').read_text(errors='replace');log=(path/'emulator-stdout.log').read_text(errors='replace')
        assert record['launcher_returncode']==0 and run['profile']==f['profile'] and run['explicit_rom_load_verified'],record['name']
        assert run['emulator_sha256']==baseline['emulator_build']['binary_sha256']
        assert [run['rom_sha256'],run['ext_sha256']]==baseline['banks']['general']
        assert sha(path/'input-main.bin')==run['rom_sha256'] and sha(path/'input-extension.bin')==run['ext_sha256']
        assert run['storage_test_enabled']==(f['kind']=='drive') and not any(run[k] for k in ('dma_test_enabled','irq_test_enabled','stress_test_enabled'))
        assert not run['guest_checks_failed'] and 'AMIGAROM_GUEST_TEST_FAIL' not in serial,record['name']
        assert not any(s in serial+log for s in ('Software Failure!','Bus Error!','PREFS_ARM_FAILED')),record['name']
        assert record['input_sha256']==run['hardfile_input_sha256'] and record['output_sha256']==run['hardfile_output_sha256']==sha(path/'native-test.hdf')
        if phase in ('cut','failure','warm'):assert record['input_sha256']==f['sha256']
        else:
            previous=f['name']+('-cut' if phase=='restore' else '-restore' if f['mode']=='first' else '-warm' if f['mode']=='persist' else '-failure')
            assert record['input_sha256']==records[previous]['output_sha256']==sha(directory/previous/'native-test.hdf')
        for disk in run['extra_hardfiles']:assert disk['input_sha256']==disk['output_sha256']==f['sha256']
        with (path/'native-test.hdf').open('rb') as stream:prefix=stream.read(65536)
        with Path(f['image']).open('rb') as stream:assert prefix==stream.read(65536),record['name']
        for observation in run['observations']:assert sha(path/observation['screenshot'])==observation['sha256']
        extracted=path/'partition-extracted'
        for binary in ('SCSIPrefs','GuestPersistence') if f['mode']=='persist' else ('SCSIPrefs','SCSIPrefsTest','GuestPrefsFailures'):
            assert sha(extracted/'C'/binary)==metadata['binaries'][binary]['sha256']
        expected=7 if phase=='cut' else 12 if phase=='restore' else 41 if phase=='warm' else (10 if f['mode']=='persist' else 7) if phase=='cold' else 17+(f['point']=='recover-quarantine')+2*(f['kind']=='drive')
        assert run['guest_checks_passed']==expected==sum(s.startswith('PASS ') for s in serial.splitlines()),(record['name'],run['guest_checks_passed'],expected)
        row=dict(label=record['name'],category='prefs_failures_r23',directory=str(path.relative_to(analysis)),fixture=f['name'],phase=phase,profile=f['profile'],guest_checks_passed=expected,input_sha256=record['input_sha256'],output_sha256=record['output_sha256'])
        if phase=='cut':
            marker='PREFS_CRASH_READY '+f['point'];assert run['simulated_powercut'] and run['exit_code']==-9 and not run['guest_smoke_pass']
            assert run['powercut_marker']==marker and serial.splitlines().count(marker)==1 and 'AMIGAROM_GUEST_TEST_PASS' not in serial
            cuts.append(row);continue
        assert not run['simulated_powercut'] and run['exit_code']==0 and run['guest_smoke_pass']
        saved=(extracted/'S/SCSI.prefs').read_text()
        assert saved==(one_snapshot(f['device']) if f['mode']=='first' else snapshot(f['device'],unit=f['unit']) if f['mode']=='persist' else snapshot(f['device'],True)),record['name']
        assert not (extracted/'S/SCSI.prefs.tmp').exists() and not (extracted/'S/SCSI.prefs.bak').exists(),record['name']
        if f['point']=='recover-quarantine':assert (extracted/'S/SCSI.prefs.bad').read_bytes()==b'damaged main'
        if phase=='failure':
            kind={'before':1,'after':2,'drive':3}[f['kind']]
            assert re.findall(r'^PREFS_FAULT (\S+) (\d+)$',serial,re.M)==[(f['point'],str(kind))]
            results=re.findall(r'^PREFS_REAL_FLUSH (\S+) (\d+)$',serial,re.M)
            assert results==([] if f['kind']=='before' else [(f['point'],'0' if f['kind']=='after' else '100')]),(record['name'],results)
            if f['kind']!='drive':
                output=(extracted/'S/fault-output').read_text();assert 'volume flush failed at '+f['point'] in output
            injections=re.findall(r'STORAGE_TEST event=inject image=(\S+) lun=(\d+) lba=(\d+) value=(\d+)',log)
            assert injections==([(str(path/'native-test.hdf'),'0','56','8')] if f['kind']=='drive' else []),(record['name'],injections)
            if f['kind']=='drive':
                assert re.search(r'STORAGE_TEST event=sync_cache image='+re.escape(str(path/'native-test.hdf'))+r' lun=0 lba=0 value=1',log)
            row.update(failure_kind=f['kind'],failed_phase=f['point'],native_error_propagated=f['kind']=='drive')
        if phase=='warm':assert all(s in serial for s in ('PERSIST_REBOOT_READY','PERSIST_WARM_RESTORE_PASS'))
        if phase=='cold' and f['mode']=='persist':assert 'PERSIST_COLD_RESTORE_PASS' in serial
        completed.append(row)
    if args.audit_partial:
        print(f'Audited {len(completed)} completed workloads and {len(cuts)} deliberate cuts; no reports published.');return
    assert len(cuts)==22 and sum(r['guest_checks_passed'] for r in cuts)==154
    assert len(completed)==160 and sum(r['guest_checks_passed'] for r in completed)==1960
    for machine in ('wd','ncr'):
        group=[fixtures[r['fixture']] for r in cuts if r['fixture'].startswith(machine+'-')]
        assert {f['point'] for f in group}==set(SAVE_POINTS)
        group=[fixtures[r['fixture']] for r in completed if r['phase']=='failure' and r['fixture'].startswith(machine+'-')]
        assert {(f['point'],f['kind']) for f in group}=={(point,kind) for point in SAVE_FLUSH+RECOVER_FLUSH for kind in ('before','after','drive')}
    summary=dict(date='2026-11-21',current_build='artifacts/prefs-r23',banks=baseline['banks'],emulator_build=baseline['emulator_build'],
        source_revision=baseline['source_revision'],persistent_utility=manifest,baseline_summary_sha256=sha(analysis/'emulator/prefs-recovery.json'),
        retained_rom_only_runs=50,retained_rom_only_checks=1813,new_launches=182,new_assertions=2114,new_completed_runs=160,new_completed_checks=1960,
        deliberate_crash_runs=22,deliberate_crash_checks=154,native_flush_failure_cases=18,simulated_boundary_failure_cases=36,
        validated_runs=210,guest_checks_total=3773,all_final_runs_passed=True,expected_negative_controls=9,cases=retained+completed,deliberate_crashes=cuts,
        fix='Retry the source volume barrier before rename/create so a prior failed native commit can clear OFS writefailed state.',
        excluded_diagnostics=[dict(directory='emulator/prefs-r23-final',reason='Redirected diagnostics onto failed volume; incomplete test.'),
            dict(directory='emulator/prefs-r23-verified',reason='Recovery after quarantine flush failure blocked by OFS writefailed; fixed with recover-source barrier.'),
            dict(directory='emulator/prefs-r23-source-fixed',reason='Host drive exhausted during evidence extraction; incomplete infrastructure run.')],
        limits=['Drive failure is one-shot medium-error sense on SYNCHRONIZE CACHE(10), armed by a test-only write to reserved LBA 56; no controller transport timeout or sector-write error is injected.',
            'Before/after cases inject a utility-boundary false return; they are not filesystem handler fault injection. After cases deliberately report failure despite a successful real flush.',
            'Only reserved fixture sectors model volatile cache data; preference filesystem sectors use normal backing I/O. Drive cases validate error propagation/retry, not physical persistence after a failed barrier.',
            'SIGKILL discards guest state; the host filesystem and drive remain powered. No torn-sector or physical power-loss proof.',
            'OFS and one process per preference file only. Repeated interruptions with quarantine collisions, disk-full/short-write handling and other filesystems remain open.',
            'Post-DOS disk-backed preferences; private per-attempt deadlines and existing NCR LUN/protocol/hardware limits remain.',
            'The 50 exact-ROM baseline runs are retained/revalidated evidence, not reruns. Old r22 utility runs and cuts remain historical and are excluded from the r23 current inventory.'])
    (analysis/'emulator/prefs-failures.json').write_text(json.dumps(summary,indent=2))
    index_path=analysis/'emulator/compatibility.json';index=read(index_path)
    index['prefs_failures']=summary
    if index.get('latest_validation')!='prefs_space':
        index.update(current_build=summary['current_build'],latest_validation='prefs_failures')
    index_path.write_text(json.dumps(index,indent=2))
    lines=['# SCSIPrefs first-save and flush-error compatibility','',
        'Validated **21 November 2026, r23**: **182 new emulator launches / 2,114 passing assertions**. These comprise 160 completed workloads / 1,960 checks and 22 deliberate SIGKILL runs / 154 pre-crash checks. Every accepted run passes its required assertions and exact-image audit.','',
        'The current [package](../artifacts/prefs-r23/), [utility guide](../artifacts/prefs-r23/SCSIPrefs-README.md), [frozen source](../artifacts/prefs-r23/sources/scsi_prefs.c), [manifest](../artifacts/prefs-r23/SCSIPrefs-manifest.json), [fixture identities](prefs-failure-media.json), [execution records](emulator/prefs-r23-accepted-final/execution.json), [machine-readable compatibility](emulator/prefs-failures.json) and [TODO](../TODO.md) preserve reproducible evidence. ROM banks and emulator are unchanged from r21/r22; this milestone updates the disk utility and its tests.','',
        'The 50 ROM/classic/storage/timing baseline runs / 1,813 checks retain their exact ROM and engine identities. They are revalidated evidence, not newly executed here. Adding the 160 new completed workloads gives **210 completed runs / 3,773 checks**, with 22 deliberate cuts / 154 assertions counted separately. The older r22 utility workload/cut inventory remains in the [historical recovery report](SCSIPREFS-RECOVERY.md), excluded from current totals. The nine historical expected-negative controls remain excluded.','',
        '## First save with no backup','',
        'Both emulated A3000 68030/MMU NTSC and A4000T 68040/MMU NTSC start without main, temporary or backup preferences. A first save stores one record (4000/900/1100 ms); peer target 2 retains defaults. The test binary blocks at an exact checkpoint, the host requires its serial marker and SIGKILL exit -9, and an exact hash-linked disk copy boots in a new process using the production utility. Each recovery is followed by a production save/load and another fresh-process verification.','',
        '| Save boundary | A3000 | A4000T | Required first-save recovery |','|---|---|---|---|']
    for point in SAVE_POINTS:
        outcome='fail closed, preserve incomplete evidence' if point in ('before-temp','partial-temp') else 'complete snapshot or fail closed' if point=='temp-closed' else 'restore complete sealed snapshot'
        lines.append(f'| `{point}` | pass | pass | {outcome} |')
    lines += ['',
        'When no complete candidate exists, the release utility returns 20 without changing runtime settings or deleting incomplete evidence. The test explicitly models inspection/removal of that evidence before retrying; it does not imply automatic deletion of incomplete first saves. A flushed sealed temporary snapshot is sufficient for recovery without a previous main/backup. Host extraction requires exact final one-record bytes and no staging entries; peer disk bytes must remain unchanged.','',
        '## Flush failures, retry and commit ambiguity','',
        'Every save/recovery volume barrier is tested on both controllers in three separate fresh-image cases: a simulated false return before the real flush; a simulated false return after a successful real flush; and an actual one-shot SCSI cache-flush failure. The first two are utility-boundary error models. They do not impersonate a real filesystem handler failure.','',
        'The drive case uses the already validated opt-in emulator storage fixture: the instrumented utility writes reserved LBA 56 immediately before the selected ACTION_FLUSH. SYNCHRONIZE CACHE(10) then returns a medium-error sense response. The native WD/NCR driver returns failure, OFS ACTION_FLUSH reports ERROR_UNKNOWN (100), and SCSIPrefs returns 20. Logs must show exactly one LBA-56 medium-error injection on the primary image and the named failed phase. No emulator rebuild or new fault behavior is introduced. Preference filesystem data is outside the reserved trigger region.','',
        '| Volume barrier | Before-call model | After-success model | Native drive failure |','|---|---|---|---|']
    for point in SAVE_FLUSH+RECOVER_FLUSH:lines.append(f'| `{point}` | both pass | both pass | both pass |')
    lines += ['',
        'The 54 failure cases verify return code 20, unchanged runtime policy, a surviving exact old/new snapshot, production recovery/load, staging cleanup and a subsequent successful production save/load. Quarantine cases retain damaged-main evidence. Drive cases restore and read back the reserved sector and successfully retry native cache synchronization. Every failure case then boots its exact saved image in a second emulator process and restores both records. Host validation checks peer-image identity, unchanged RDB/reserved prefix, file bytes, embedded binary identities and screenshots.','',
        'The initial drive test at recover-quarantine exposed a real recovery bug: OFS sets writefailed when native CMD_UPDATE fails. The backup remains readable, but creating the restored main is refused while that flag remains set. SCSIPrefs now retries an explicit recover-source ACTION_FLUSH before renaming or creating files from a fallback candidate. A successful commit clears the filesystem state; another failure returns immediately with the candidates intact. The new source barrier is also tested in all three failure modes on both controllers. [Original failing run](emulator/prefs-r23-verified/wd-recover-recover-quarantine-drive-failure/run.json), [original source](build/scsi-prefs-before-source-fix.c) and [fixture identities](prefs-failure-media-before-source-fix.json) remain diagnostic evidence outside accepted totals.','',
        'The utility previously reported only a generic unavailable/invalid-file error. It now names the failed volume phase and directs the user to inspect/recover saved copies. A failed barrier can occur after new preferences reached storage; failure does not promise rollback to old values. Tests require old policy after save-temp/save-backup failure, new policy after save-main/save-cleanup failure, and old policy after the prepared recovery failures. `recover` and `save` never apply runtime policy themselves.','',
        'An initial test attempt redirected diagnostics onto the same volume whose native cache flush had failed. That output write blocked before the utility could return, so it was an incomplete test, not an accepted failure/recovery result. Final drive cases keep diagnostics on the console and use the serial failure trace; before/after models also verify the captured diagnostic text. [Initial diagnostic output test](emulator/prefs-r23-final/), [original fixture identity](prefs-failure-media-output-diagnostic.json), and [original test source](build/guest-prefs-failures-output-diagnostic.c) remain preserved outside totals. Output redirection onto a failed volume remains a caller limitation.','',
        'A later sweep exhausted the host Windows drive while extracting an image and is excluded as incomplete [host infrastructure evidence](build/prefs-r23-source-fixed.log). Generated emulator evidence was losslessly compressed in place; the final runner compresses closed HDF/partition images with NTFS compression and checks their original byte hashes. No historical image or log was deleted. This storage change affects host evidence allocation, not guest filesystem or emulator fault behavior.','',
        'Eight additional regression launches use the production utility on A3000 target 0/LUN 0 and LUN 1, and A4000T MMU/non-MMU. They pass 204 merge/validation/save/reset/restart checks, retaining version-1 CRLF input, exact version-2 output and MMU reset coverage. The production package excludes the instrumented binary and exposes no fault-injection commands.','',
        '## Scope and reproduction','',
        'This milestone tests one-shot drive cache-flush errors through OFS, not disk-full writes, short writes, persistent flush failures, transport failures, arbitrary instruction crashes or physical power loss. Repeated interruptions with existing quarantine evidence, concurrent access and other filesystems remain open. The existing native device/ROM/protocol limits remain unchanged.','',
        'In WSL, use the pinned AROS SDK with `tools/prepare_prefs_failure_media.py`, then run `tools/run_prefs_failures.py` as root. Build the release package with `tools/package_prefs_failures.py` and validate with `tools/write_prefs_failure_report.py --revalidate-baseline`. Media, run and package destinations must be fresh; use explicit output options and update the accepted validator path when producing a new evidence set. [Emulator manifest](emulator/emulator-deadline-build.json).','',
        '## Accepted evidence','',
        '| Run | Checks | Outcome |','|---|---:|---|']
    for row in sorted(completed+cuts,key=lambda r:r['label']):lines.append(f'| [{row["label"]}]({row["directory"]}/run.json) | {row["guest_checks_passed"]} | '+('intentional SIGKILL; paired recovery' if row['phase']=='cut' else 'completed pass')+' |')
    (analysis/'SCSIPREFS-FAILURES.md').write_text('\n'.join(lines)+'\n')
    print('Validated r23: 160 completed runs / 1960 checks; 22 cuts / 154 checks; retained ROM baseline 50 / 1813.')
if __name__=='__main__':main()
