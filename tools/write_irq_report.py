"""Validate r19 native IRQ/watchdog/cancellation races and complete regressions."""
from collections import Counter
from pathlib import Path
import json
import re
import zlib
from write_dma_report import write_dma_report
from write_storage_recovery_report import ROOT,read,sha
from emulator_smoke import PROFILES

def write_irq_report(milestone='r19'):
    assert milestone in ('r19','r20','r21')
    deadline=milestone in ('r20','r21')
    summary=write_dma_report(milestone)
    analysis=ROOT/'analysis'; directory=analysis/('emulator/prefs-r21-irq-final' if milestone=='r21' else 'emulator/deadline-r20-irq-final' if deadline else 'emulator/irq-r19-tests-final')
    media=read(analysis/'irq-storage-media.json')
    assert sha(ROOT/'tools/guest_irq_storage.c')==media['source_sha256']
    fixtures={m['name']:m for m in media['fixtures']}
    for fixture in fixtures.values(): assert sha(Path(fixture['image']))==fixture['sha256']
    execution=read(directory/'execution.json')
    assert len(execution)==6 and all(c['launcher_returncode']==0 for c in execution)
    if milestone=='r21':
        recheck=read(analysis/'emulator/prefs-r21-irq-recheck/execution.json')
        assert len(recheck)==1 and recheck[0]['name']=='wd-lun1' and recheck[0]['launcher_returncode']==0
    arms=Counter({(0x28,88):2,(0x28,89):1,(0x28,90):24,(0x28,91):1,(0x28,92):1,(0x28,93):1,(0x35,120):2})
    positives=[];controls=[]
    for case in execution:
        path=(analysis/'emulator/prefs-r21-irq-recheck/wd-lun1') if milestone=='r21' and case['name']=='wd-lun1' else directory/case['name']
        run=read(path/'run.json');negative=case['negative']
        serial=(path/'guest-serial.log').read_text(errors='replace');log=(path/'emulator-stdout.log').read_text(errors='replace')
        pair=summary['banks']['general']
        if negative: pair=[b['sha256'] for b in read(ROOT/'artifacts/cancel-r18/build-manifest.json')['banks']]
        assert [run['rom_sha256'],run['ext_sha256']]==pair
        assert run['emulator_sha256']==summary['emulator_build']['binary_sha256']
        assert run['explicit_rom_load_verified'] and run['exit_code']==0 and run['irq_test_enabled']
        assert not run['storage_test_enabled'] and not run['dma_test_enabled'] and not run['simulated_powercut']
        assert not run.get('stress_test_enabled',False)
        assert run['guest_smoke_pass']==(not negative)
        assert run['guest_checks_passed']==(4 if negative else 37) and run['guest_checks_failed']==(1 if negative else 0)
        assert sum(line.startswith('PASS ') for line in serial.splitlines())==run['guest_checks_passed']
        failures=[line for line in serial.splitlines() if line.startswith('FAIL ')]
        if negative:
            assert failures==['FAIL masked controller IRQ reaches watchdog instead of polling success']
            assert 'AMIGAROM_GUEST_TEST_FAIL' in serial
        else:
            assert not failures and 'AMIGAROM_GUEST_TEST_PASS' in serial
            assert serial.count('PASS 24 interrupt-handler abort versus completion races preserve data and byte counts')==1
            assert 'PASS race sweep observes both cancellation and completed outcomes' in serial
            assert serial.count('[STORAGEIRQ] deadline-cancel gen ')==1
        assert not any(t in serial for t in ('Software Failure!','Bus Error!','[CD32] data read failed'))
        for filename,identity in zip(('input-main.bin','input-extension.bin'),pair):
            data=(path/filename).read_bytes()
            assert sha(path/filename)==identity and str(path/filename) in log and f'{zlib.crc32(data):08x}' in log.lower()
        for capture in run['observations']: assert sha(path/capture['screenshot'])==capture['sha256']
        for key,value in PROFILES[case['profile']].items(): assert run['config'][key]==value
        cpu=run['effective_cpu_log'][-1];cpu_name='68030' if case['profile']=='a3000' else '68040'
        assert 'CPU='+cpu_name+',' in cpu and cpu in log
        assert 'MMU='+('0' if case['profile']=='a4000t-nommu' else cpu_name)+',' in cpu
        assert run['config']['uae_boot_rom_uae']=='disabled'
        fixture=fixtures[case['fixture']]
        assert run['hardfile_input_sha256']==fixture['sha256']
        primary='extra-scsi0@1.hdf' if case['name']=='wd-lun1' else 'native-test.hdf'
        peer='extra-scsi2.hdf' if case['profile']=='a3000' else 'extra-scsi2_a4000t.hdf'
        for filename in {primary,peer,'native-test.hdf'}: assert sha(path/filename)==fixture['sha256'],(case['name'],filename)
        assert sha(path/'partition-extracted/C/GuestIRQ')==fixture['hunk_sha256']
        events=[dict(event=m[0],image=m[1],lun=int(m[2]),cmd=int(m[3],16),lba=int(m[4]),mode=int(m[5]))
            for m in re.findall(r'IRQ_TEST event=(\w+) image=(\S+) lun=(\d+) cmd=([\da-f]+) lba=(\d+) mode=(\d+)',log)]
        for event in events:
            assert event['image']==str(path/primary) and event['lun']==(1 if case['name']=='wd-lun1' else 0)
        def counts(kind): return Counter((e['cmd'],e['lba']) for e in events if e['event']==kind)
        assert counts('arm')==(Counter({(0x28,88):1}) if negative else arms)
        irq_stats={}
        if not negative:
            assert counts('suppress')==Counter({(0x28,88):2})
            deferred=arms-Counter({(0x28,88):2})
            assert counts('defer')==deferred and counts('deliver')+counts('discard')==deferred
            assert counts('shared_pulse')==Counter({(0x28,91):1,(0x28,92):1})
            assert counts('discard')[(0x28,91)]==1 and counts('deliver')[(0x28,90)]>0
            if case['profile']=='a3000':
                hardware=[dict(generation=int(g),event=int(e),status=int(s,16),count=int(c),ignored=int(i)) for g,e,s,c,i in re.findall(
                    r'\[A3000IRQ\] gen (\d+) event (-?\d+) status ([\da-f]+) count (\d+) ignored (\d+)',serial)]
                assert '[A4000TIRQ]' not in serial
            else:
                hardware=[dict(generation=int(g),event=int(e),dstat=int(d,16),sstat=int(s,16),cookie=int(k,16),count=int(c),ignored=int(i)) for g,e,d,s,k,c,i in re.findall(
                    r'\[A4000TIRQ\] gen (\d+) event (-?\d+) D ([\da-f]+) S ([\da-f]+) cookie ([\da-f]+) count (\d+) ignored (\d+)',serial)]
                for event in hardware:
                    if event['event']==1 and event['dstat']&4:
                        assert event['cookie']==0x4e000000|(event['generation']&0xffffff)
                assert '[A3000IRQ]' not in serial
            assert len(hardware)>200
            assert all(r['count']<=r['generation'] for r in hardware)
            assert all(b['generation']>a['generation'] and b['count']>=a['count'] for a,b in zip(hardware,hardware[1:]))
            assert sum(r['event']==-1 for r in hardware)==1
            assert sum(r['event']==-2 for r in hardware)>0
            assert sum(r['event']==1 for r in hardware)>200
            irq_stats=dict(controller_interrupts=hardware[-1]['count'],watchdog_timeouts=1,
                cancellation_and_watchdog_both_ready=1,interrupt_abort_races=24,
                shared_late_duplicate_pulses=2,event_counts=[dict(cmd=cmd,lba=lba,kind=kind,count=count)
                    for kind in ('arm','defer','deliver','discard','suppress','shared_pulse') for (cmd,lba),count in sorted(counts(kind).items())])
        else: assert '[A3000IRQ]' not in serial and '[A4000TIRQ]' not in serial
        row=dict(label=case['name'],category='irq_negative_control' if negative else 'storage_interrupts',transport='irq',
            directory=str(path.relative_to(analysis)),host_validation=dict(all_images_restored=True,peer_isolated=True,
            irq_stats=irq_stats,expected_negative=negative),**run)
        (controls if negative else positives).append(row)
    summary['cases']+=positives;summary['negative_controls']+=controls
    summary.update(validated_runs=40,guest_checks_total=1309,interrupt_runs=4,interrupt_checks=148,
        expected_negative_controls=6,negative_guest_checks=38,negative_guest_checks_passed=32,expected_negative_guest_failures=6,
        completion='PORTS controller ISR acknowledges and latches status; worker waits on signals; 100-VBlank command watchdog; cancellation wakes the worker.',
        remaining_polling='Bounded hardware polling is retained only for controller discovery/probe before worker startup and controller reset/abort recovery.')
    assert len(summary['cases'])==40 and sum(r['guest_checks_passed'] for r in summary['cases'])==1309
    summary['fixes'] += ['WD SuperDMAC INTEN and NCR SIEN/DIEN now enable native controller interrupts for worker commands.',
        'Shared-chain handlers acknowledge only owned controller status and wake the worker; they do not copy caller data or perform recovery.',
        'A VBlank watchdog and explicit cancellation signal prevent a sleeping worker from hanging after a lost IRQ.',
        'Arming/masking/draining use interrupt-disabled transitions; NCR SCRIPTS completion cookies include the command generation. Cancellation wins when its flag and watchdog expiration are both ready.']
    summary['limits']=[
        'Emulator evidence only. Physical A3000/A4000T interrupt routing/timing, drive behavior and real DMA/cache coherency remain unvalidated.',
        'Ordinary worker command completion is interrupt-driven. Initialization/probing and controller abort/reset retain bounded polling. The command deadline is fixed at 100 VBlank ticks (about 2 seconds PAL / 1.67 seconds NTSC), so configurable per-command deadlines and slower drives need validation.',
        'Cancellation is exercised from a VBlank interrupt handler and from tasks at priorities +10 and -5, with a priority-0 worker. This is not an exhaustive interrupt-priority, interrupt-storm or scheduler stress test.',
        'The shared PORTS chain can service pending controller status when another source raises the shared interrupt. Delayed-wire cases may therefore finish before their scheduled wire callback; the validator accepts delivery or a discarded already-serviced callback. The lost-IRQ proof also masks the CPU PORTS source, preserving the independent VBlank watchdog.',
        'Late tests invalidate delayed emulator callbacks on controller reset, then inject an unowned shared PORTS pulse. They do not simulate arbitrary stale device status during a different live WD command. NCR generation cookies reject mismatched SIR completions, but arbitrary hardware status corruption is outside this suite.',
        'A cancelled write or flush can already have reached a physical drive. Cancellation does not promise rollback. Request memory must remain valid until WaitIO completes; the tests require one reply and preserve completed-sector counts.',
        'NCR remains narrow asynchronous targets 0-6 / LUN 0, one outstanding command, 512-byte sectors and 32-bit byte offsets. Disconnect/reselection, synchronous negotiation, tagged queues and NCR nonzero LUNs remain open.',
        'Cache, active-DMA and IRQ fixtures use independent opt-in flags. All are disabled in the 28 ordinary boot/storage regressions. Physical power-loss durability, broader sense handling, configurable retry delays, unsupported flush capability handling and drive removal remain open.',
        'The ROM remains two 512 KiB banks with a separate CDTV extension layout. Physical ROM delivery, original A1000 bootstrap/WCS loading, broad software compatibility and reproducible build dates remain unfinished.',
    ]
    if deadline: return summary # The deadline writer adds slow/status-storm cases and current limits.
    (analysis/'emulator/storage-interrupts.json').write_text(json.dumps(summary,indent=2))
    index_path=analysis/'emulator/compatibility.json';index=read(index_path)
    index['storage_interrupts']=summary
    if 'scsi_deadlines' not in index:
        index.update(current_build=summary['current_build'],latest_validation='storage_interrupts')
    index_path.write_text(json.dumps(index,indent=2))
    lines=['# Native SCSI interrupt completion and cancellation races','',
        '**Historical r19 milestone.** The [r20 deadline and storm report](SCSI-DEADLINES.md) supersedes the fixed-deadline and stress-test limits below.','',
        'Validated **18 November 2026, r19**: **40 positive emulator runs / 1,309 guest checks**, all passing. Four new interrupt/race runs pass 148 checks; the same final ROM repeats the 1,161-check classic, native NCR, cache-flush and active-DMA matrix. CD32/CDTV stereo tones and pause silence are measured again. Six old-ROM controls are excluded from positive totals.','',
        'Current ROMs: [general manifest](../artifacts/irq-r19/build-manifest.json), [CDTV manifest](../artifacts/irq-r19/cdtv/build-manifest.json). [Machine-readable compatibility](emulator/storage-interrupts.json) records every accepted case, exact ROM/emulator/media identities, traces and host image checks. The [TODO list](../TODO.md) preserves remaining hardware/protocol work.','',
        '## Interrupt-driven implementation','',
        'The native WD and NCR workers now sleep on an Exec signal for command completion. Their PORTS interrupt servers acknowledge controller status, latch it in the controller queue and signal the owning worker. The worker performs cache synchronization, caller-buffer publication and recovery after waking. No ordinary worker command completes by reading controller status in a polling loop.','',
        'A3000 enables SuperDMAC INTEN for every worker command, including commands with no DMA payload. The handler checks that gate and WD ASR interrupt status, reads/acknowledges the WD status and masks the controller interrupt until the next command is armed. NCR enables fatal SCSI causes through SIEN and DMA completion/error causes through DIEN; its handler checks ISTAT, acknowledges DSTAT/SSTAT0 and latches the SCRIPTS completion cookie. The shared chain remains available to other devices.','',
        'A VBlank server decrements a 100-tick deadline only while a command is armed. If no IRQ arrives, it signals the worker with an expired deadline. AbortIO also signals the worker after setting cancellation, so it no longer depends on a polling loop noticing that flag. If cancellation and expiration are both ready, cancellation wins. Hardware masking, stale-status draining, queue ownership and command arming use short interrupt-disabled sections. Each NCR SCRIPTS INT embeds a command-generation cookie, which the handler validates before accepting completion.','',
        'Controller detection/probing before worker startup and hardware abort/reset recovery retain bounded polling. They are explicitly outside the interrupt-driven ordinary-command path. Native FIFO request queues, cache flushes and DMA bounce-buffer ownership are preserved. The permanent NCR base remains 46 bytes, with queues/interrupt servers allocated only after native controller detection. See [AROS patch 0019](../patches/0019-storage-interrupt-completion.patch).','',
        '## Interrupt, timeout and cancellation tests','',
        '| Case | Guest checks | Evidence |','|---|---:|---|']
    labels={'wd':'A3000 target 0 / LUN 0','wd-lun1':'A3000 target 0 / LUN 1','ncr':'A4000T / MMU','ncr-nommu':'A4000T / no MMU'}
    lines += [f'| {labels[r["label"]]} | 37/37 | [run]({r["directory"]}/run.json) |' for r in positives]
    lines += ['',
        'Every case uses native RDB boot with the UAE boot ROM disabled and a separate target-2 peer. The original [guest suite](../tools/guest_irq_storage.c) installs a VBlank test server that calls AbortIO from interrupt context. A separate opt-in [emulator IRQ-wire fixture](../emulator-patches/0006-storage-interrupt-wire-tests.patch) suppresses/delays only interrupt delivery while controller status/data remain real. It also generates unowned shared PORTS pulses after cancelled or completed commands. No guest trap or guest-result override is used.','',
        '| Scenario | Required result |','|---|---|',
        '| CPU PORTS masked after a good controller transfer | Independent watchdog expires after about 100 VBlank ticks; correct timeout, zero completed bytes and unchanged caller buffer |',
        '| Delayed controller IRQ | One successful reply and correct read data; shared-chain service of already-pending status is allowed |',
        '| 24 completion-versus-interrupt-handler-abort races | Both completed and cancelled outcomes observed; valid byte counts/data, one reply per request |',
        '| Queued AbortIO from VBlank ISR | Only the queued request is removed; active request can subsequently be cancelled; peer still completes |',
        '| Delayed callback after cancellation/reset | Callback is discarded; an unowned late shared pulse causes no reply or caller write |',
        '| Duplicate shared pulse after completion | No second reply; next command succeeds |',
        '| Watchdog and ISR cancellation simultaneously ready | Driver trace confirms both flags; cancellation wins with one aborted reply |',
        '| Flush completion pending during ISR cancellation | Worker wakes and recovers; acknowledged data stays intact; explicit retry flush succeeds |',
        '| Caller priorities +10 and -5 | Requests complete through the priority-0 worker without caller starvation |','',
        'The validator requires all primary, peer and boot-LUN images to match their complete input hashes after marker restoration. Each positive IRQ run arms 32 wire cases (including 24 races), suppresses two native IRQs, accounts for all 30 deferred callbacks as delivered or discarded, and observes exactly two late/duplicate shared pulses. It requires more than 200 controller-IRQ completions, exactly one lost-IRQ watchdog result, a trace confirming cancellation and watchdog both ready, and matching NCR generation cookies.','',
        'Other devices can raise the shared PORTS line while storage status is pending. Several deferred callbacks are therefore discarded after the real interrupt server has already serviced that status. The test and report retain that behavior rather than claiming every requested delay is an isolated point-to-point interrupt delay. The explicit lost-IRQ test masks CPU PORTS, so this shared-chain behavior cannot make it pass through an incidental IRQ.','',
        '## Full regression matrix on the same final ROM','',
        '| Group | Runs | Guest checks |','|---|---:|---:|',
        '| Interrupts, watchdogs and cancellation races | 4 | 148 |',
        '| Active DMA recovery and cancellation | 4 | 224 |',
        '| Cache flush and command-stage errors | 4 | 224 |',
        '| Native NCR boot and target isolation | 5 | 180 |',
        '| Full classic matrix | 23 | 533 |',
        '| Total | **40** | **1,309** |','',
        'The classic matrix covers stock/expanded A500/A500+/A600, expanded A1000 direct-ROM loading, A1200/A2000/A3000/A4000/A4000T, CD32/CDTV, native boot transports, guest reboot, CDFS/media change, measured audio and WD multi-LUN/LUN-7 boot. NCR repeats target-0 boot with/without the MMU, target-6-only boot and four-target isolation. Cache and active-DMA cases retain exact byte-count, caller-buffer, restoration, flush-durability and peer-isolation checks. All three fixture flags are explicitly off in ordinary regressions.','',
        '| Accepted positive case | Checks | Evidence |','|---|---:|---|']
    lines += [f'| {r["label"]} | {r["guest_checks_passed"]} | [run]({r["directory"]}/run.json) |' for r in summary['cases']]
    lines += ['', '## Expected-negative controls','',
        'All six controls use the identical final emulator binary. Two r18 polling controls fail the masked-IRQ timeout assertion: despite the masked CPU interrupt source, they read good controller status and return success immediately. This distinguishes IRQ/watchdog behavior from the old polling implementation. The earlier r17 controls fail asynchronous/cancellation assertions, and r16 controls fail host durability despite guest success. Their 38 guest assertions comprise 32 passes and six expected failures; all are excluded from positive totals.','',
        '| Control | Result | Evidence |','|---|---|---|']
    for r in summary['negative_controls']:
        outcome='Old polling bypasses masked-IRQ watchdog: expected guest failure' if r['category']=='irq_negative_control' else 'Missing asynchronous cancellation: expected guest failures' if r['category']=='cancellation_negative_control' else 'No-op flush: expected host durability failure'
        lines.append(f'| {r["label"]} | {outcome} | [run]({r["directory"]}/run.json) |')
    lines += ['', '## Build identity and reproduction','',
        f'AROS `{summary["source_revision"]}` plus patches 0001..0019, retaining APL 1.1 notices. FS-UAE `{summary["emulator_build"]["source_revision"]}` plus separate emulator patches 0001..0006, retaining GPL/LGPL notices. [Emulator manifest](emulator/emulator-irq-build.json), [IRQ fixtures](irq-storage-media.json), [DMA fixtures](dma-cancel-media.json), [flush fixtures](storage-recovery-media.json).','']
    for label,pair in summary['banks'].items(): lines += [f'- {label} main: `{pair[0]}`.',f'- {label} extension: `{pair[1]}`.']
    lines += [f'- Emulator: `{summary["emulator_build"]["binary_sha256"]}`.','',
        'Build/record with tools/build_aros.sh and tools/record_aros_build.py to artifacts/irq-r19, then link the CDTV extension with tools/link_cdtv_variant.sh and AROS_CDTV_OUTPUT_DIR pointing to artifacts/irq-r19/cdtv. Build the separate engine with tools/build_fs_uae.sh; prepare fresh IRQ media with tools/prepare_irq_media.py. Use fresh evidence directories for reruns and update validator paths to match.','',
        '```powershell',
        'wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_irq_matrix.py --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/irq-r19-tests-final',
        'wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_classic_matrix.py --artifacts /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/irq-r19 --emulator /home/jsopanen/.cache/amigarom/fs-uae-irq-source/fs-uae --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/irq-r19-classic-final',
        'wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_dma_matrix.py --artifacts /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/irq-r19 --emulator /home/jsopanen/.cache/amigarom/fs-uae-irq-source/fs-uae --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/irq-r19-dma-final --jobs 1',
        'wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_storage_recovery.py --artifacts /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/irq-r19 --emulator /home/jsopanen/.cache/amigarom/fs-uae-irq-source/fs-uae --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/irq-r19-flush-final --jobs 1',
        'wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_native_ncr.py --artifacts /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/irq-r19 --emulator /home/jsopanen/.cache/amigarom/fs-uae-irq-source/fs-uae --prefix irq-r19-ncr --jobs 2',
        'wsl -d Ubuntu -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/write_irq_report.py',
        '```','',
        'The first native boot/IRQ pilots and artifacts/irq-r19-first remain diagnostic only. All accepted rows use the final hashes above. Earlier r16/r17/r18 ROMs, emulator binaries and reports remain intact.','',
        '## Remaining limits','']
    lines += ['- '+limit for limit in summary['limits']]
    lines += ['', '## Primary references','',
        '- [Amiga AddIntServer autodoc](https://www.amigadev.elowar.com/read/ADCD_2.1/Includes_and_Autodocs_2._guide/node0326.html): shared interrupt-server chains.',
        '- [NCR53C710 manufacturer manual](https://ftpmirror.your.org/pub/misc/bitsavers/components/ncr/scsi/NCR_53C710_53C710-1_SCSI_IO_Processor_Data_Manual_Jun92.pdf): SIEN/DIEN, ISTAT and destructive status acknowledgement.',
        '- The pinned emulator motherboard mappings and register behavior were inspected locally; they remain a model, not proof of physical hardware timing.','']
    (analysis/'STORAGE-INTERRUPTS.md').write_text('\n'.join(lines),encoding='utf-8')
    print('Validated r19: 40 positive runs / 1309 guest checks; 6 expected-negative controls.')
    return summary

if __name__=='__main__': write_irq_report()
