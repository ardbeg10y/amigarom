"""Validate final r18 DMA/cancellation and all storage/classic regressions."""
from collections import Counter
import json
import re
import zlib
from pathlib import Path
from write_storage_recovery_report import ROOT, read, sha, write_storage_recovery_report
from emulator_smoke import PROFILES

def write_dma_report(milestone='r18'):
    assert milestone in ('r18','r19','r20','r21')
    irq=milestone in ('r19','r20','r21');prefix='prefs-r21' if milestone=='r21' else 'deadline-r20' if milestone=='r20' else 'irq-r19'
    summary=write_storage_recovery_report(milestone)
    analysis=ROOT/'analysis'; directory=analysis/(f'emulator/{prefix}-dma-final' if irq else 'emulator/cancel-r18-dma-verified')
    media=read(analysis/'dma-cancel-media.json')
    assert sha(ROOT/'tools/guest_dma_cancel.c')==media['source_sha256']
    fixtures={m['name']:m for m in media['fixtures']}
    for fixture in fixtures.values(): assert sha(Path(fixture['image']))==fixture['sha256']
    execution=read(directory/'execution.json')
    assert len(execution)==6 and all(r['launcher_returncode']==0 for r in execution)
    native_execution=read(analysis/(f'emulator/{prefix}-ncr-execution.json' if irq else 'emulator/cancel-final-ncr-execution.json'))
    assert len(native_execution)==5
    if irq: assert all(r['launcher_returncode']==0 for r in native_execution)
    else:
        assert all(r['launcher_returncode']==0 for r in native_execution if r['name']!='cancel-final-ncr-multi')
        recheck=read(analysis/'emulator/cancel-verified-ncr-execution.json')
        assert len(recheck)==1 and recheck[0]['name']=='cancel-verified-ncr-multi' and recheck[0]['launcher_returncode']==0
    expected={(0x28,64):1,(0x28,65):2,(0x2a,66):1,(0x2a,67):2,(0x28,72):1,
              (0x2a,76):1,(0x28,68):2,(0x2a,69):2,(0x28,78):2,(0x2a,79):2}
    positives=[]; controls=[]
    for case in execution:
        path=directory/case['name']; run=read(path/'run.json'); negative=case['negative']
        serial=(path/'guest-serial.log').read_text(errors='replace')
        log=(path/'emulator-stdout.log').read_text(errors='replace')
        fixture=fixtures[case['fixture']]
        expected_banks=summary['banks']['general']
        if negative: expected_banks=[b['sha256'] for b in read(ROOT/'artifacts/storage-r17/build-manifest.json')['banks']]
        assert [run['rom_sha256'],run['ext_sha256']]==expected_banks,case['name']
        assert run['emulator_sha256']==summary['emulator_build']['binary_sha256']
        assert run['exit_code']==0 and run['explicit_rom_load_verified'] and run['dma_test_enabled']
        assert not run['storage_test_enabled'] and not run['simulated_powercut']
        assert not run.get('irq_test_enabled',False)
        assert not run.get('stress_test_enabled',False)
        assert run['guest_smoke_pass']==(not negative)
        assert run['guest_checks_passed']==(4 if negative else 56)
        assert run['guest_checks_failed']==(2 if negative else 0)
        assert sum(line.startswith('PASS ') for line in serial.splitlines())==run['guest_checks_passed']
        failures=[line for line in serial.splitlines() if line.startswith('FAIL ')]
        if negative:
            assert failures==['FAIL SendIO returns while native transfer is pending','FAIL AbortIO cancels the pending transfer']
            assert 'AMIGAROM_GUEST_TEST_FAIL' in serial
        else:
            assert not failures and 'AMIGAROM_GUEST_TEST_PASS' in serial
            assert serial.count('PASS 32 queued request reuse cycles have exactly one aborted reply')==1
            assert serial.count('PASS active cancellation returns aborted and completed-prefix bytes')==3
            assert serial.count('PASS abort active read stops DMA before reply')==1
        assert not any(t in serial for t in ('Software Failure!','Bus Error!','[CD32] data read failed'))
        for name,identity in zip(('input-main.bin','input-extension.bin'),expected_banks):
            data=(path/name).read_bytes()
            assert sha(path/name)==identity and str(path/name) in log and f'{zlib.crc32(data):08x}' in log.lower()
        for observation in run['observations']: assert sha(path/observation['screenshot'])==observation['sha256']
        for key,value in PROFILES[case['profile']].items(): assert run['config'][key]==value
        cpu=run['effective_cpu_log'][-1]
        expected_cpu='68030' if case['profile']=='a3000' else '68040'
        assert 'CPU='+expected_cpu+',' in cpu and cpu in log
        assert 'MMU='+('0' if case['profile']=='a4000t-nommu' else expected_cpu)+',' in cpu
        assert run['config']['uae_boot_rom_uae']=='disabled' and 'hard_drive_0' in run['config']
        if case['profile'].startswith('a4000t'):
            assert '[A4000TSCSI] NCR53C710 revision 2 at 00dd0040' in serial
            assert run['config']['uae_chipset_compatible']=='A4000T'
        else: assert '[A4000TSCSI]' not in serial
        assert run['hardfile_input_sha256']==fixture['sha256']
        primary='extra-scsi0@1.hdf' if case['name']=='wd-lun1' else 'native-test.hdf'
        peer='extra-scsi2_a4000t.hdf' if case['profile'].startswith('a4000t') else 'extra-scsi2.hdf'
        for filename in {primary,peer,'native-test.hdf'}: assert sha(path/filename)==fixture['sha256'],(case['name'],filename)
        assert sha(path/'partition-extracted/C/GuestDMA')==fixture['hunk_sha256']
        stops=[dict(image=m[0],lun=int(m[1]),cmd=int(m[2],16),lba=int(m[3]),bytes=int(m[4]),kind=int(m[5]))
               for m in re.findall(r'DMA_TEST event=stop image=(\S+) lun=(\d+) cmd=([\da-f]+) lba=(\d+) bytes=(\d+) kind=(\d+)',log)]
        releases=[dict(image=m[0],lun=int(m[1]),cmd=int(m[2],16),lba=int(m[3]))
                  for m in re.findall(r'DMA_TEST event=release image=(\S+) lun=(\d+) cmd=([\da-f]+) lba=(\d+)',log)]
        wanted={(0x28,68):2} if negative else expected
        assert Counter((s['cmd'],s['lba'],s['kind']) for s in stops)==Counter((cmd,lba,kind) for (cmd,lba),kind in wanted.items())
        assert Counter((s['cmd'],s['lba']) for s in stops)==Counter((s['cmd'],s['lba']) for s in releases)
        for event in stops+releases:
            assert event['image']==str(path/primary) and event['lun']==(1 if case['name']=='wd-lun1' else 0)
        assert all(s['bytes']==256 for s in stops)
        kind='wd' if case['profile']=='a3000' else 'ncr'
        traces=re.findall(r'DMA_CONTROLLER kind='+kind+r' residual=(\d+)'+(r' current=(\d+)' if kind=='ncr' else ''),log)
        if kind=='ncr': assert traces==[('256','1')]*len(wanted)
        else: assert traces==['256']*len(wanted)
        # Each stopped native DMA transaction is released before another can start.
        active=None
        for event in re.finditer(r'DMA_TEST event=(stop|release) image=\S+ lun=\d+ cmd=([\da-f]+) lba=(\d+)',log):
            key=(int(event[2],16),int(event[3]))
            if event[1]=='stop': assert active is None;active=key
            else: assert active==key;active=None
        assert active is None
        validated=dict(label=case['name'],directory=str(path.relative_to(analysis)),category='cancellation_negative_control' if negative else 'dma_cancellation',
            transport='dma',host_validation=dict(all_images_restored=True,peer_isolated=True,boot_lun_unchanged=True,
            post_dma_stops=stops,all_stopped_transactions_released=True,residual_bytes=256,
            expected_negative=negative),**run)
        (controls if negative else positives).append(validated)
    summary['cases']+=positives;summary['negative_controls']+=controls
    summary.update(validated_runs=36,guest_checks_total=1161,dma_cancellation_runs=4,dma_cancellation_checks=224,
        expected_negative_controls=4,negative_guest_checks=28,negative_guest_checks_passed=24,expected_negative_guest_failures=4,
        native_request_queue='FIFO worker, priority 0, 8192-byte stack, allocated only after controller detection',
        ownership='Uniprocessor m68k; short interrupt-disabled ownership transitions; only the worker accesses controller registers and DMA memory.')
    assert len(summary['cases'])==36 and sum(r['guest_checks_passed'] for r in summary['cases'])==1161
    summary['fixes'] += ['Native WD and NCR BeginIO now enqueue and return; a dedicated worker serializes controller access.',
        'Queued AbortIO removes/replies the owned request once; active AbortIO sets cancellation and the worker halts DMA before replying.',
        'Queue removal, active assignment and completion are atomic against task scheduling and interrupt callers. Completed/unowned requests are not mutated.']
    summary['limits']=[
        'Emulator tests only. Physical A3000/A4000T timing, DMA/cache coherency, real drive behavior and physical power-loss durability remain unvalidated.',
        'Controller completion still uses bounded polling in the device worker. Interrupt-driven completion is not implemented. Interrupt-context AbortIO is not separately exercised by the guest suite, although ownership transitions disable interrupts.',
        'Active-DMA injection covers phase mismatch and silent stall after exactly 256 of 512 real DMA bytes, for reads and writes. Tests cover automatic recovery and active cancellation, including second-sector failures/cancellation. Other transfer boundaries, bus-reset propagation, disconnect/reselection and late device-generated interrupts/DMA require more coverage.',
        'Queued cancellation and 32 request-reuse cycles are deterministic task-level tests. Concurrent native transfers are serialized to one command per controller; no tagged queues, synchronous negotiation or NCR nonzero-LUN support is added.',
        'On real hardware a cancelled or failed write can have an uncertain committed state. The emulator partial-write tests stop before backend command commit; they do not prove rollback after a drive has committed data. Applications must WaitIO after AbortIO before reusing request memory.',
        'The prior opt-in volatile-cache fixture is restricted to reserved sectors 16-63 and host fsync. The separate DMA fixture uses reserved LBAs 64-81 below the filesystem partition. Both are disabled for all ordinary classic/native boot regressions.',
        'Unit Attention and becoming-ready retries remain three immediate attempts. Retry delays, broader sense handling, unsupported SYNCHRONIZE CACHE negotiation and drive-removal recovery remain open.',
        'The ROM remains two 512 KiB banks with a CDTV-specific extension layout. Physical ROM packaging, original A1000 bootstrap/WCS delivery, broad application compatibility and deterministic build dates remain unfinished.',
    ]
    if irq: return summary # The IRQ writer supplies current limits and adds its own cases.
    (analysis/'emulator/dma-cancellation.json').write_text(json.dumps(summary,indent=2))
    index_path=analysis/'emulator/compatibility.json';index=read(index_path)
    index['dma_cancellation']=summary
    if 'storage_interrupts' not in index:
        index.update(current_build=summary['current_build'],latest_validation='dma_cancellation')
    index_path.write_text(json.dumps(index,indent=2))
    lines=['# Active DMA recovery and request cancellation','',
        '**Historical r18 milestone.** The [r19 interrupt-completion report](STORAGE-INTERRUPTS.md) supersedes the polling and interrupt-test limits below.','',
        'Validated **18 November 2026, r18**: **36 positive emulator runs / 1,161 guest checks**, all passing. Four new DMA/cancellation runs pass 224 checks. The same final ROM also repeats the 937-check classic/native/cache-flush milestone. CD32/CDTV stereo tones and pause silence are measured again.','',
        'Four expected-negative controls are excluded from positive totals: two r17 controls expose synchronous SendIO and unimplemented AbortIO (four expected failed checks), and two r16 controls expose no-op flush durability despite guest success. All controls use the identical final emulator binary.','',
        'Current banks: [general manifest](../artifacts/cancel-r18/build-manifest.json) and [CDTV manifest](../artifacts/cancel-r18/cdtv/build-manifest.json). [Machine-readable compatibility](emulator/dma-cancellation.json) includes all configurations, exact hashes, host comparisons and traces. The [TODO list](../TODO.md) distinguishes this completed emulator work from remaining interrupts/protocol/hardware work.','',
        '## Request ownership and cancellation','',
        'Previously BeginIO performed an entire polled native transfer in the caller. SendIO could therefore block until a timeout, leaving no useful opportunity for the same caller to cancel. AbortIO returned IOERR_NOCMD.','',
        'Both drivers now own a FIFO queue and a priority-0 worker with an 8 KiB stack, created only after native controller detection. BeginIO clears IOF_QUICK, marks the message pending and enqueues it. The worker alone touches controller registers and the shared DMA buffer. Short interrupt-disabled sections protect queue removal, active assignment and final reply on uniprocessor m68k. The permanent NCR device base shrinks from 88 to 46 bytes; non-NCR models allocate no worker or queue.','',
        'Queued AbortIO removes only the matching owned request and replies once with IOERR_ABORTED and zero io_Actual. Active AbortIO sets a cancellation flag. The worker observes it while polling, stops/resets the controller (including hardware ABRT on NCR), preserves completed-sector counts and replies only after recovery. A failed or cancelled read sector is never copied to the caller. Completed/unowned requests are left unchanged. Clients still call WaitIO before reusing a request. See [AROS patch 0018](../patches/0018-storage-worker-cancellation.patch) and the [guest test source](../tools/guest_dma_cancel.c).','',
        'The final ownership change uses Disable/Enable rather than task-only Forbid/Permit, closing the handoff window for interrupt callers. First task-only pilot banks and traces remain under artifacts/cancel-r18-first and emulator/dma-first-*, and are excluded from these totals. The interrupted first classic sweep is also excluded. An overloaded concurrent launch exposed a 15-second serial-start deadline and a live-log read failure in the host runner; it now permits 60 seconds for startup, measures observation time after display readiness, receives the power-cut marker directly from the collector, and forcibly cleans up stalled launches. Failed/incomplete *-dma-final and *-flush-final attempts remain diagnostic only; accepted fault cases use the *-verified directories. Every accepted final run uses the final extension-bank hash below.','',
        '## Tests during real DMA','',
        '| Case | Checks | Coverage | Evidence |','|---|---:|---|---|']
    labels={'wd':'A3000 target 0 / LUN 0','wd-lun1':'A3000 target 0 / LUN 1','ncr':'A4000T / MMU','ncr-nommu':'A4000T / no MMU'}
    lines += [f'| {labels[r["label"]]} | 56/56 | Read/write recovery, cancellation and target-2 isolation | [run]({r["directory"]}/run.json) |' for r in positives]
    lines += ['',
        'Each case injects ten failures after 256 bytes actually cross the native DMA path. WD stops after byte-wise DMA with transfer count 256 remaining. NCR stops its active SCRIPTS request after a 256-byte memory transfer, with DBC=256 and an outstanding request still owned by the controller. Four phase errors and six silent stalls cover reads/writes, standalone sectors and second sectors of larger requests. [Emulator patch 0005](../emulator-patches/0005-active-dma-faults.patch) is opt-in through AMIGAROM_DMA_TEST; it supplies no guest trap or result override.','',
        '| Scenario | Verified behavior |','|---|---|',
        '| Phase error / timeout during read and write | Correct error, completed-byte count, unchanged caller data, next healthy command and no automatic write replay |',
        '| Error on second sector | io_Actual=512; completed prefix retained; failed/later read suffix untouched; partial write not committed |',
        '| Queued abort before worker starts | Immediate aborted reply; zero bytes; caller buffer untouched |',
        '| Active read / write abort after DMA prefix | IOERR_ABORTED; DMA request released before reply; no partial read published or partial write committed |',
        '| Active multi-sector abort | Completed prefix remains valid; io_Actual=512; incomplete and later sectors untouched |',
        '| Another target queued behind cancelled command | Target-2 peer completes correctly after recovery |',
        '| Abort after completion / unowned request | No mutation and no extra reply |',
        '| 32 queued reuse cycles and repeated aborts | Exactly one aborted reply per request; no stale messages |','',
        'Host verification requires all primary, boot-LUN and peer image hashes to match their complete original images after scratch restoration. Trace validation requires exactly ten post-DMA stops and ten matching release events per positive run, always on the correct image/LUN, with 256-byte hardware residuals. NCR release events execute through the real outstanding-request cancellation callback. A subsequent native command must succeed; no stopped request is left pending at the next injection.','',
        '## Regression and negative controls','',
        '| Group | Positive runs | Guest checks |','|---|---:|---:|',
        '| Active DMA recovery and request cancellation | 4 | 224 |',
        '| Cache flush, command-stage errors and simulated power cuts | 4 | 224 |',
        '| Native NCR boot and four-target isolation | 5 | 180 |',
        '| Complete classic matrix, A500 through A4000T plus CD32/CDTV | 23 | 533 |',
        '| Total | **36** | **1,161** |','',
        'The classic matrix retains stock-memory A500/A500+/A600, expanded A1000 direct-ROM loading, native boot transports, guest reboot, CDFS/media change, measured stereo/pause audio and WD multi-LUN/LUN-7-only boot. NCR repeats target-0 boot with/without the MMU, target-6-only boot and isolation across targets 0/2/5/6. Both fixture flags are explicitly disabled in all 28 ordinary regressions. Flush tests retain the r17 host proof of flushed persistence, unflushed loss and peer isolation.','',
        '| Expected-negative case | Result | Evidence |','|---|---|---|']
    for r in summary['negative_controls']:
        result='4 setup checks pass; 2 asynchronous/cancellation checks fail as expected' if r['category']=='cancellation_negative_control' else '8 guest checks pass; host flush durability fails as expected'
        lines.append(f'| {r["label"]} | {result} | [run]({r["directory"]}/run.json) |')
    lines += ['', '| Final positive case | Checks | Evidence |','|---|---:|---|']
    lines += [f'| {r["label"]} | {r["guest_checks_passed"]} | [run]({r["directory"]}/run.json) |' for r in summary['cases']]
    lines += ['', '## Build identity and reproduction','',
        f'Pinned AROS `{summary["source_revision"]}` plus patches 0001..0018; APL 1.1 changes. FS-UAE `{summary["emulator_build"]["source_revision"]}` plus separate emulator patches 0001..0005, preserving GPL/LGPL notices. [Engine manifest](emulator/emulator-cancel-build.json), [DMA fixtures](dma-cancel-media.json), [flush fixtures](storage-recovery-media.json).','']
    for label,pair in summary['banks'].items():
        lines += [f'- {label} main: `{pair[0]}`.',f'- {label} extension: `{pair[1]}`.']
    lines += [f'- Emulator: `{summary["emulator_build"]["binary_sha256"]}`.','',
        'Build with tools/build_aros.sh using the recorded source/configure settings, record to artifacts/cancel-r18, and link the CDTV extension with tools/link_cdtv_variant.sh and AROS_CDTV_OUTPUT_DIR set accordingly. Build the separate emulator using tools/build_fs_uae.sh. Prepare fresh media with tools/prepare_dma_media.py and retain the existing flush/NCR fixtures. Use fresh output directories for reruns.','',
        '```powershell',
        'wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_dma_matrix.py --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/cancel-r18-dma-verified',
        'wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_storage_recovery.py --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/cancel-r18-flush-verified',
        'wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_native_ncr.py --prefix cancel-final-ncr',
        'wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_native_ncr.py --prefix cancel-verified-ncr --case multi',
        'wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_classic_matrix.py --artifacts /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/cancel-r18 --emulator /home/jsopanen/.cache/amigarom/fs-uae-cancel-source/fs-uae --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/cancel-r18-classic-final',
        'wsl -d Ubuntu -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/write_dma_report.py',
        '```','',
        'The validators read the accepted paths shown above. For fresh output paths, update validator inputs before publishing new evidence. Original r16/r17 artifacts and emulator binaries remain intact.','',
        '## Remaining limits','']
    lines += ['- '+limit for limit in summary['limits']]
    lines += ['', '## API references','',
        '- [AROS Exec autodocs](https://developers.aros.org/cs/documentation/autodocs/exec.html): task creation and asynchronous request lifecycle.',
        '- [Amiga Exec device I/O manual](https://wiki.amigaos.net/wiki/Exec_Device_I/O): AbortIO attempts cancellation; callers still wait for completion before reusing request memory.','']
    (analysis/'DMA-CANCELLATION.md').write_text('\n'.join(lines),encoding='utf-8')
    print('Validated r18: 36 positive runs / 1161 checks; 4 expected-negative controls.')
    return summary

if __name__=='__main__': write_dma_report()
