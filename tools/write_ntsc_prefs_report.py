"""Validate r21 PAL/NTSC timing, persistent settings and full classic regressions."""
from pathlib import Path
import hashlib,json,re,zlib
from write_deadline_report import write_deadline_report
from write_storage_recovery_report import ROOT,read,sha
from emulator_smoke import PROFILES

def write_ntsc_prefs_report():
    summary=write_deadline_report('r21')
    analysis=ROOT/'analysis';directory=analysis/'emulator/prefs-r21-new-final'
    timing=read(analysis/'ntsc-timing-media.json');prefs=read(analysis/'scsi-prefs-media.json')
    assert sha(ROOT/'tools/guest_ntsc_deadlines.c')==timing['source_sha256']
    for name,identity in prefs['source_sha256'].items():
        source=ROOT/'artifacts/prefs-r21/sources'/name if name=='scsi_prefs.c' else ROOT/'tools'/name
        assert sha(source)==identity
    fixtures={True:{m['name']:m for m in timing['fixtures']},False:{m['name']:m for m in prefs['fixtures']}}
    for group in fixtures.values():
        for f in group.values():assert sha(Path(f['image']))==f['sha256']
    package=ROOT/'artifacts/prefs-r21'
    tool=read(package/'SCSIPrefs-manifest.json')
    assert sha(package/'SCSIPrefs')==tool['binary_sha256']==prefs['binaries']['SCSIPrefs']['sha256']
    for name,identity in tool['source_files'].items():assert sha(package/'sources'/name)==identity
    execution=read(directory/'execution.json')
    assert len(execution)==14 and all(r['launcher_returncode']==0 and r['guest_pass'] for r in execution)
    assert sum(r['timing'] for r in execution)==6
    assert sum(r['phase']=='guest-reset' for r in execution)==sum(r['phase']=='cold' for r in execution)==4
    rows=[]
    for case in execution:
        path=directory/case['name'];run=read(path/'run.json');is_timing=case['timing'];phase=case['phase']
        serial=(path/'guest-serial.log').read_text(errors='replace');log=(path/'emulator-stdout.log').read_text(errors='replace')
        assert [run['rom_sha256'],run['ext_sha256']]==summary['banks']['general']
        assert run['emulator_sha256']==summary['emulator_build']['binary_sha256'] and run['exit_code']==0
        assert run['explicit_rom_load_verified'] and run['guest_smoke_pass'] and not run['guest_checks_failed']
        checks=42 if is_timing else 41 if phase=='guest-reset' else 10
        assert run['guest_checks_passed']==checks and sum(s.startswith('PASS ') for s in serial.splitlines())==checks
        assert not any(s in serial for s in ('Software Failure!','Bus Error!','AMIGAROM_GUEST_TEST_FAIL'))
        assert run['stress_test_enabled']==is_timing and not any(run[k] for k in ('storage_test_enabled','dma_test_enabled','irq_test_enabled','simulated_powercut'))
        for name,identity in zip(('input-main.bin','input-extension.bin'),summary['banks']['general']):
            data=(path/name).read_bytes();assert sha(path/name)==identity
            assert str(path/name) in log and f'{zlib.crc32(data):08x}' in log.lower()
        for capture in run['observations']:assert sha(path/capture['screenshot'])==capture['sha256']
        for key,value in PROFILES[case['profile']].items():assert run['config'][key]==value
        ntsc=case['profile'].endswith('-ntsc');hz=60 if ntsc else 50
        assert ('enabling NTSC mode (59.94Hz)' if ntsc else 'using PAL mode (50Hz)') in log
        cpu=run['effective_cpu_log'][-1];cpu_name='68030' if case['profile'].startswith('a3000') else '68040'
        assert 'CPU='+cpu_name+',' in cpu and cpu in log
        assert 'MMU='+('0' if 'nommu' in case['profile'] else cpu_name)+',' in cpu
        assert run['config']['uae_boot_rom_uae']=='disabled'
        fixture=fixtures[is_timing][case['fixture']]
        stats={}
        if is_timing:
            assert run['hardfile_input_sha256']==fixture['sha256']
            assert sha(path/'native-test.hdf')==run['hardfile_output_sha256']==fixture['sha256']
            if case['fixture']=='wd-lun1':assert sha(path/'extra-scsi0@1.hdf')==fixture['sha256']
            assert sha(path/'partition-extracted/C/GuestTiming')==fixture['hunk_sha256']
            measurements=[dict(ms=int(ms),hz=int(h),ticks=int(t),eclock_ticks=int(e),eclock_rate=int(rate))
                for ms,h,t,e,rate in re.findall(r'^TIME (\d+) (\d+) (\d+) (\d+) (\d+)$',serial,re.M)]
            assert [m['ms'] for m in measurements]==[20,21,100,150,151,2000]
            expirations=[(int(ms),int(t)) for ms,t in re.findall(r'\[STORAGEDEADLINE\] expired gen \d+ ms (\d+) ticks (\d+)',serial)]
            assert expirations==[(m['ms'],(m['ms']*hz+999)//1000) for m in measurements]
            for m in measurements:
                expected=(m['ms']*hz+999)//1000
                assert m['hz']==hz and expected<=m['ticks']<=expected+2
                assert m['eclock_rate']==(715909 if ntsc else 709379)
                actual=m['eclock_ticks']*1000/m['eclock_rate']
                lower=max(0,expected-1)*1000/hz;upper=(expected+3)*1000/hz
                assert lower<=actual<=upper,(case['name'],m)
                m['eclock_ms']=round(actual,3);m['configured_watchdog_ticks']=expected
            stats=dict(hz=hz,measurements=measurements,all_disks_unchanged=True)
        else:
            expected=(f'AMIGAROM-SCSI 1\n{fixture["device"]} {fixture["unit"]} 3000 800 1000\n'
                      f'{fixture["device"]} 2 6000 1100 1300\n').encode()
            saved=path/'partition-extracted/S/SCSI.prefs'
            assert saved.read_bytes()==expected
            assert (path/'partition-extracted/S/persistence-stage').read_bytes()==b'2\n'
            assert not (path/'partition-extracted/S/SCSI.prefs.tmp').exists() and not (path/'partition-extracted/S/SCSI.prefs.bak').exists()
            for name in ('SCSIPrefs','GuestPersistence'):
                assert sha(path/'partition-extracted/C'/name)==prefs['binaries'][name]['sha256']
            peer='extra-scsi2.hdf' if case['profile'].startswith('a3000') else 'extra-scsi2_a4000t.hdf'
            assert sha(path/peer)==fixture['sha256']
            if case['fixture']=='wd-lun1':assert sha(path/'extra-scsi0@1.hdf')==fixture['sha256']
            with Path(fixture['image']).open('rb') as f:original_prefix=f.read(65536)
            with (path/'native-test.hdf').open('rb') as f:assert f.read(65536)==original_prefix
            assert sha(path/'native-test.hdf')==run['hardfile_output_sha256']
            if phase=='guest-reset':
                assert run['hardfile_input_sha256']==fixture['sha256']
                assert serial.count('PERSIST_SEED_PASS')==serial.count('PERSIST_REBOOT_READY')==serial.count('PERSIST_WARM_RESTORE_PASS')==1
                assert serial.count('ROMInfo: 1MiB ROM detected')==2 and 'PERSIST_COLD_RESTORE_PASS' not in serial
                assert serial.count('PASS fresh driver defaults precede startup restoration')==2
            else:
                parent=directory/case['name'].removesuffix('-cold');previous=read(parent/'run.json')
                assert run['hardfile_input_sha256']==previous['hardfile_output_sha256']==sha(parent/'native-test.hdf')
                assert run['bank_inputs']==previous['bank_inputs']
                assert serial.count('PERSIST_COLD_RESTORE_PASS')==1 and serial.count('ROMInfo: 1MiB ROM detected')==1
                assert 'PERSIST_SEED_PASS' not in serial and 'PERSIST_WARM_RESTORE_PASS' not in serial
                assert serial.count('PASS fresh driver defaults precede startup restoration')==1
                assert saved.read_bytes()==(parent/'partition-extracted/S/SCSI.prefs').read_bytes()
            stats=dict(phase=phase,prefs_sha256=hashlib.sha256(expected).hexdigest(),device=fixture['device'],unit=fixture['unit'],
                primary_ms=[3000,800,1000],peer_ms=[6000,1100,1300],defaults_seen_before_restore=True,
                peer_and_nonboot_luns_unchanged=True,rdb_and_reserved_sectors_unchanged=True)
        rows.append(dict(label=case['name'],directory=str(path.relative_to(analysis)),category='deadline_timing' if is_timing else 'persistent_scsi',
            transport='native-scsi',host_validation=stats,**run))
    # Controlled old-ROM A3000 reboot failure, using the final utility/media.
    path=analysis/'emulator/prefs-r21-old-reset-control';run=read(path/'run.json');serial=(path/'guest-serial.log').read_text(errors='replace')
    old=read(ROOT/'artifacts/deadline-r20/build-manifest.json')
    assert [run['rom_sha256'],run['ext_sha256']]==[b['sha256'] for b in old['banks']]
    assert run['emulator_sha256']==summary['emulator_build']['binary_sha256'] and run['exit_code']==0 and run['explicit_rom_load_verified']
    assert not run['guest_smoke_pass'] and run['guest_checks_passed']==30 and not run['guest_checks_failed']
    assert run['hardfile_input_sha256']==fixtures[False]['wd']['sha256']
    assert serial.count('PERSIST_SEED_PASS')==1 and 'PERSIST_WARM_RESTORE_PASS' not in serial
    assert 'Software Failure!' in serial and 'Hardware bus fault/address error' in serial
    assert (path/'partition-extracted/S/persistence-stage').read_bytes()==b'1\n'
    assert sha(path/'partition-extracted/C/SCSIPrefs')==tool['binary_sha256']
    summary['negative_controls'].append(dict(label='r20 A3000 MMU reboot',category='reset_negative_control',directory=str(path.relative_to(analysis)),
        expected_failure='Old MMU translation state survives RESET; boot memory probe enters the old bus-error path.',**run))
    summary['cases']+=rows
    summary.update(date='2026-11-19',validated_runs=58,guest_checks_total=2017,timing_runs=6,timing_checks=252,
        persistence_runs=8,persistence_checks=204,expected_negative_controls=9,negative_guest_checks=80,
        negative_guest_checks_passed=70,expected_negative_guest_failures=10,expected_negative_hardware_faults=1,
        persistent_utility=tool,ntsc_runtime_validated=True,
        configuration_storage='Versioned boot-disk file; utility restores settings after DOS startup, before later application I/O.')
    assert len(summary['cases'])==58 and sum(r['guest_checks_passed'] for r in summary['cases'])==2017
    summary['fixes'] += ['SCSIPrefs uses one direct-write path so its file header cannot be reordered after records by a buffered write.',
        'A successful save requests ACTION_FLUSH from the filesystem handler after replacement; the reboot stage also flushes filesystem metadata before device synchronization.',
        'ColdReboot selects an MMU-aware reset stub from the detected kernel MMU type; 68030/040 translation, vectors and caches are reset before ROM probing. No-MMU CPUs keep the existing reset path.']
    summary['limits']=[
        'Emulator evidence only. Physical NTSC oscillators, IRQ wiring, DMA coherency, reboot behavior and drive durability remain unvalidated.',
        'Timing is measured at nominal Exec rates 50/60 Hz and independently checked with CIA EClock rates 709379/715909 Hz. Tick-phase quantization and command overhead allow up to one tick before the nominal interval and a small measured upper tolerance; this is not a hard real-time absolute deadline.',
        'Persistent settings live on a writable boot filesystem, not in the ROM or NVRAM. Drivers start with defaults after each reset; the utility loads settings after DOS is available. Initial discovery and the I/O needed to load DOS/preferences therefore retain defaults.',
        'The version-1 file supports at most 16 records and fewer than 4096 bytes, with only the two native device names. Load validates and opens all units before applying settings; rollback after a later apply/readback failure is best effort and reports any rollback failure. Concurrent configuration writers are not supported.',
        'Save uses temporary/backup renames and a filesystem flush barrier. Reboots and clean emulator restarts are tested; interruption between renames, handler/drive flush failures and physical power loss are not fully validated. Existing .tmp/.bak files require inspection before another save.',
        'The MMU reset stubs are tested on emulated 68030/68040, including MMU/non-MMU A4000T. They execute in identity-mapped ROM; relocated ROMs, accelerator MMUs, physical 68060/68080 and remapped software-kickstart layouts need separate validation.',
        'Deadlines remain per-unit/per-command-attempt, not an end-to-end budget for queueing, multi-sector requests or all retries. Minimum/maximum long waits, disrupted VBlank and broader scheduler/interrupt stress remain open.',
        'The earlier controller/media limits remain: NCR LUN 0 only, single outstanding asynchronous command, 512-byte sectors/32-bit offsets; no disconnect/reselection, tagged queues or synchronous negotiation. Physical ROM packaging, original A1000 WCS/bootstrap delivery, broad application compatibility and deterministic build dates remain unfinished.',
    ]
    (analysis/'emulator/ntsc-persistence.json').write_text(json.dumps(summary,indent=2))
    index_path=analysis/'emulator/compatibility.json';index=read(index_path)
    if index.get('latest_validation') not in ('prefs_recovery','prefs_failures','prefs_space'):
        index.update(ntsc_persistence=summary,current_build=summary['current_build'],latest_validation='ntsc_persistence')
    index_path.write_text(json.dumps(index,indent=2))
    lines=['# NTSC deadlines and persistent native SCSI configuration','',
        'Validated **19 November 2026, r21**: **58 positive emulator runs / 2,017 guest checks**, all passing. Six PAL/NTSC timing runs contribute 252 checks; eight persistence/reset/restart runs contribute 204. The exact final ROM also repeats the complete 44-run / 1,561-check classic/native/storage matrix, including CD32/CDTV stereo and pause measurements. Nine expected-negative controls are excluded.','',
        'Current ROM banks and the tested utility are in [artifacts/prefs-r21](../artifacts/prefs-r21/). [ROM manifest](../artifacts/prefs-r21/build-manifest.json), [CDTV manifest](../artifacts/prefs-r21/cdtv/build-manifest.json), [utility manifest](../artifacts/prefs-r21/SCSIPrefs-manifest.json), [machine-readable results](emulator/ntsc-persistence.json), [TODO](../TODO.md).','',
        '## PAL and NTSC timing','',
        'The harness explicitly selects NTSC mode and the guest checks Exec VBlankFrequency=60; PAL controls check 50. Each of six settings (20, 21, 100, 150, 151 and 2000 ms) is applied, then a real command whose controller completion status is delayed must expire. A subsequent native IRQ command must succeed and the failed read buffer must remain untouched. VBlank ticks are counted in a guest interrupt server; CIA ReadEClock independently measures duration at 715909 Hz NTSC or 709379 Hz PAL.','',
        '| Configured ms | PAL watchdog ticks | NTSC watchdog ticks |','|---:|---:|---:|']
    lines += [f'| {ms} | {(ms*50+999)//1000} | {(ms*60+999)//1000} |' for ms in (20,21,100,150,151,2000)]
    lines += ['',
        'A 2000-ms default therefore uses 120 NTSC ticks and measures about two seconds. Rounding remains a VBlank-based budget; the first tick can occur partway through a frame. Tests account for that phase and small command/scheduling overhead rather than promising an absolute minimum wall-clock delay. Every measured EClock result is retained in JSON.','',
        '| Timing case | Checks | Mode | Evidence |','|---|---:|---|---|']
    lines += [f'| {r["label"]} | 42/42 | {r["host_validation"]["hz"]} Hz | [run]({r["directory"]}/run.json) |' for r in rows if r['category']=='deadline_timing']
    lines += ['',
        'The first timing pilot masked CPU PORTS to force a timeout. That also masked the CIA overflow service used by ReadEClock, losing 16-bit wrap accounting. It was a test defect, not evidence of wrong deadline scaling. The corrected suite keeps the shared chain enabled and uses the existing slow-status fixture. The independent clock and deadline checks now pass on both controllers, A3000 LUN 1 and A4000T with/without the MMU. Diagnostic ntsc-first-* runs are excluded.','',
        '## Persistent configuration and user command','',
        'The original MIT-licensed SCSIPrefs utility implements show, set, save and load using the native deadline ABI. It stores a versioned text file on the boot disk, preserving unrelated unit records when saving another unit. Load rejects malformed versions/records, duplicate units, unsupported devices, invalid ranges, missing units and unavailable files before applying any settings. It opens/queries every listed unit first, then applies and verifies each setting; a subsequent error attempts rollback and reports a rollback failure explicitly.','',
        'Copy [SCSIPrefs](../artifacts/prefs-r21/SCSIPrefs) to C:. See the [installation guide](../artifacts/prefs-r21/SCSIPrefs-README.md) and [frozen source](../artifacts/prefs-r21/sources/scsi_prefs.c). For A3000 target 0/LUN 0:','',
        '```text',
        'C:SCSIPrefs show scsi_a3000.device 0',
        'C:SCSIPrefs set scsi_a3000.device 0 4000 700 900',
        'C:SCSIPrefs save S:SCSI.prefs scsi_a3000.device 0',
        '```','',
        'Use scsi_a4000t.device on A4000T. Repeat save with another unit to merge its current settings. Add this line to S:Startup-Sequence after DOS and assigns are available:','',
        '```text','C:SCSIPrefs load S:SCSI.prefs','```','',
        'Settings are restored after DOS startup, not before ROM discovery or the boot I/O needed to read the file. The utility requests a 32 KiB stack. Version 1 supports 16 records, files smaller than 4096 bytes, LF/CRLF, and the existing 20..120000-ms range; zero selects 2000 ms. Set changes runtime state; save records current effective values. The two example files in the package target separate machine types.','',
        '## Save and warm-reset fixes','',
        'The first utility mixed buffered FPuts for the version header with direct Write for records, placing the header last. r21 uses a single direct-write path. Save writes/closes a temporary file, replaces through a backup rename, removes that backup and requests ACTION_FLUSH from the filesystem handler. Existing .tmp/.bak files or malformed existing preferences block replacement. Error tests verify that valid preferences and live unit policies remain intact.','',
        'The first reboot test only closed files and issued device CMD_UPDATE. Filesystem metadata could still be dirty, so it restarted without its saved stage. The corrected save and reboot stage flush the filesystem itself before the drive cache. This is verified by repeated guest boot and a separate emulator launch using the saved output image. It does not prove crash-journal or physical power-loss safety.','',
        'The A3000 reboot also exposed retained 68030 translation state: RESET resets peripherals, not CPU MMU state, and ROM probing at C00000 entered the old bus-error path. [Patch 0021](../patches/0021-mmu-safe-warm-reset.patch) selects a reset stub using kernel.resource detection. It disables active 030/040 translation, vector/caching state as appropriate before the ROM entry; no-MMU CPUs retain the existing path. The controlled r20 A3000 run uses the final utility and flush barriers but still faults after PERSIST_SEED_PASS. The final r21 run reaches warm restoration and later cold restoration.','',
        '## Persistence across reset and process restart','',
        'Each configuration first changes and saves primary/target-2 settings, merges and replaces entries, resets live values and reloads them. It exercises invalid files, duplicate entries, missing later units, trailing tokens, truncated files, range/device rejection, CRLF input, failed destinations and recovery-file protection. It then flushes the filesystem, calls Exec ColdReboot once and verifies fresh defaults before loading the saved file again. A second, fresh emulator process boots a copy of that output disk and repeats the default-before-load and restored-value checks.','',
        '| Case | Guest-reset checks | Fresh-process checks | Evidence |','|---|---:|---:|---|']
    for r in rows:
        if r['category']=='persistent_scsi' and r['host_validation']['phase']=='guest-reset':
            lines.append(f'| {r["label"]} | 41/41 | 10/10 | [reset run]({r["directory"]}/run.json), [cold run]({r["directory"]}-cold/run.json) |')
    lines += ['',
        'Saved values are primary read/write/flush 3000/800/1000 ms and target-2 6000/1100/1300 ms. Host extraction requires the exact two-record file and stage 2, identical utility/guest executable hashes, no leftover save recovery files and an unchanged RDB/reserved prefix. Peer and nonboot-LUN images must remain byte-identical. Every cold-run input hash must equal its corresponding guest-reset output hash.','',
        '## Full same-ROM regression coverage','',
        '| Group | Runs | Checks |','|---|---:|---:|',
        '| PAL/NTSC deadline timing | 6 | 252 |','| Save/load, guest reset and fresh-process restore | 8 | 204 |',
        '| Repeated r20 classic/native/storage matrix | 44 | 1,561 |','| Total | **58** | **2,017** |','',
        'All classic A500 through A4000T and CD32/CDTV cases, stock-memory profiles, native boot, guest reboot, CDFS/media change, measured audio, WD LUN coverage and native NCR target isolation are repeated on the final r21 bank hashes. Existing command-error/cache-flush/DMA/IRQ/storm validators remain active. The unchanged emulator binary retains all prior fixture identities. In the initial r21 IRQ LUN-1 run, one cancellation happened before hardware dispatch, so guest checks passed but only 23 of 24 intended command-race traces existed. That incomplete-coverage run is preserved as diagnostic; the accepted recheck requires the full original 24-event trace and is linked below.','',
        '| Accepted case | Checks | Evidence |','|---|---:|---|']
    lines += [f'| {r["label"]} | {r["guest_checks_passed"]} | [run]({r["directory"]}/run.json) |' for r in summary['cases']]
    lines += ['', '## Negative controls and exact identities','',
        'Eight prior controls retain their expected missing-feature/durability results. The additional controlled old-ROM A3000 run completes 30 setup/save checks, then faults during reset; it is an expected hardware-fault control, not a passing guest suite. All nine controls are excluded from positive totals. Initial file-save and reboot diagnostic runs are also excluded.','',
        f'AROS base `{summary["source_revision"]}` plus patches 0001..0021; [ROM manifest](../artifacts/prefs-r21/build-manifest.json). The test engine is unchanged from r20: [engine manifest](emulator/emulator-deadline-build.json). [Timing fixtures](ntsc-timing-media.json), [persistence fixtures and utility hashes](scsi-prefs-media.json).','']
    for label,pair in summary['banks'].items():lines += [f'- {label} main: `{pair[0]}`.',f'- {label} extension: `{pair[1]}`.']
    lines += [f'- Emulator: `{summary["emulator_build"]["binary_sha256"]}`.',f'- SCSIPrefs: `{tool["binary_sha256"]}`.','',
        'Prepare fresh media with tools/prepare_ntsc_media.py and tools/prepare_prefs_media.py. Build/record the r21 ROM and CDTV layout, then package the tested utility with tools/package_scsi_prefs.py. Run tools/run_ntsc_prefs.py for new timing/persistence cases; use the existing classic/deadline/IRQ/flush/NCR/DMA runners with explicit r21 artifacts and fresh directories. Accepted validator paths are recorded in source; use fresh paths and update validators before publishing rerun evidence.','',
        '```powershell',
        'wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_ntsc_prefs.py',
        'wsl -d Ubuntu -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/write_ntsc_prefs_report.py',
        '```','',
        '## Remaining limits','']
    lines += ['- '+limit for limit in summary['limits']]
    (analysis/'NTSC-SCSI-PERSISTENCE.md').write_text('\n'.join(lines)+'\n',encoding='utf-8')
    print('Validated r21: 58 positive runs / 2017 checks; 9 expected-negative controls.')
    return summary

if __name__=='__main__':write_ntsc_prefs_report()
