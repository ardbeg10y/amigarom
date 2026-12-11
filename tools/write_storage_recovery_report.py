"""Validate r17 native storage fault, durability and complete regression evidence."""
from collections import Counter
from pathlib import Path
import hashlib
import json
import re
import zlib
from analyze_audio import analyze as analyze_audio
from rom_catalog import analyze
from run_classic_matrix import ROOT, CACHE, cases
from emulator_smoke import PROFILES

def read(path): return json.loads(path.read_text(encoding='utf-8'))
def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()

def write_storage_recovery_report(milestone='r17'):
    assert milestone in ('r17','r18','r19','r20','r21')
    newer=milestone!='r17'; irq=milestone in ('r19','r20','r21'); deadline=milestone in ('r20','r21');prefs=milestone=='r21'
    milestone_prefix='prefs-r21' if prefs else 'deadline-r20' if deadline else 'irq-r19'
    analysis=ROOT/'analysis'; artifacts=ROOT/(f'artifacts/{milestone_prefix}' if irq else 'artifacts/cancel-r18' if newer else 'artifacts/storage-r17')
    matrix=analysis/(f'emulator/{milestone_prefix}-classic-final' if irq else 'emulator/cancel-r18-classic-final' if newer else 'emulator/storage-r17-classic')
    faults=analysis/(f'emulator/{milestone_prefix}-flush-final' if irq else 'emulator/cancel-r18-flush-verified' if newer else 'emulator/storage-r17-faults')
    manifest=read(artifacts/'build-manifest.json')
    engine=read(analysis/('emulator/emulator-deadline-build.json' if deadline else 'emulator/emulator-irq-build.json' if irq else 'emulator/emulator-cancel-build.json' if newer else 'emulator/emulator-storage-build.json'))
    assert manifest['local_patches'][-1]['path']==('patches/0021-mmu-safe-warm-reset.patch' if prefs else 'patches/0020-scsi-configurable-deadlines.patch' if deadline else 'patches/0019-storage-interrupt-completion.patch' if irq else 'patches/0018-storage-worker-cancellation.patch' if newer else 'patches/0017-storage-flush-recovery.patch')
    assert len(engine['patches'])==(7 if deadline else 6 if irq else 5 if newer else 4)
    for patch in manifest['local_patches']+engine['patches']:
        assert sha(ROOT/patch['path'])==patch['sha256'],patch['path']
    assert sha(Path(engine['binary']))==engine['binary_sha256']
    link=artifacts/manifest['cd_filesystem']['link_map']
    assert sha(link)==manifest['cd_filesystem']['link_map_sha256']
    assert 'cdfs_handler.ko' in link.read_text() and 'cdrom_handler.ko' not in link.read_text()
    assert 'scsi_a4000t_device.ko' in link.read_text()
    hashes={}
    for cdtv in (False,True):
        directory=artifacts/'cdtv' if cdtv else artifacts
        prefix='aros-cdtv' if cdtv else 'aros-amiga-m68k'
        banks=[dict(artifact=f'{prefix}-{name}.bin',**analyze((directory/f'{prefix}-{name}.bin').read_bytes())) for name in ('rom','ext')]
        for bank in banks:
            assert bank['size']==524288 and bank['checksum_valid'] and bank['footer']['standard_tail'] and bank['footer']['size_matches']
        residents={r['name'] for bank in banks for r in bank['residents']}
        assert {'scsi_a3000.device','scsi_a4000t.device','cdfs-handler'}<=residents
        assert 'cdrom-handler' not in residents
        assert next(r['autoinit']['base_size'] for b in banks for r in b['residents'] if r['name']=='scsi_a4000t.device')==(46 if newer else 88)
        hashes[cdtv]=[b['sha256'] for b in banks]
        if not cdtv: assert hashes[False]==[b['sha256'] for b in manifest['banks']]
        else:
            variant={k:manifest[k] for k in ('source_repository','source_revision','local_patches','licensing_limit','storage_recovery')}
            variant.update(banks=banks,link_addresses={'main':'0xf80000','extension':'0xf00000'},recipe='tools/link_cdtv_variant.sh',
                cd_filesystem=dict(manifest['cd_filesystem'],notice='../CDFS-NOTICE.txt',link_map='../'+manifest['cd_filesystem']['link_map']),
                native_a4000t_scsi=dict(manifest['native_a4000t_scsi'],notice='../NCR-NOTICE.txt'))
            (directory/'build-manifest.json').write_text(json.dumps(variant,indent=2))
    plan=read(matrix/'matrix-plan.json'); execution=read(matrix/'execution.json')
    assert len(plan['cases'])==execution['completed']==execution['planned']==23
    assert all(r['passed'] and r['returncode']==0 and not r['faults'] for r in execution['results'])
    assert plan['emulator_sha256']==engine['binary_sha256']
    definitions=[dict(directory=matrix/c['name'],label=c['name'],checks=c['checks'],profile=c['profile'],transport=c['transport'],category='classic') for c in cases()]
    def native_name(name):
        if irq: return name.replace('storage-ncr',milestone_prefix+'-ncr')
        if not newer: return name
        return 'cancel-verified-ncr-multi' if name=='storage-ncr-multi' else name.replace('storage-ncr','cancel-final-ncr')
    definitions += [dict(directory=analysis/'emulator'/native_name(name),label=native_name(name),checks=checks,profile=profile,transport=transport,category='native_ncr')
        for name,checks,profile,transport in [
            ('storage-ncr-boot',22,'a4000t','ncr-boot'),('storage-ncr-boot-nommu',22,'a4000t-nommu','ncr-boot'),
            ('storage-ncr-id6',22,'a4000t','ncr-id6'),('storage-ncr-multi',57,'a4000t','ncr-multi'),
            ('storage-ncr-multi-nommu',57,'a4000t-nommu','ncr-multi')]]
    fault_execution=read(faults/'execution.json')
    assert len(fault_execution)==6 and all(c['launcher_returncode']==0 for c in fault_execution)
    definitions += [dict(directory=faults/c['name'],label=c['name'],checks=8 if c['negative'] else 56,
        profile=c['profile'],transport='fault',category='negative_control' if c['negative'] else 'storage_fault',fixture=c['fixture']) for c in fault_execution]
    media=read(analysis/'storage-recovery-media.json')
    assert sha(ROOT/'tools/guest_storage_recovery.c')==media['source_sha256']
    fixtures={m['name']:m for m in media['fixtures']}
    for fixture in fixtures.values(): assert sha(Path(fixture['image']))==fixture['sha256']
    ncr_media=read(analysis/'ncr-media.json')
    assert sha(ROOT/'tools/guest_ncr_multi.c')==ncr_media['guest_source_sha256']
    rows=[]
    expected_injections=Counter({(32,1):1,(36,2):1,(37,5):1,(38,3):1,(39,4):1,(33,6):1,(34,7):1,
        (42,6):3,(43,7):3,(35,8):1,(40,6):1,(41,2):1,(44,4):1,(45,8):1,(48,8):1,(56,8):1})
    for case in definitions:
        path=case['directory']; label=case['label']; transport=case['transport']
        run=read(path/'run.json'); serial=(path/'guest-serial.log').read_text(errors='replace')
        log=(path/'emulator-stdout.log').read_text(errors='replace')
        negative=case['category']=='negative_control'; fault=transport=='fault'
        pair=hashes[case['profile'].startswith('cdtv')]
        if negative: pair=[b['sha256'] for b in read(ROOT/'artifacts/ncr-r16/build-manifest.json')['banks']]
        assert [run['rom_sha256'],run['ext_sha256']]==pair,label
        assert run['emulator_sha256']==engine['binary_sha256'],label
        assert run['exit_code']==(-9 if fault else 0),label
        assert run['storage_test_enabled']==fault and run['simulated_powercut']==fault,label
        assert not run.get('dma_test_enabled',False),label
        assert not run.get('irq_test_enabled',False),label
        assert not run.get('stress_test_enabled',False),label
        assert run['explicit_rom_load_verified'] and run['guest_smoke_pass'],label
        assert run['guest_checks_passed']==case['checks'] and run['guest_checks_failed']==0,label
        assert not any(t in serial for t in ('Software Failure!','Bus Error!','[CD32] data read failed')),label
        for filename,identity in zip(('input-main.bin','input-extension.bin'),pair):
            data=(path/filename).read_bytes()
            assert sha(path/filename)==identity and str(path/filename) in log and f'{zlib.crc32(data):08x}' in log.lower(),label
        for observation in run['observations']:
            assert sha(path/observation['screenshot'])==observation['sha256'],label
        for key,value in PROFILES[case['profile']].items(): assert run['config'][key]==value,(label,key)
        cpu=run['effective_cpu_log'][-1]; requested=run['config']['cpu']
        expected={'68000':'68000','68EC020':'68020','68030':'68030','68040':'68040','68040-NOMMU':'68040'}[requested]
        assert 'CPU='+expected+',' in cpu and cpu in log,label
        assert 'MMU='+(expected if requested in ('68030','68040') else '0')+',' in cpu,label
        if transport=='directory':
            guest=(path/'disk/smoke-results.txt').read_text(); assert run['startup_sequence_executions']==2
        elif transport=='floppy': guest=(path/'floppy-extracted/smoke-results.txt').read_text()
        elif transport in ('ide','scsi','lun7','ncr-boot','ncr-id6'): guest=(path/'partition-extracted/smoke-results.txt').read_text()
        else: guest=serial
        assert 'AMIGAROM_GUEST_TEST_PASS' in guest and not any(line.startswith('FAIL ') for line in guest.splitlines()),label
        assert sum(line.startswith('PASS ') for line in guest.splitlines())==case['checks'],label
        if transport not in ('directory','floppy'):
            assert run['config']['uae_boot_rom_uae']=='disabled'
            assert 'set option "boot_rom_uae" to "disabled" (result: 1)' in log
        if not case['profile'].startswith('a4000t'): assert '[A4000TSCSI]' not in serial,label
        if case['profile']!='a3000': assert '[A3000SCSI]' not in serial,label
        if case['profile'].startswith('a4000t'):
            assert run['config']['uae_chipset_compatible']=='A4000T'
            assert '[A4000TSCSI] NCR53C710 revision 2 at 00dd0040' in serial
        if not fault:
            assert not any(t in serial for t in ('controller completion timeout','DSTAT')),label
            assert 'STORAGE_TEST ' not in log and 'STORAGE_CONTROLLER ' not in log,label
        for key in ('boot_media','replacement_media'):
            for medium in run.get(key,[]): assert sha(Path(medium['path']))==medium['sha256']
        if transport.startswith('ncr-'):
            assert 'scsi_a4000t=true' in (path/'fsuae/Cache/Logs/debug.uae').read_text()
            if transport!='ncr-multi': assert run['hardfile_input_sha256']==sha(CACHE/'native-media-rdb16/native-test.hdf')
            if transport=='ncr-id6':
                assert run['native_controller']=='scsi6_a4000t' and 'hard_drive_1' not in run['config']
                assert '[A4000TSCSI] target 6 LUN 0 unit 6:' in serial and '[A4000TSCSI] target 0 LUN 0 unit 0:' not in serial
        if transport=='ncr-multi':
            assert serial.count('PASS three-sector cross-target read-back isolation')==4
            for medium in ncr_media['disks']:
                target=medium['target']; image=path/('native-test.hdf' if not target else f'extra-scsi{target}_a4000t.hdf')
                assert sha(image)==medium['sha256']==sha(Path(medium['image']))
                assert f'[A4000TSCSI] target {target} LUN 0 unit {target}: {medium["sectors"]} sectors' in serial
            assert sha(path/'partition-extracted/C/GuestNCR')==ncr_media['guest_hunk_sha256']
        if transport=='multi-lun':
            for medium in read(analysis/'lun-media.json'):
                target,lun=medium['target'],medium['lun']
                assert sha(path/('native-test.hdf' if not lun else f'extra-scsi{target}@{lun}.hdf'))==medium['sha256']
        if transport=='audio':
            pcm=analyze_audio(path)
            assert pcm['capture_sha256']==run['audio_capture_sha256']
            assert pcm['disc_A_stereo_verified'] and pcm['disc_B_stereo_verified'] and pcm['pause_silence_verified']
            run['audio_verified']={k:v for k,v in pcm.items() if k!='windows'}
        if fault:
            fixture=fixtures[case['fixture']]; original=Path(fixture['image']).read_bytes()
            assert run['hardfile_input_sha256']==fixture['sha256']
            assert run['duration_seconds']<180 and 'STORAGE_POWERCUT_READY' in serial
            primary_name='extra-scsi0@1.hdf' if label=='wd-lun1' else 'native-test.hdf'
            primary=path/primary_name; output=primary.read_bytes()
            wanted=bytearray(original)
            if not negative: wanted[16*512:17*512]=bytes(i^0xa5 for i in range(256))*2
            assert output==wanted,(label,'host durability or scratch restoration failed')
            assert output[63*512:64*512]==original[63*512:64*512]==bytes(512)
            if label=='wd-lun1': assert sha(path/'native-test.hdf')==fixture['sha256']
            peer_name='extra-scsi2_a4000t.hdf' if case['profile'].startswith('a4000t') else 'extra-scsi2.hdf'
            assert sha(path/peer_name)==fixture['sha256'],(label,'peer corruption')
            events=[dict(event=m[0],image=m[1],lun=int(m[2]),lba=int(m[3]),value=int(m[4])) for m in re.findall(
                r'STORAGE_TEST event=(\w+) image=(\S+) lun=(\d+) lba=(\d+) value=(\d+)',log)]
            injected=[e for e in events if e['event']=='inject']
            assert any(e['event']=='volatile_write' and e['lba']==63 for e in events)
            if negative:
                assert not injected and not any(e['event']=='sync_cache' for e in events)
            else:
                assert Counter((e['lba'],e['value']) for e in injected)==expected_injections,label
                assert all(e['image']==str(primary) and e['lun']==(1 if label=='wd-lun1' else 0) for e in injected)
                assert any(e['event']=='sync_cache' and e['image']==str(primary) and e['value']>0 for e in events)
                assert any(e['event']=='sync_cache' and e['image']==str(path/peer_name) and e['value']==0 for e in events)
                kind='ncr' if label.startswith('ncr') else 'wd'
                for match in re.finditer(r'STORAGE_TEST event=inject .*? lba=(32|36|37|38|39|41|44) value=\d+',log):
                    tail=log[match.end():].split('STORAGE_TEST event=inject',1)[0]
                    assert f'STORAGE_CONTROLLER kind={kind} event=reset' in tail,(label,'missing controller reset')
                    if kind=='ncr':
                        assert 'STORAGE_CONTROLLER kind=ncr event=abort' in tail
                        assert tail.index('event=abort')<tail.index('event=reset')
            run['host_validation']=dict(flushed_sector_16_persisted=not negative,unflushed_sector_63_lost=True,
                peer_image_unchanged=True,other_sectors_unchanged=True,primary_image=primary_name,
                primary_output_sha256=sha(primary),expected_negative=negative,
                injection_counts=[dict(lba=lba,kind=kind,count=count) for (lba,kind),count in sorted(Counter((e['lba'],e['value']) for e in injected).items())])
        rows.append(dict(label=label,directory=str(path.relative_to(analysis)),category=case['category'],transport=transport,**run))
    positive=[r for r in rows if r['category']!='negative_control']; controls=[r for r in rows if r['category']=='negative_control']
    assert len(positive)==32 and sum(r['guest_checks_passed'] for r in positive)==937
    limits=[
        'Emulator evidence only. No physical A3000/A4000T or real-drive power-loss, DMA coherency or timing validation.',
        'The opt-in Linux/WSL fixture caches only reserved sectors 16-63; ordinary filesystem sectors use unchanged upstream I/O. SYNCHRONIZE CACHE writes dirty fixture sectors and calls host fsync. SIGKILL simulates loss of that volatile cache; it does not simulate physical disk firmware or all host power-loss behavior.',
        'Selection, phase, reset-status, silent timeout and write failures are injected at native controller command processing before data transfer. The short read really transfers 256 of 512 bytes. Failures during ongoing DMA, disconnect/reselection and real-drive recovery remain untested.',
        'Transient sense handling is limited to three immediate attempts for Unit Attention or becoming-ready (02/04/01). Real-time backoff, unsupported SYNCHRONIZE CACHE capability handling and a wider sense/error matrix remain open.',
        'Transport failures reset the controller and are returned without automatic write replay. A real failed write can have an uncertain committed state. Completed-prefix byte counts are validated for the injected sector failures.',
        'Recovery uses the NCR hardware ABRT command, but Amiga AbortIO request cancellation remains unimplemented. Completion is still polling, not interrupt-driven.',
        'NCR remains asynchronous, targets 0-6 at LUN 0 only, one command at a time, 512-byte sectors and 32-bit byte offsets. WD fault tests cover target 0 LUN 0/1 plus isolation peer target 2 LUN 0; earlier independent LUN 1/3/7 checks are repeated in the classic matrix.',
        'Two 512 KiB banks are required; CDTV has a separately linked extension. Physical socket packages, original A1000 bootstrap/WCS loading, broad application compatibility and reproducible build dates remain unfinished.',
    ]
    summary=dict(date='2026-11-18' if newer else '2026-11-17',current_build=str(artifacts.relative_to(ROOT)),validated_runs=32,guest_checks_total=937,
        storage_fault_runs=4,storage_fault_checks=224,classic_regression_runs=23,classic_checks=533,native_ncr_runs=5,native_ncr_checks=180,
        expected_negative_controls=2,negative_guest_checks=16,all_final_runs_passed=True,
        banks={'general':hashes[False],'cdtv':hashes[True]},source_revision=manifest['source_revision'],emulator_build=engine,
        cases=positive,negative_controls=controls,limits=limits,
        fixes=['CMD_UPDATE performs synchronous whole-medium cache synchronization on WD and NCR.',
               'Bounded transient sense retries preserve pending write payloads; transport errors reset without replay.',
               'WD residual transfer counts reject incomplete reads; failed bounce-buffer data is not copied to callers.',
               'NCR recovery aborts DMA before reset; emulator ABRT now cancels outstanding requests instead of using a no-op callback.'])
    if newer: return summary # The r18 writer adds active-DMA/cancellation evidence and its own limits.
    (analysis/'emulator/storage-recovery.json').write_text(json.dumps(summary,indent=2))
    index_path=analysis/'emulator/compatibility.json'; index=read(index_path)
    index['storage_recovery']=summary
    if 'dma_cancellation' not in index:
        index.update(current_build=summary['current_build'],latest_validation='storage_recovery')
    index_path.write_text(json.dumps(index,indent=2))
    lines=['# Storage cache flushing and error recovery','',
        '**Historical r17 milestone.** The [r18 active-DMA and cancellation report](DMA-CANCELLATION.md) describes the current build and supersedes the cancellation/active-DMA limits below.','',
        'Validated 17 November 2026 on **r17**: **32 positive emulator runs, 937 guest checks**, with no failures. This includes four native storage fault runs (224 checks), the complete classic matrix (23 runs / 533 checks), and native NCR boot/multi-target regressions (5 runs / 180 checks). CD32/CDTV stereo tones and pause silence are measured again. Two expected-negative r16 controls pass 16 guest checks but correctly fail the host durability requirement; they are excluded from positive totals.','',
        'Current ROMs: [general manifest](../artifacts/storage-r17/build-manifest.json), [CDTV manifest](../artifacts/storage-r17/cdtv/build-manifest.json). [Machine-readable results](emulator/storage-recovery.json) retain exact inputs, configurations, captures and host checks. The [earlier NCR report](A4000T-NATIVE-SCSI.md) retains r16 evidence.','',
        '## Driver fixes','',
        'Both native devices now translate CMD_UPDATE into whole-medium SYNCHRONIZE CACHE(10), opcode 35, with IMMED clear, and return its actual error. A successful flush has zero io_Actual. This replaces the prior no-op implementation.','',
        'CHECK CONDITION triggers REQUEST SENSE. Unit Attention and becoming-ready sense (key 2, ASC 04, ASCQ 01) permit at most three total attempts. Permanent errors are returned immediately. REQUEST SENSE uses the same DMA buffer, so the pending write prefix is saved and restored before a retry; complete write-payload comparisons cover this case.','',
        'Selection, phase, incomplete-transfer, reset-status and timeout errors return to the caller after bounded controller recovery. WD stops DMA and resets the controller; NCR issues hardware ABRT, drains status and resets/reconfigures the controller. Transport writes are not automatically replayed. WD also checks residual transfer counts before accepting a successful status. The drivers report only completed sectors and never copy a failed sector from the DMA bounce buffer to the caller. See [AROS patch 0017](../patches/0017-storage-flush-recovery.patch).','',
        'The emulator previously had a no-op NCR cancellation callback. Its ABRT path now cancels current/queued controller requests before reset. This fix and the opt-in fixture are separate from the ROM source: [emulator patch 0003](../emulator-patches/0003-storage-fault-cache-tests.patch), [additional fault cases](../emulator-patches/0004-storage-retry-exhaustion.patch). The original emulator binary and all r16 evidence remain unchanged.','',
        '## Fault and durability results','',
        '| Native case | Guest checks | Host result | Evidence |','|---|---:|---|---|']
    lines += [f'| {r["label"]} | 56/56 | Flushed data persists; unflushed data is lost; peer unchanged | [run]({r["directory"]}/run.json) |' for r in positive if r['category']=='storage_fault']
    lines += ['',
        'A3000 tests cover target 0 at LUN 0 and independently backed LUN 1 (guest unit 10). A4000T tests cover target 0 at LUN 0 with and without the 68040 MMU. Each run has a separate target-2 peer. Native RDB boot is used with the UAE boot ROM disabled.','',
        '| Injected condition | Required result, verified on all four runs |','|---|---|',
        '| Selection timeout, phase mismatch, short read, controller reset status, silent timeout | Correct error; zero completed bytes; unchanged caller buffer; successful next read |',
        '| One-shot Unit Attention / becoming-ready | REQUEST SENSE followed by successful bounded retry |',
        '| Persistent Unit Attention / becoming-ready | Exactly three failed command attempts, then error; next read succeeds |',
        '| Permanent medium errors | No retry; correct error and completed-prefix byte count |',
        '| Unit Attention on write | Retry succeeds with all 512 payload bytes preserved |',
        '| Phase / timeout on write | No automatic replay; injected pre-data failure leaves media unchanged |',
        '| Failure on second sector of a three-sector request | io_Actual = 512; later read-buffer bytes untouched; completed write prefix readable |',
        '| Flush failure | Error propagated; dirty data remains readable; subsequent explicit flush succeeds |','',
        'The fixture acknowledges writes to reserved sectors 16-63 into a volatile overlay. The guest writes a known pattern to sector 16, flushes it, exercises errors and restores scratch sectors. It then writes sector 63 without flushing and signals the host, which kills the emulator before process/DOS shutdown. Whole-image host comparison requires sector 16 to contain the flushed pattern, sector 63 to retain its original zeros, every other sector to match the input, and the entire peer image to remain unchanged. LUN-1 runs also require the target-0/LUN-0 boot image to remain unchanged. Trace validation checks each injection count, per-LUN identity, independent peer flush and hardware reset/ABRT after transport failures.','',
        'Two old-r16 controls use the identical final backend and a minimal eight-check workload. Their CMD_UPDATE reports success to the guest, but no SYNCHRONIZE CACHE reaches the backend and sector 16 is still zero after the cut. The host durability assertion therefore fails as expected. This demonstrates that guest success alone cannot pass this milestone.','',
        '| Expected-negative control | Guest checks | Host durability | Evidence |','|---|---:|---|---|']
    lines += [f'| {r["label"]} | 8/8 | Expected failure: acknowledged flush did not persist | [run]({r["directory"]}/run.json) |' for r in controls]
    lines += ['', '## Complete regression matrix on the same r17 ROM','',
        '| Case | Checks | Evidence |','|---|---:|---|']
    lines += [f'| {r["label"]} | {r["guest_checks_passed"]}/{r["guest_checks_passed"]} | [run]({r["directory"]}/run.json) |' for r in positive if r['category'] in ('classic','native_ncr')]
    lines += ['',
        'The sweep includes stock/expanded A500/A500+/A600, expanded direct-ROM A1000, A2000, A1200, A3000, A4000, A4000T and CD32/CDTV. It repeats guest reboot, native boot transports, CDFS and optical media replacement, measured CD audio, WD multi-LUN isolation/LUN-7-only boot, NCR target-6-only boot and four-target isolation with/without the MMU. NCR multi-target images must match their complete original hashes after restoration. The fixture is explicitly disabled for all 28 regression runs.','',
        '## Identity and reproduction','',
        f'AROS base `{manifest["source_revision"]}` plus patches 0001..0017. Source changes retain APL 1.1 notices. FS-UAE base `{engine["source_revision"]}` plus emulator patches 0001..0004; its GPL/LGPL notices are preserved. [Engine manifest](emulator/emulator-storage-build.json), [fixture identities](storage-recovery-media.json), [guest source](../tools/guest_storage_recovery.c).','']
    for label,pair in [('General',hashes[False]),('CDTV',hashes[True])]:
        lines += [f'- {label} main: `{pair[0]}`.',f'- {label} extension: `{pair[1]}`.']
    lines += [f'- Test emulator: `{engine["binary_sha256"]}`.','',
        'Build with tools/build_aros.sh, record to artifacts/storage-r17/ using tools/record_aros_build.py, and link the CDTV variant with AROS_CDTV_OUTPUT_DIR set to artifacts/storage-r17/cdtv. Build the separately pinned test engine with tools/build_fs_uae.sh. Prepare fresh reserved-sector fixtures with tools/prepare_recovery_media.py. The following commands use WSL; choose fresh output directories for reruns.','',
        '```powershell',
        'wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_storage_recovery.py --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/storage-fresh',
        'wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_classic_matrix.py --artifacts /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/storage-r17 --emulator /home/jsopanen/.cache/amigarom/fs-uae-storage-source/fs-uae --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/storage-classic-fresh',
        'wsl -d Ubuntu -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/write_storage_recovery_report.py',
        '```','',
        'The report validator reads the accepted milestone directories named in its source. For new evidence directories, update those inputs before validating. Native NCR command configurations are retained in each run.json; a combined configurable runner remains TODO. Diagnostic first attempts and old test engines are excluded from accepted totals.','',
        '## Remaining limits','']
    lines += ['- '+limit for limit in limits]
    lines += ['', '## Protocol reference','',
        '[T10 SBC-3 SYNCHRONIZE CACHE proposal](https://t10.org/ftp/t10/document.05/05-344r0.pdf) describes opcode 35 and synchronous versus IMMED behavior. Actual physical-drive support is not inferred from the emulator tests.','']
    (analysis/'STORAGE-RECOVERY.md').write_text('\n'.join(lines),encoding='utf-8')
    print('Validated r17: 32 positive runs / 937 checks; 2 expected-negative controls / 16 guest checks.')
    return summary

if __name__=='__main__': write_storage_recovery_report()
