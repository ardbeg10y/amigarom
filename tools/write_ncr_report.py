"""Validate native A4000T NCR boot/I/O and the r16 classic regression matrix."""
from pathlib import Path
import hashlib
import json
import zlib
from analyze_audio import analyze as analyze_audio
from rom_catalog import analyze
from run_classic_matrix import ROOT, CACHE, cases
from emulator_smoke import PROFILES

def read(path): return json.loads(path.read_text(encoding='utf-8'))
def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()

def write_ncr_report():
    analysis=ROOT/'analysis'
    artifacts=ROOT/'artifacts/ncr-r16'
    matrix=analysis/'emulator/ncr-r16-classic'
    manifest=read(artifacts/'build-manifest.json')
    engine=read(analysis/'emulator/emulator-multi-lun-build.json')
    for patch in manifest['local_patches']+engine['patches']:
        assert sha(ROOT/patch['path'])==patch['sha256']
    assert sha(Path(engine['binary']))==engine['binary_sha256']
    assert manifest['local_patches'][-1]['path']=='patches/0016-ncr-on-demand-unit-state.patch'
    assert manifest['native_a4000t_scsi']['license']=='APL 1.1'
    component_map=artifacts/manifest['cd_filesystem']['link_map']
    assert sha(component_map)==manifest['cd_filesystem']['link_map_sha256']
    text=component_map.read_text()
    assert 'scsi_a4000t_device.ko' in text and 'cdfs_handler.ko' in text and 'cdrom_handler.ko' not in text
    hashes={}
    for cdtv in (False,True):
        directory=artifacts/'cdtv' if cdtv else artifacts
        prefix='aros-cdtv' if cdtv else 'aros-amiga-m68k'
        banks=[dict(artifact=f'{prefix}-{name}.bin',**analyze((directory/f'{prefix}-{name}.bin').read_bytes())) for name in ('rom','ext')]
        for bank in banks:
            assert bank['size']==524288 and bank['checksum_valid'] and bank['footer']['standard_tail'] and bank['footer']['size_matches']
        residents={r['name'] for bank in banks for r in bank['residents']}
        assert 'scsi_a4000t.device' in residents and 'cdfs-handler' in residents and 'cdrom-handler' not in residents
        hashes[cdtv]=[bank['sha256'] for bank in banks]
        if not cdtv: assert hashes[False]==[b['sha256'] for b in manifest['banks']]
        else:
            variant={k:manifest[k] for k in ('source_repository','source_revision','local_patches','licensing_limit')}
            variant.update(banks=banks,link_addresses={'main':'0xf80000','extension':'0xf00000'},recipe='tools/link_cdtv_variant.sh',
                           cd_filesystem=dict(manifest['cd_filesystem'],notice='../CDFS-NOTICE.txt',link_map='../'+manifest['cd_filesystem']['link_map']),
                           native_a4000t_scsi=dict(manifest['native_a4000t_scsi'],notice='../NCR-NOTICE.txt'))
            (directory/'build-manifest.json').write_text(json.dumps(variant,indent=2))
    plan=read(matrix/'matrix-plan.json')
    assert len(plan['cases'])==len(cases())==23
    assert plan['emulator_sha256']==engine['binary_sha256']
    definitions=[dict(directory=matrix/c['name'],label=c['name'],checks=c['checks'],profile=c['profile'],transport=c['transport'],category='classic') for c in cases()]
    definitions += [
        dict(directory=analysis/'emulator'/name,label=label,checks=checks,profile=profile,transport=transport,category='native_ncr')
        for name,label,checks,profile,transport in [
            ('ncr-boot-r16','A4000T NCR boot target 0 / MMU',22,'a4000t','ncr-boot'),
            ('ncr-boot-nommu-r16','A4000T NCR boot target 0 / no MMU',22,'a4000t-nommu','ncr-boot'),
            ('ncr-id6-r16','A4000T NCR boot target 6 alone',22,'a4000t','ncr-id6'),
            ('ncr-multi-r16','A4000T four NCR targets / MMU',57,'a4000t','ncr-multi'),
            ('ncr-multi-nommu-r16','A4000T four NCR targets / no MMU',57,'a4000t-nommu','ncr-multi'),
        ]]
    rows=[]
    ncr_media=read(analysis/'ncr-media.json')
    assert sha(ROOT/'tools/guest_ncr_multi.c')==ncr_media['guest_source_sha256']
    for case in definitions:
        path=case['directory']; label=case['label']; transport=case['transport']
        run=read(path/'run.json')
        cdtv=case['profile'].startswith('cdtv')
        assert [run['rom_sha256'],run['ext_sha256']]==hashes[cdtv],label
        assert run['emulator_sha256']==engine['binary_sha256'] and run['exit_code']==0,label
        assert run['explicit_rom_load_verified'] and run['guest_smoke_pass'],label
        assert run['guest_checks_passed']==case['checks'] and run['guest_checks_failed']==0,label
        serial=(path/'guest-serial.log').read_text(errors='replace')
        assert not any(t in serial for t in ('Software Failure!','Bus Error!','controller completion timeout','[CD32] data read failed','[A4000TSCSI] target 0 cmd')),label
        assert not any('[A4000TSCSI]' in line and 'DSTAT' in line for line in serial.splitlines()),label
        if not case['profile'].startswith('a4000t'): assert '[A4000TSCSI]' not in serial,label
        if case['profile']!='a3000': assert '[A3000SCSI]' not in serial,label
        log=(path/'emulator-stdout.log').read_text(errors='replace')
        for filename in ('input-main.bin','input-extension.bin'):
            data=(path/filename).read_bytes()
            assert hashlib.sha256(data).hexdigest() in hashes[cdtv]
            assert str(path/filename) in log and f'{zlib.crc32(data):08x}' in log.lower()
        for observation in run['observations']:
            assert sha(path/observation['screenshot'])==observation['sha256']
        if transport=='directory':
            guest=(path/'disk/smoke-results.txt').read_text(); assert run['startup_sequence_executions']==2
        elif transport=='floppy': guest=(path/'floppy-extracted/smoke-results.txt').read_text()
        elif transport in ('ide','scsi','lun7','ncr-boot','ncr-id6'): guest=(path/'partition-extracted/smoke-results.txt').read_text()
        else: guest=serial
        assert 'AMIGAROM_GUEST_TEST_PASS' in guest and not any(line.startswith('FAIL ') for line in guest.splitlines())
        assert sum(line.startswith('PASS ') for line in guest.splitlines())==case['checks']
        for key in ('boot_media','replacement_media'):
            for media in run.get(key,[]): assert sha(Path(media['path']))==media['sha256']
        if transport not in ('directory','floppy'):
            assert run['config']['uae_boot_rom_uae']=='disabled'
            assert 'set option "boot_rom_uae" to "disabled" (result: 1)' in log
        if case['profile'].startswith('a4000t'):
            assert run['config']['uae_chipset_compatible']=='A4000T'
            assert 'set option "chipset_compatible" to "A4000T" (result: 1)' in log
            assert '[A4000TSCSI] NCR53C710 revision 2 at 00dd0040' in serial
        cpu=run['effective_cpu_log'][-1]
        for key,value in PROFILES[case['profile']].items():
            assert run['config'][key]==value,(label,key)
        requested_cpu=run['config']['cpu']
        expected_cpu={'68000':'68000','68EC020':'68020','68030':'68030','68040':'68040','68040-NOMMU':'68040'}[requested_cpu]
        assert 'CPU='+expected_cpu+',' in cpu and cpu in log,label
        assert 'MMU='+(expected_cpu if requested_cpu in ('68030','68040') else '0')+',' in cpu,label
        if transport.startswith('ncr-'):
            debug=(path/'fsuae/Cache/Logs/debug.uae').read_text()
            assert 'scsi_a4000t=true' in debug
            if transport!='ncr-multi':
                assert 'hard_drive_1' not in run['config']
                assert run['hardfile_input_sha256']==sha(CACHE/'native-media-rdb16/native-test.hdf')
            if transport=='ncr-id6':
                assert run['native_controller']=='scsi6_a4000t'
                assert '[A4000TSCSI] target 6 LUN 0 unit 6:' in serial
                assert '[A4000TSCSI] target 0 LUN 0 unit 0:' not in serial
            elif transport=='ncr-boot': assert run['native_controller']=='scsi0_a4000t'
        if transport=='ncr-multi':
            assert serial.count('PASS three-sector cross-target read-back isolation')==4
            for medium in ncr_media['disks']:
                target=medium['target']
                image=path/('native-test.hdf' if not target else f'extra-scsi{target}_a4000t.hdf')
                assert sha(image)==medium['sha256']==sha(Path(medium['image']))
                assert f'[A4000TSCSI] target {target} LUN 0 unit {target}: {medium["sectors"]} sectors' in serial
                assert f'Adding A4000T mainboard SCSI HD unit {target}' in log
            assert sha(path/'partition-extracted/C/GuestNCR')==ncr_media['guest_hunk_sha256']
        if transport=='multi-lun':
            for medium in read(analysis/'lun-media.json'):
                target,lun=medium['target'],medium['lun']
                image=path/('native-test.hdf' if not lun else f'extra-scsi{target}@{lun}.hdf')
                assert sha(image)==medium['sha256']
        if transport=='audio':
            pcm=analyze_audio(path)
            assert pcm['capture_sha256']==run['audio_capture_sha256']
            assert pcm['disc_A_stereo_verified'] and pcm['disc_B_stereo_verified'] and pcm['pause_silence_verified']
            run['audio_verified']={k:v for k,v in pcm.items() if k!='windows'}
        rows.append(dict(label=label,directory=str(path.relative_to(ROOT/'analysis')),category=case['category'],transport=transport,**run))
    before=read(analysis/'emulator/ncr-a600-long-r15/run.json')
    control=read(analysis/'emulator/ncr-a600-control-r13/run.json')
    repaired=read(analysis/'emulator/ncr-a600-r16/run.json')
    assert not before['guest_smoke_pass'] and before['guest_checks_passed']==0 and before['duration_seconds']>=100
    assert control['guest_smoke_pass'] and control['guest_checks_passed']==22
    assert repaired['guest_smoke_pass'] and repaired['guest_checks_passed']==22
    assert [repaired['rom_sha256'],repaired['ext_sha256']]==hashes[False]
    for run,version in ((before,'ncr-r15'),(control,'classic-r13')):
        recorded=read(ROOT/'artifacts'/version/'build-manifest.json')
        assert [run['rom_sha256'],run['ext_sha256']]==[b['sha256'] for b in recorded['banks']]
        assert run['explicit_rom_load_verified'] and run['emulator_sha256']==engine['binary_sha256']
    sizes=[]
    for version in ('ncr-r15','ncr-r16'):
        recorded=read(ROOT/'artifacts'/version/'build-manifest.json')
        sizes.append(next(r['autoinit']['base_size'] for b in recorded['banks'] for r in b['residents'] if r['name']=='scsi_a4000t.device'))
    assert sizes==[462,88]
    limits=[
        'Emulator tests only. Physical A4000T hardware, electrical timing, real drive negotiation/error recovery, socket/flash delivery and power-loss durability remain untested.',
        'NCR support is narrow asynchronous SCSI at targets 0-6, LUN 0, with one outstanding command and a chip-RAM bounce buffer. Nonzero NCR LUNs, disconnect/reselection, tagged queues and synchronous negotiation are not supported.',
        'The driver exposes 512-byte sectors and 32-bit byte offsets. Tested disks are 16-40 MiB. Large disks, other sector sizes, removable media and generic SCSI passthrough are outside this matrix.',
        'Completion is bounded polling. AbortIO cancellation is not implemented and CMD_UPDATE does not issue a drive cache synchronization command. Comprehensive timeout/phase-error recovery remains unvalidated.',
        'Controller detection combines AGA identification, read-only NCR FIFO/revision checks and reversible SCRATCH read-back. A4091, accelerator NCR controllers and physical NCR revisions other than the emulated revision 2 are untested.',
        'The earlier classic-model delivery limits still apply: A1000 uses expanded direct-ROM loading; these are two-bank 1 MiB packages; arbitrary AmigaOS applications/games and 68060 accelerators are not validated.',
    ]
    summary=dict(date='2026-11-17',current_build='artifacts/ncr-r16',validated_runs=len(rows),guest_checks_total=sum(r['guest_checks_passed'] for r in rows),
                 native_ncr_runs=5,native_ncr_checks=sum(r['guest_checks_passed'] for r in rows if r['category']=='native_ncr'),
                 classic_regression_runs=23,all_final_runs_passed=True,banks={'general':hashes[False],'cdtv':hashes[True]},
                 source_revision=manifest['source_revision'],emulator_build=engine,cases=rows,limits=limits)
    summary['regressions_fixed']=[{'issue':'Stock A600 IDE startup regression after adding the NCR resident',
        'r13_control':'analysis/emulator/ncr-a600-control-r13/run.json','r15_failure':'analysis/emulator/ncr-a600-long-r15/run.json',
        'r16_recheck':'analysis/emulator/ncr-a600-r16/run.json','resident_base_bytes_before':462,'resident_base_bytes_after':88,
        'fix':'Allocate per-target state after positive controller detection; patch 0016',
        'diagnostic_limit':'The exact failing allocation was not traced; the controlled before/after boot tests establish the regression and its resolution.'}]
    summary['additional_stock_a600_recheck']={'directory':'analysis/emulator/ncr-a600-r16','guest_checks_passed':22,'excluded_from_matrix_total':True}
    (analysis/'emulator/a4000t-native-scsi.json').write_text(json.dumps(summary,indent=2))
    compatibility_path=analysis/'emulator/compatibility.json'
    index=read(compatibility_path)
    index['a4000t_native_scsi']=summary
    if 'storage_recovery' not in index:
        index['current_build']=summary['current_build'];index['latest_validation']='a4000t_native_scsi'
    compatibility_path.write_text(json.dumps(index,indent=2))
    lines=['# Native A4000T NCR SCSI compatibility','',
        '**Historical r16 milestone.** See the [current r19 interrupt-completion report](STORAGE-INTERRUPTS.md) for native SCSI regressions and current banks. The [r17 report](STORAGE-RECOVERY.md) preserves the first flush/recovery milestone. The limitations below describe r16.','',
        f'Validated 17 November 2026: **{len(rows)}/{len(rows)} final runs pass, {summary["guest_checks_total"]} guest checks**. Five native A4000T SCSI runs pass {summary["native_ncr_checks"]} checks; the rebuilt r16 ROM also passes the complete 23-run classic regression matrix ({summary["guest_checks_total"]-summary["native_ncr_checks"]} checks), including CD32/CDTV PCM and pause measurements.','',
        'The new APL 1.1 scsi_a4000t.device drives the onboard NCR53C710 through native register I/O and SCRIPTS DMA. The emulator binary is unchanged; no NCR backend patch, UAE guest trap, directory-drive boot or replacement Kickstart is used for these native tests.','',
        'The A4000T profiles use a 68040, 2 MiB Chip RAM and 16 MiB total Fast RAM (8 MiB onboard RAMSEY plus 8 MiB Zorro-II); MMU and non-MMU runs are explicit.','',
        '| Native NCR case | Result | Evidence |','|---|---|---|']
    lines += [f'| {r["label"]} | {r["guest_checks_passed"]}/{r["guest_checks_passed"]} | [run]({r["directory"]}/run.json) |' for r in rows if r['category']=='native_ncr']
    lines += ['', '## Controller and boot implementation','',
        'The driver uses the A4000T register window at DD0040 with big-endian CPU byte lanes. Register offsets are translated with XOR 3. DSP is written bytewise from least significant to most significant byte so that automatic script execution starts only after the full address is present. SCRIPTS, command bytes, IDENTIFY/status/message bytes and an aligned sector bounce buffer are allocated in chip RAM; caches are synchronized around DMA.','',
        'A script performs SELECT with ATN, IDENTIFY for LUN 0 with disconnect privilege disabled, command transfer, optional data transfer, STATUS, COMMAND COMPLETE, ACK release, disconnect and a completion interrupt consumed by polling. A direct STATUS transition bypasses the data phase for CHECK CONDITION. Selection timeouts identify absent targets without aliasing a present disk. READ CAPACITY validates 512-byte media and registers per-target RDB boot nodes using target numbers as device units.','',
        'The initial r14 boot attempt found no controller and executed no guest tests because it used the enclosing DD0000 region as the register base. The pinned emulator mapping showed the actual NCR window at DD0040. Patch 0015 corrects the board window; the failed attempt is preserved in emulator/ncr-boot-first and excluded from passing totals. Patch 0014 adds the original driver and ROM link dependency. No proprietary ROM implementation was copied.','',
        'The r15 classic sweep then exposed a stock A600 IDE startup regression: the older r13 ROM passed, while r15 still produced no guest result after 100 seconds. The NCR driver previously embedded all seven target structures in every device base, including machines without that controller. Patch 0016 allocates this state only after positive detection, reducing the always-present base from 462 to 88 bytes. Stock A600 passed again on r16, and the full final matrix repeats that pass. The exact failing allocation was not traced, so this report records the controlled before/after result rather than claiming a measured allocator failure. Expanded A600 was unaffected.','',
        '## Reads, writes and multiple targets','',
        'Native RDB boot is verified with the 68040 MMU enabled and disabled. Each boot runs 22 core Exec/DOS/timer checks and persists DOS create/write/reopen/read/seek/delete results through the NCR driver. A separate run boots exclusively from target 6, with target 0 and IDE disks absent.','',
        '| Target / LUN | Capacity | Marker |','|---|---|---|',
        '| 0 / 0 | 16 MiB | AMIGAROM_NCR_0 |','| 2 / 0 | 24 MiB | AMIGAROM_NCR_2 |',
        '| 5 / 0 | 32 MiB | AMIGAROM_NCR_5 |','| 6 / 0 | 40 MiB | AMIGAROM_NCR_6 |','',
        'The 57-check workload opens all four targets, compares capacities and markers, saves three reserved sectors, writes different three-sector patterns to every target before reading any back, compares all four reads and restores the original sectors. Host validation requires the complete output images to match their original SHA-256, proving restoration and guarding against target aliasing. It also tests unaligned lengths/offsets, end-of-device overruns, reading the final sector, zero-length reads, missing target 4, initiator ID 7 and unsupported LUN/unit rejection. The whole workload is repeated with and without the MMU.','',
        '## Classic regressions on the same r16 banks','',
        '| Case | Checks | Evidence |','|---|---|---|']
    lines += [f'| {r["label"]} | {r["guest_checks_passed"]}/{r["guest_checks_passed"]} | [run]({r["directory"]}/run.json) |' for r in rows if r['category']=='classic']
    lines += ['', 'The regression sweep retains A500/A500+/A600 stock and expanded profiles, expanded direct-ROM A1000, A1200, A2000, A3000, A4000 with/without MMU, A4000T IDE, CD32 and stock/expanded CDTV. It repeats native floppy/IDE/SCSI/CD boot, the A500 guest reboot, CDFS seeks/directories/lock conversion, audio/disc replacement, WD nonzero-LUN isolation and LUN-7-only boot. The controller detector must produce no NCR-driver messages on other model profiles. Earlier r13 results remain in CLASSIC-MATRIX.md with their original hashes.','',
        '## Build identity and reproduction','',
        'The r16 banks and manifests remain in artifacts/ncr-r16/ and artifacts/ncr-r16/cdtv/. Main banks use F80000; general extension uses E00000 and the separate CDTV extension F00000. CDFS and the new NCR driver retain APL 1.1 notices. The package is still two 512 KiB banks.','']
    for label,pair in [('General',hashes[False]),('CDTV',hashes[True])]: lines.append(f'- {label} main: `{pair[0]}`; extension: `{pair[1]}`.')
    lines += [f'- FS-UAE binary: `{engine["binary_sha256"]}`.','',
        f'AROS base revision `{manifest["source_revision"]}` plus patches 0001..0016. See the [ROM manifest](../artifacts/ncr-r16/build-manifest.json), [new driver patch](../patches/0014-a4000t-native-ncr.patch), [board-window correction](../patches/0015-a4000t-ncr-register-window.patch), [on-demand target-state allocation](../patches/0016-ncr-on-demand-unit-state.patch), [media identity](ncr-media.json) and [machine-readable results](emulator/a4000t-native-scsi.json).','',
        'Use tools/build_aros.sh with the pinned source/build paths, then tools/record_aros_build.py and tools/link_cdtv_variant.sh with AROS_CDTV_OUTPUT_DIR pointing at artifacts/ncr-r16/cdtv. Prepare fresh multi-target media with tools/prepare_ncr_media.py. The native emulator controller syntax is scsi0_a4000t through scsi6_a4000t. All accepted run.json files record the complete configuration and exact frozen ROM/media identities.','',
        'The multi-target checks exercise block I/O to every target; persisted DOS file I/O is verified on the target-0 and target-6 boot disks. Simultaneous DOS volume naming/mounting across all four target fixtures is not separately validated.','',
        '```powershell',
        'wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_classic_matrix.py --artifacts /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/ncr-r16 --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/ncr-classic-fresh',
        'wsl -d Ubuntu -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/write_ncr_report.py',
        '```','',
        '## Remaining limits','']
    lines += ['- '+limit for limit in limits]
    lines += ['', '## Primary implementation references','',
        '- [NCR 53C710 data manual (June 1992, manufacturer document)](https://bitsavers.org/components/ncr_symbios/scsi/NCR_53C710_53C710-1_SCSI_IO_Processor_Data_Manual_Jun92.pdf): register byte order and SCRIPTS instruction encoding.',
        '- [Pinned emulator motherboard mapping](https://github.com/FrodeSolheim/fs-uae/blob/4ae7ddaec50b567ed80d71ffbff067cb58e945a3/src/gayle.cpp): A4000T NCR window and byte lanes.',
        '- [Pinned NCR controller integration](https://github.com/FrodeSolheim/fs-uae/blob/4ae7ddaec50b567ed80d71ffbff067cb58e945a3/src/ncr_scsi.cpp) and [SCRIPTS engine](https://github.com/FrodeSolheim/fs-uae/blob/4ae7ddaec50b567ed80d71ffbff067cb58e945a3/src/qemuvga/lsi53c710.cpp): emulator behavior inspected during bring-up.','']
    (analysis/'A4000T-NATIVE-SCSI.md').write_text('\n'.join(lines),encoding='utf-8')
    print(f'Validated {len(rows)} runs, {summary["guest_checks_total"]} guest checks; native NCR: 5 runs, {summary["native_ncr_checks"]} checks.')
    return summary

if __name__=='__main__': write_ncr_report()
