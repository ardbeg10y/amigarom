"""Validate r20 per-unit deadlines, slow completion and shared interrupt storms."""
from collections import Counter
from pathlib import Path
import json
import re
import zlib
from write_irq_report import write_irq_report
from write_storage_recovery_report import ROOT,read,sha
from emulator_smoke import PROFILES

def write_deadline_report(milestone='r20'):
    assert milestone in ('r20','r21')
    prefs=milestone=='r21'
    summary=write_irq_report(milestone)
    analysis=ROOT/'analysis';directory=analysis/('emulator/prefs-r21-tests-final' if prefs else 'emulator/deadline-r20-tests-final')
    media=read(analysis/'deadline-stress-media.json')
    assert sha(ROOT/'tools/guest_deadline_stress.c')==media['source_sha256']
    manifest=read(ROOT/('artifacts/prefs-r21/build-manifest.json' if prefs else 'artifacts/deadline-r20/build-manifest.json'))
    assert manifest['local_patches'][-1]['path']==('patches/0021-mmu-safe-warm-reset.patch' if prefs else 'patches/0020-scsi-configurable-deadlines.patch')
    assert manifest['storage_recovery']['deadline_header_sha256']==sha(ROOT/'tools/native_scsi_deadlines.h')
    fixtures={m['name']:m for m in media['fixtures']}
    for f in fixtures.values():assert sha(Path(f['image']))==f['sha256']
    execution=read(directory/'execution.json')
    assert len(execution)==6 and all(c['launcher_returncode']==0 for c in execution)
    expected=Counter({(0x28,101,30):2,(0x28,102,120):2,(0x28,103,12):12,(0x28,104,12):2,
                      (0x28,105,30):1,(0x28,106,3):12,(0x2a,112,12):2,(0x35,121,12):3})
    positives=[];controls=[]
    for case in execution:
        path=directory/case['name'];run=read(path/'run.json');negative=case['negative']
        serial=(path/'guest-serial.log').read_text(errors='replace');log=(path/'emulator-stdout.log').read_text(errors='replace')
        pair=summary['banks']['general']
        if negative:pair=[b['sha256'] for b in read(ROOT/'artifacts/irq-r19/build-manifest.json')['banks']]
        assert [run['rom_sha256'],run['ext_sha256']]==pair and run['emulator_sha256']==summary['emulator_build']['binary_sha256']
        assert run['explicit_rom_load_verified'] and run['exit_code']==0 and run['stress_test_enabled']
        assert not any(run[k] for k in ('storage_test_enabled','dma_test_enabled','irq_test_enabled','simulated_powercut'))
        assert run['guest_smoke_pass']==(not negative)
        assert run['guest_checks_passed']==(4 if negative else 63) and run['guest_checks_failed']==(2 if negative else 0)
        assert sum(line.startswith('PASS ') for line in serial.splitlines())==run['guest_checks_passed']
        failures=[line for line in serial.splitlines() if line.startswith('FAIL ')]
        if negative:
            assert failures==['FAIL query configurable deadline ABI','FAIL set per-command deadline classes']
            assert 'AMIGAROM_GUEST_TEST_FAIL' in serial
        else:assert not failures and 'AMIGAROM_GUEST_TEST_PASS' in serial
        assert not any(s in serial for s in ('Software Failure!','Bus Error!','[CD32] data read failed'))
        for filename,identity in zip(('input-main.bin','input-extension.bin'),pair):
            data=(path/filename).read_bytes()
            assert sha(path/filename)==identity and str(path/filename) in log and f'{zlib.crc32(data):08x}' in log.lower()
        for capture in run['observations']:assert sha(path/capture['screenshot'])==capture['sha256']
        for key,value in PROFILES[case['profile']].items():assert run['config'][key]==value
        cpu=run['effective_cpu_log'][-1];cpu_name='68030' if case['profile']=='a3000' else '68040'
        assert 'CPU='+cpu_name+',' in cpu and cpu in log
        assert 'MMU='+('0' if case['profile']=='a4000t-nommu' else cpu_name)+',' in cpu
        assert run['config']['uae_boot_rom_uae']=='disabled'
        fixture=fixtures[case['fixture']]
        assert run['hardfile_input_sha256']==fixture['sha256']
        primary='extra-scsi0@1.hdf' if case['name']=='wd-lun1' else 'native-test.hdf'
        peer='extra-scsi2.hdf' if case['profile']=='a3000' else 'extra-scsi2_a4000t.hdf'
        for filename in {primary,peer,'native-test.hdf'}:assert sha(path/filename)==fixture['sha256'],(case['name'],filename)
        assert sha(path/'partition-extracted/C/GuestDeadline')==fixture['hunk_sha256']
        events=[dict(event=e,image=im,lun=int(lun),cmd=int(cmd,16),lba=int(lba),frames=int(fr),value=int(v))
                for e,im,lun,cmd,lba,fr,v in re.findall(r'STRESS_TEST event=(\w+) image=(\S+) lun=(\d+) cmd=([\da-f]+) lba=(\d+) frames=(\d+) value=(\d+)',log)]
        for event in events:assert event['image']==str(path/primary) and event['lun']==(1 if case['name']=='wd-lun1' else 0)
        stats={}
        if negative:assert not events
        else:
            def counts(name):return Counter((e['cmd'],e['lba'],e['frames']) for e in events if e['event']==name)
            assert counts('defer_status')==expected
            assert counts('complete_status')+counts('discard_status')==expected
            storms=Counter({(cmd,lba,frames+3):count for (cmd,lba,frames),count in expected.items()})
            assert counts('storm_start')==counts('storm_done')==storms
            pulse_total=sum(e['value'] for e in events if e['event']=='storm_done')
            assert pulse_total==54756
            assert all(e['value']==e['frames']*78 for e in events if e['event'] in ('storm_start','storm_done'))
            # Same slow requests must have a timeout/discard and a later success.
            for key in ((0x28,101,30),(0x28,102,120)):
                assert counts('complete_status')[key]==counts('discard_status')[key]==1
            assert counts('complete_status')[(0x28,104,12)]==1 # Arrives after expiry while worker is held off CPU.
            metrics={k:int(v) for k,v in re.findall(r'STRESS_METRICS (\w+)=(\d+)',serial)}
            assert metrics['high']>10000 and metrics['low']>10000 and metrics['isr_aborts']>=6
            deadlines=Counter((int(ms),int(ticks)) for ms,ticks in re.findall(r'\[STORAGEDEADLINE\] expired gen \d+ ms (\d+) ticks (\d+)',serial))
            assert deadlines==Counter({(150,8):1,(2000,100):1,(100,5):3}),deadlines
            assert serial.count('[STORAGEIRQ] deadline-cancel gen ')==1
            assert 'PASS late good status cannot replace timeout while worker scheduling is delayed' in serial
            assert 'PASS 12 storm completion versus ISR cancellation races preserve counts and buffers' in serial
            assert 'PASS storm sweep observes cancellation and successful completion' in serial
            ignored=[int(n) for n in re.findall(r'\[(?:A3000IRQ|A4000TIRQ)\].*? ignored (\d+)',serial)]
            assert ignored and max(ignored)>=1 # The late successful status is acknowledged but rejected.
            stats=dict(shared_interrupts=metrics,scheduled_pulses=pulse_total,slow_status_transactions=36,
                all_status_callbacks_accounted=True,all_storms_finished=True,
                watchdog_expirations=[dict(ms=ms,ticks=ticks,count=count) for (ms,ticks),count in sorted(deadlines.items())],
                late_completion_rejected=True,minimum_ignored_controller_events=max(ignored),
                callback_counts=[dict(kind=kind,cmd=cmd,lba=lba,frames=frames,count=count)
                    for kind in ('defer_status','complete_status','discard_status','storm_done')
                    for (cmd,lba,frames),count in sorted(counts(kind).items())])
        row=dict(label=case['name'],category='deadline_negative_control' if negative else 'scsi_deadlines',transport='stress',
            directory=str(path.relative_to(analysis)),host_validation=dict(all_images_restored=True,peer_isolated=True,stats=stats,expected_negative=negative),**run)
        (controls if negative else positives).append(row)
    summary['cases']+=positives;summary['negative_controls']+=controls
    summary.update(validated_runs=44,guest_checks_total=1561,deadline_stress_runs=4,deadline_stress_checks=252,
        expected_negative_controls=8,negative_guest_checks=50,negative_guest_checks_passed=40,expected_negative_guest_failures=10,
        completion='PORTS ISR signals the sleeping worker; per-unit read/write/flush millisecond deadlines round upward using Exec VBlankFrequency. Accepted completion stops the watchdog; expiry rejects late good status.',
        deadline_api=dict(header='tools/native_scsi_deadlines.h',header_sha256=sha(ROOT/'tools/native_scsi_deadlines.h'),
            version=1,get_command='0x8001',set_command='0x8002',size_bytes=16,minimum_ms=20,maximum_ms=120000,default_ms=2000,
            classes=['read','write','flush'],scope='Per unit, shared by open handles; applies to each hardware command attempt, not the entire multi-sector IORequest.',
            quantization='Ceiling milliseconds * Exec VBlankFrequency / 1000; tested at 50 Hz PAL.'))
    assert len(summary['cases'])==44 and sum(r['guest_checks_passed'] for r in summary['cases'])==1561
    summary['fixes'] += ['Versioned private GET/SET deadline controls validate all fields before atomically updating per-unit read/write/flush policy in the worker.',
        'Milliseconds round upward using Exec VBlankFrequency; zero fields select the 2000-ms default.',
        'The watchdog stops after completion; IRQ handlers acknowledge but reject status after expiry. A late good status cannot supersede an already-expired command when worker scheduling is delayed.']
    summary['limits']=[
        'Emulator evidence only. Physical A3000/A4000T IRQ timing/routing, real drive latency, DMA coherency and power-loss durability remain unvalidated.',
        'The configuration ABI is private to these two native devices; it is not a standard AmigaOS scsi.device interface. Settings are per unit, persist until reset/reconfiguration and affect subsequent hardware commands/attempts. They are not persistent preferences or an end-to-end deadline for a queued/multi-sector request.',
        'Deadline resolution is one VBlank tick, rounded upward from 20..120000 ms using Exec VBlankFrequency. This suite measures PAL 50 Hz only; NTSC 60 Hz conversion, very long waits, all minimum/maximum timing boundaries and disrupted/missing VBlank service still need runtime validation.',
        'Slow-command injection postpones controller completion-status publication after the actual data/backend operation. It models completion latency without pre-existing pending status that shared pulses could service early. It does not model slow byte-by-byte target data delivery, disconnect/reselection or physical bus arbitration.',
        'Storms inject a bounded train of shared PORTS pulses every four scanlines. High/low priority guest observers verify service; pulses can coalesce and overlapping trains do not imply one interrupt per scheduled pulse. Sustained level-held storms, other real shared devices and a broader scheduler/IRQ priority matrix remain untested.',
        'Timeout is terminal once latched. Cancellation still takes priority when its flag and deadline expiry are both ready. Applications must wait for the single final reply before reusing memory. Cancelled/timed-out writes or flushes may already be committed and do not promise rollback.',
        'Initialization/probing and controller abort/reset retain bounded polling; ordinary command completion remains ISR/signal driven. NCR remains targets 0-6 at LUN 0, asynchronous, one outstanding command, 512-byte sectors and 32-bit byte offsets.',
        'Cache, active-DMA, IRQ-wire and slow-status/storm fixtures have independent flags, all disabled for the 28 ordinary regressions. Broader sense handling, retry backoff, unsupported flush capability handling, removable/large/non-512-byte disks and NCR nonzero LUNs remain open.',
        'The ROM remains two 512 KiB banks with a CDTV-specific extension. Physical ROM packages, original A1000 bootstrap/WCS delivery, broad software compatibility, source/license release inventory and reproducible dates remain unfinished.',
    ]
    if prefs:return summary # The persistence writer adds current timing/reboot evidence and limits.
    (analysis/'emulator/scsi-deadlines.json').write_text(json.dumps(summary,indent=2))
    index_path=analysis/'emulator/compatibility.json';index=read(index_path)
    index['scsi_deadlines']=summary
    if 'ntsc_persistence' not in index:
        index.update(current_build=summary['current_build'],latest_validation='scsi_deadlines')
    index_path.write_text(json.dumps(index,indent=2))
    lines=['# Configurable SCSI deadlines and shared-interrupt stress','',
        '**Historical r20 milestone.** The [r21 NTSC/persistence report](NTSC-SCSI-PERSISTENCE.md) supersedes the NTSC and configuration-delivery limits below.','',
        'Validated **18 November 2026, r20**: **44 positive emulator runs / 1,561 guest checks**, all passing. Four new deadline/storm runs contribute 252 checks. The exact same final ROM repeats the 1,309-check native/classic/cache/DMA/IRQ matrix, including CD32/CDTV stereo and pause measurements. Eight expected-negative controls are excluded from positive totals.','',
        'Current banks: [general manifest](../artifacts/deadline-r20/build-manifest.json), [CDTV manifest](../artifacts/deadline-r20/cdtv/build-manifest.json). [Machine-readable compatibility](emulator/scsi-deadlines.json) retains configurations, exact hashes, callbacks, interrupt counts, captures and image validation. [TODO](../TODO.md) tracks the remaining work.','',
        '## Deadline configuration','',
        'Both native devices expose the original versioned [deadline control header](../tools/native_scsi_deadlines.h). These are private commands, not additions to the standard AmigaOS SCSI ABI. Pass a 16-byte NativeSCSIDeadlines structure via io_Data with io_Length=16; version must be 1. NSCMD_GETDEADLINES (8001) returns effective read_ms/write_ms/flush_ms. NSCMD_SETDEADLINES (8002) accepts 20..120000 milliseconds per field; zero selects 2000 milliseconds. Successful configuration commands return io_Actual=16. Invalid version, size, null buffer or range returns IOERR_BADLENGTH and zero bytes. All fields are validated before any setting changes.','',
        'Settings belong to the unit and are shared by all its open handles. Other targets/LUNs retain their own settings. Configuration requests use the existing FIFO worker: they take effect when executed, and cancelling a queued configuration request changes nothing. Each subsequent hardware command/attempt receives its class deadline, including zero-payload flushes. REQUEST SENSE inherits the active request class limit; discovery READ CAPACITY retains bounded startup polling. A timeout is not a total deadline for queueing, an entire multi-sector request or all transient retries combined. Settings are volatile and reset with the device.','',
        'The watchdog converts milliseconds to a ceiling number of ticks using Exec VBlankFrequency. At PAL 50 Hz, 150 ms becomes 8 ticks; 100 ms becomes 5; the 2000-ms default remains 100 ticks. A four-second read deadline lets the tested 120-frame (about 2.4-second) command complete. NTSC conversion is implemented but not runtime-validated in this milestone. See [AROS patch 0020](../patches/0020-scsi-configurable-deadlines.patch).','',
        '## Completion-ordering fix','',
        'Review found that the earlier worker checked latched IRQ completion before deadline expiration. If the worker was held off the CPU, a late IRQ could set completion after the watchdog expired and turn the result into success. r20 makes timeout terminal: IRQ handlers still acknowledge late controller status but do not accept it as completion; the watchdog stops decrementing once completion has been accepted. Cancellation keeps priority when both cancellation and expiry flags are ready.','',
        'The new regression test starts a 12-frame command with a 5-tick deadline, then holds the priority-0 worker off the CPU with a priority-10 caller while interrupts remain enabled. Expiry occurs, good status arrives later, and only then is the worker allowed to run. It must return timeout, io_Actual=0, unchanged caller data and one reply. Driver traces require at least one ignored controller event. This passes on both controllers and all four configurations.','',
        '## Slow completions and shared-interrupt storms','',
        '| Case | Checks | High-priority shared IRQ observer | Low-priority observer | Evidence |','|---|---:|---:|---:|---|']
    labels={'wd':'A3000 target 0 / LUN 0','wd-lun1':'A3000 target 0 / LUN 1','ncr':'A4000T / MMU','ncr-nommu':'A4000T / no MMU'}
    for r in positives:
        m=r['host_validation']['stats']['shared_interrupts']
        lines.append(f'| {labels[r["label"]]} | 63/63 | {m["high"]:,} | {m["low"]:,} | [run]({r["directory"]}/run.json) |')
    lines += ['',
        'Every positive run delays 36 controller status publications and schedules 54,756 independent shared PORTS pulses, one every four scanlines in each bounded train. The trains overlap and continue briefly after command reset/cancellation. Guest handlers at chain priorities +40 and -40 count actual serviced interrupts on both sides of the storage handler. Each must observe over 10,000 interrupts. Actual counts differ from scheduled pulse counts because interrupt requests can coalesce.','',
        'The [separate emulator fixture](../emulator-patches/0007-slow-status-interrupt-stress.patch), enabled only by AMIGAROM_STRESS_TEST, postpones publication of WD successful status or NCR SCRIPTS completion status. Shared pulses therefore cannot prematurely service a storage status that is already pending. Data/backend operations still occur normally before the delayed status; write/flush timeout is not rollback. Delayed callbacks carry a controller generation and are discarded after reset or a different command. Every callback and storm train must be accounted for by the host validator. No guest trap/result override is used.','',
        '| Scenario | Verified behavior |','|---|---|',
        '| Invalid API version, null/short buffer, below/above bounds | Error, zero completed bytes and no partial policy mutation |',
        '| Second open handle / different target | Same-unit configuration visible; independent target unchanged |',
        '| Inclusive 20/120000-ms values; zero reset | Accepted and returned correctly; zero restores 2000-ms defaults |',
        '| 30-frame read with 150 ms then 1000 ms | Timeout at 8 ticks, then the same slow operation succeeds with a longer limit |',
        '| 120-frame read with default then 4000 ms | Old two-second default times out; extended limit permits correct completion under storm |',
        '| Slow write with short read policy | Uses the separate write limit; payload intact and restored afterward |',
        '| Slow flush with 100 ms then 600 ms | Correct timeout then success, acknowledged data intact and marker restored |',
        '| 12 completion-versus-VBlank AbortIO races | Both cancellation and success, correct counts/buffers, one reply |',
        '| Queued configuration cancellation | Update removed before execution; active read cancellation wakes worker; queued peer completes |',
        '| Configured expiry and cancellation simultaneously ready | Trace confirms both; cancellation wins |',
        '| Late good status while worker cannot run | Earlier timeout remains terminal; late IRQ acknowledged and ignored |',
        '| Caller priorities +10 and -5 during storms | Repeated slow commands complete without starving worker or losing replies |','',
        'All primary, boot-LUN and target-2 peer images must match their complete original hashes after marker restoration. All 36 deferred status callbacks must end in completion or discard; all 36 storm trains must finish. Host checks require exact expired policies: 150 ms/8 ticks once, 2000 ms/100 ticks once and 100 ms/5 ticks three times. The suite restores default configuration and leaves no stale replies. First pilots under emulator/deadline-first-* used the earlier guest without the worker-starvation regression; they are excluded. Accepted guest/media identities are recorded separately.','',
        '## Full compatibility matrix','',
        '| Group | Runs | Guest checks |','|---|---:|---:|',
        '| Configurable deadlines / slow status / shared storms | 4 | 252 |',
        '| IRQ/watchdog/cancellation races | 4 | 148 |',
        '| Active DMA recovery/cancellation | 4 | 224 |',
        '| Cache flush / command-stage errors | 4 | 224 |',
        '| Native NCR boot / multiple targets | 5 | 180 |',
        '| Classic model matrix | 23 | 533 |',
        '| Total | **44** | **1,561** |','',
        'The unchanged classic cases include stock/expanded A500/A500+/A600, expanded direct-ROM A1000, A1200/A2000/A3000/A4000/A4000T and CD32/CDTV. They repeat native boot paths, guest reboot, CDFS/media change, digital audio, WD independent LUNs and LUN-7-only boot. NCR repeats target-0 MMU/non-MMU boot, target-6-only boot and four-target restoration/isolation. All four fixture flags are off in the 28 ordinary regressions.','',
        '| Accepted case | Checks | Evidence |','|---|---:|---|']
    lines += [f'| {r["label"]} | {r["guest_checks_passed"]} | [run]({r["directory"]}/run.json) |' for r in summary['cases']]
    lines += ['', '## Expected-negative controls','',
        'Two r19 controls reject the new GET/SET commands, producing four expected failed assertions and eight successful setup checks. Together with the prior polling, asynchronous-cancellation and no-op-flush controls, eight controls have 50 guest assertions (40 passes / 10 expected failures), excluded from positive totals; no-op flush controls also fail host durability despite guest success. All use the identical final emulator binary.','',
        '| Control | Expected limitation | Evidence |','|---|---|---|']
    for r in summary['negative_controls']:
        kind=r['category'];label='No configurable deadline API' if kind=='deadline_negative_control' else 'Polling bypasses masked-IRQ watchdog' if kind=='irq_negative_control' else 'No asynchronous cancellation' if kind=='cancellation_negative_control' else 'No-op flush fails host durability'
        lines.append(f'| {r["label"]} | {label} | [run]({r["directory"]}/run.json) |')
    lines += ['', '## Build identity and reproduction','',
        f'AROS `{summary["source_revision"]}` plus patches 0001..0020; original changes retain APL 1.1. FS-UAE `{summary["emulator_build"]["source_revision"]}` plus separate patches 0001..0007, preserving GPL/LGPL notices. [Engine manifest](emulator/emulator-deadline-build.json), [stress media](deadline-stress-media.json), [guest source](../tools/guest_deadline_stress.c).','']
    for label,pair in summary['banks'].items():lines += [f'- {label} main: `{pair[0]}`.',f'- {label} extension: `{pair[1]}`.']
    lines += [f'- Emulator: `{summary["emulator_build"]["binary_sha256"]}`.','',
        'Build/record with tools/build_aros.sh and tools/record_aros_build.py to artifacts/deadline-r20; link CDTV with AROS_CDTV_OUTPUT_DIR set to artifacts/deadline-r20/cdtv. Build the separate engine with tools/build_fs_uae.sh, prepare fresh stress fixtures with tools/prepare_deadline_media.py, and run tools/run_deadline_matrix.py. Repeat run_classic_matrix.py, run_storage_recovery.py, run_dma_matrix.py, run_irq_matrix.py and run_native_ncr.py with explicit r20 artifacts/emulator and fresh evidence paths. The accepted paths are named in the validators; update them for fresh reruns before publishing evidence.','',
        '```powershell',
        'wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_deadline_matrix.py --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/deadline-r20-tests-final',
        'wsl -d Ubuntu -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/write_deadline_report.py',
        '```','',
        'Earlier ROMs/emulator binaries and build-specific evidence remain intact. The [r19 report](STORAGE-INTERRUPTS.md) preserves the original fixed-deadline milestone.','',
        '## Remaining limits','']
    lines += ['- '+limit for limit in summary['limits']]
    (analysis/'SCSI-DEADLINES.md').write_text('\n'.join(lines)+'\n',encoding='utf-8')
    print('Validated r20: 44 positive runs / 1561 checks; 8 expected-negative controls.')
    return summary

if __name__=='__main__':write_deadline_report()
