"""Validate and publish the complete classic matrix on the open-CDFS banks."""
from pathlib import Path
import argparse
import hashlib
import json
import zlib
from analyze_audio import analyze as analyze_audio
from rom_catalog import analyze
from run_classic_matrix import cases, CACHE, ROOT
from emulator_smoke import PROFILES

def read(path): return json.loads(path.read_text(encoding='utf-8'))
def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()

def write_classic_report(directory=None):
    directory=Path(directory or ROOT/'analysis/emulator/classic-r13-20261117').resolve()
    plan=read(directory/'matrix-plan.json')
    artifacts=Path(plan['artifacts'])
    manifest=read(artifacts/'build-manifest.json')
    engine=read(ROOT/'analysis/emulator/emulator-multi-lun-build.json')
    assert plan['emulator_sha256']==engine['binary_sha256']==sha(Path(plan['emulator']))
    for patch in manifest['local_patches']+engine['patches']:
        assert sha(ROOT/patch['path'])==patch['sha256'],patch['path']
    assert any(p['path']=='patches/0013-a3000-model-detection.patch' for p in manifest['local_patches'])
    fs=manifest['cd_filesystem']
    assert fs['license']=='APL 1.1'
    assert sha(artifacts/fs['link_map'])==fs['link_map_sha256']
    component_map=(artifacts/fs['link_map']).read_text()
    assert 'cdfs_handler.ko' in component_map and 'cdrom_handler.ko' not in component_map
    expected=cases()
    assert len(plan['cases'])==len(expected)
    for actual,wanted in zip(plan['cases'],expected):
        assert {k:actual[k] for k in wanted}==wanted
    bank_hashes={}
    for cdtv in (False,True):
        prefix=artifacts/'cdtv/aros-cdtv' if cdtv else artifacts/'aros-amiga-m68k'
        banks=[analyze(Path(str(prefix)+'-'+b+'.bin').read_bytes()) for b in ('rom','ext')]
        for bank in banks:
            assert bank['size']==524288 and bank['checksum_valid']
            assert bank['footer']['size_matches'] and bank['footer']['standard_tail']
        residents={r['name'] for bank in banks for r in bank['residents']}
        assert 'cdfs-handler' in residents and 'cdrom-handler' not in residents
        bank_hashes[cdtv]=[b['sha256'] for b in banks]
        if cdtv:
            variant={k:manifest[k] for k in ('source_repository','source_revision','local_patches','licensing_limit')}
            variant.update(banks=[dict(artifact=f'aros-cdtv-{name}.bin',**bank) for name,bank in zip(('rom','ext'),banks)],
                           link_addresses={'main':'0xf80000','extension':'0xf00000'},recipe='tools/link_cdtv_variant.sh',
                           cd_filesystem=dict(manifest['cd_filesystem'],notice='../CDFS-NOTICE.txt',link_map='../'+manifest['cd_filesystem']['link_map']))
            (artifacts/'cdtv/build-manifest.json').write_text(json.dumps(variant,indent=2))
    assert bank_hashes[False]==[b['sha256'] for b in manifest['banks']]
    rows=[]
    for case in expected:
        name=case['name']
        path=directory/name
        run=read(path/'run.json')
        cdtv=case['profile'].startswith('cdtv')
        assert [run['rom_sha256'],run['ext_sha256']]==bank_hashes[cdtv],name
        assert sha(path/'input-main.bin')==bank_hashes[cdtv][0],name
        assert sha(path/'input-extension.bin')==bank_hashes[cdtv][1],name
        assert run['emulator_sha256']==engine['binary_sha256'],name
        assert run['explicit_rom_load_verified'] and run['exit_code']==0,name
        assert run['guest_smoke_pass'] and run['guest_checks_failed']==0 and run['guest_checks_passed']==case['checks'],name
        serial=(path/'guest-serial.log').read_text(errors='replace')
        assert not any(s in serial for s in ('Software Failure!','Bus Error!','controller completion timeout','[CD32] data read failed')),name
        if not case['profile']=='a3000':
            assert '[A3000SCSI]' not in serial,name+': wrong-model SCSI probe'
        log=(path/'emulator-stdout.log').read_text(errors='replace')
        for bank_name,config_key in (('input-main.bin','kickstart_file'),('input-extension.bin','kickstart_ext_file')):
            assert str(path/bank_name)==run['config'][config_key]
            assert str(path/bank_name) in log
            assert f'{zlib.crc32((path/bank_name).read_bytes()):08x}' in log.lower(),name
        for observation in run['observations']:
            assert sha(path/observation['screenshot'])==observation['sha256']
        assert run['effective_cpu_log'],name
        assert all(line in log for line in run['effective_cpu_log']),name
        config=run['config']
        debug_path=path/'fsuae/Cache/Logs/debug.uae'
        prefs=dict(line.split('=',1) for line in debug_path.read_text().splitlines() if '=' in line)
        fast_keys=('fastmem_size','fastmem2_size','mem25bit_size','a3000mem_size','mbresmem_size','z3mem_size','z3mem2_size')
        fast_banks={key:int(prefs.get(key,0))*1024 for key in fast_keys}
        effective_memory={'chip_kib':int(prefs['chipmem_size'])*512,
                          'slow_kib':int(prefs['bogomem_size'])*256,
                          'fast_total_kib':sum(fast_banks.values()),'fast_banks_kib':fast_banks,
                          'debug_config_sha256':sha(debug_path)}
        assert effective_memory['chip_kib']==config['chip_memory']
        assert effective_memory['slow_kib']==config['slow_memory']
        assert fast_banks['fastmem_size']==config['fast_memory']
        run['effective_memory']=effective_memory
        for key,value in PROFILES[case['profile']].items():
            assert config[key]==value,(name,key)
        expected_cpu={'68000':'68000','68EC020':'68020','68030':'68030','68040':'68040','68040-NOMMU':'68040'}[config['cpu']]
        assert any('CPU='+expected_cpu+',' in line for line in run['effective_cpu_log']),name
        expected_mmu=expected_cpu if config['cpu'] in ('68030','68040') else '0'
        assert any('MMU='+expected_mmu+',' in line for line in run['effective_cpu_log']),name
        if case['profile'] in ('a2000','a4000t'):
            assert f'set option "chipset_compatible" to "{config["uae_chipset_compatible"]}" (result: 1)' in log
        if 'mmu' in case['profile'] or case['profile'] in ('a3000','a4000t'):
            assert any('MMU=680' in line for line in run['effective_cpu_log']),name
        if case['profile'] in ('a500-stock','a500plus-stock','a600-stock','cd32','cdtv-stock'):
            assert config['fast_memory']==0,name
            assert effective_memory['fast_total_kib']==0,name
        transport=case['transport']
        if transport=='directory':
            guest=(path/'disk/smoke-results.txt').read_text()
            assert run['startup_sequence_executions']==2
            assert (path/'disk/reboot-once.flag').is_file()
        elif transport=='floppy':
            guest=(path/'floppy-extracted/smoke-results.txt').read_text()
            assert run['floppy_input_sha256']==sha(ROOT/'artifacts/a500-test.adf')
            assert 'hard_drive_0' not in config and 'cdrom_drive_0' not in config
        elif transport in ('ide','scsi','lun7'):
            guest=(path/'partition-extracted/smoke-results.txt').read_text()
            assert run['hardfile_input_sha256']==sha(CACHE/'native-media-rdb16/native-test.hdf')
            assert config['hard_drive_0_controller']=={'ide':'ide0','scsi':'scsi0','lun7':'scsi6@7'}[transport]
        else: guest=serial
        assert guest.count('\nFAIL ')==0 and 'AMIGAROM_GUEST_TEST_PASS' in guest,name
        assert sum(line.startswith('PASS ') for line in guest.splitlines())==case['checks'],name
        if transport not in ('directory','floppy'):
            assert config['uae_boot_rom_uae']=='disabled'
            assert 'set option "boot_rom_uae" to "disabled" (result: 1)' in log
        for key in ('boot_media','replacement_media'):
            for medium in run.get(key,[]): assert sha(Path(medium['path']))==medium['sha256']
        if transport=='audio':
            assert 'PASS replacement disc B DOS filesystem identifier' in serial
            assert any('insert ""' in e for e in run['disc_change_events'])
            assert any('disc-B.cue' in e for e in run['disc_change_events'])
            pcm=analyze_audio(path)
            assert pcm['capture_sha256']==run['audio_capture_sha256']
            assert pcm['disc_A_stereo_verified'] and pcm['disc_B_stereo_verified'] and pcm['pause_silence_verified'],name
            run['audio_verified']={k:v for k,v in pcm.items() if k!='windows'}
        if transport=='multi-lun':
            for medium in read(ROOT/'analysis/lun-media.json'):
                target,lun=medium['target'],medium['lun']
                assert f'[A3000SCSI] target {target} LUN {lun} unit {target+10*lun}: {medium["sectors"]} sectors' in serial
                assert f'WD_LUN_BACKEND target={target} lun={lun} ' in log
                image=path/('native-test.hdf' if not lun else f'extra-scsi{target}@{lun}.hdf')
                assert sha(image)==medium['sha256']==sha(Path(medium['image']))
            assert serial.count('PASS cross-LUN read-back isolation')==4
        if transport=='lun7':
            assert '[A3000SCSI] target 6 LUN 7 unit 76:' in serial
            assert 'hard_drive_1' not in config
        rows.append(dict(case=case,**run))
    total=sum(r['guest_checks_passed'] for r in rows)
    initial=ROOT/'analysis/emulator/classic-r12-20261117'
    old_banks=[b['sha256'] for b in read(ROOT/'artifacts/open-cdfs/build-manifest.json')['banks']]
    regressions=[]
    for name in ('a4000','a4000-mmu','a4000t'):
        before=read(initial/name/'run.json')
        before_log=initial/name/'guest-serial.log'
        after_log=directory/name/'guest-serial.log'
        assert [before['rom_sha256'],before['ext_sha256']]==old_banks
        assert before['emulator_sha256']==engine['binary_sha256']
        assert 'controller completion timeout' in before_log.read_text()
        assert '[A3000SCSI]' not in after_log.read_text()
        regressions.append({'profile':name,'before':str(before_log.relative_to(ROOT)),'before_sha256':sha(before_log),
                            'after':str(after_log.relative_to(ROOT)),'after_sha256':sha(after_log),'fixed':True})
    boot_rows=[r for r in rows if r['case']['transport'] not in ('audio','cdfs','multi-lun','lun7')]
    limits=[
        'Emulator validation only. Physical hardware, electrical timing, socket layouts and flash delivery remain untested. Packages contain two 512 KiB banks rather than a stock 512 KiB socket image.',
        'A1000 is tested with 8 MiB Fast RAM and direct ROM loading. Its original bootstrap/WCS loading and unexpanded 512 KiB configuration are not validated.',
        'A2000/A4000T use verified chipset_compatible overrides on FS-UAE base presets. A2000 boots native floppy; A4000T uses IDE. Separate A2000 controllers and native A4000T SCSI are untested.',
        'The guest workloads test boot, core Exec/DOS/timer calls, persisted filesystem I/O and the stated CD/SCSI features. They do not establish arbitrary AmigaOS application, game, accelerator or 68060 compatibility.',
        'The nonzero-LUN backend is an experimental separate FS-UAE patch; stock FS-UAE rejects nonzero hardfile LUNs. Positive coverage remains target 0/LUN 1, target 2/LUN 3 and target 6/LUN 7. Other controllers and save states are not validated.',
        'CD filesystem coverage is ISO9660 and tested Rock Ridge names; Joliet/HFS/multi-session, malformed discs, audio analogue output, CD+G, MPEG and NVRAM remain untested.',
    ]
    summary={'date':'2026-11-17','current_build':str(artifacts.relative_to(ROOT)),
             'matrix_directory':str(directory.relative_to(ROOT)),
             'boot_configurations':len(boot_rows),'validated_runs':len(rows),'guest_checks_total':total,
             'all_final_runs_passed':True,'rom_regressions_detected':True,
             'rom_changes_required':True,'regressions_fixed':['A3000 SCSI false detection on A4000/A4000T AGA profiles'],
             'regression_evidence':regressions,
             'source_revision':manifest['source_revision'],
             'banks':{'general':bank_hashes[False],'cdtv':bank_hashes[True]},
             'emulator_build':engine,'cases':rows,'limits':limits}
    (directory/'compatibility.json').write_text(json.dumps(summary,indent=2))
    compatibility_path=ROOT/'analysis/emulator/compatibility.json'
    compatibility=read(compatibility_path)
    compatibility['full_classic_matrix']=summary
    if 'a4000t_native_scsi' not in compatibility:
        compatibility['latest_validation']='full_classic_matrix'
        compatibility['current_build']=summary['current_build']
    compatibility_path.write_text(json.dumps(compatibility,indent=2))
    relative=str(directory.relative_to(ROOT/'analysis')).replace('\\','/')
    lines=['# Full classic Amiga matrix — open CDFS ROM','',
        f'Validated on 17 November 2026: **{len(rows)}/{len(rows)} final runs pass, {total}/{total} guest checks**, covering {len(boot_rows)} boot configurations plus six focused CD/SCSI runs. The initial r12 sweep found A3000 SCSI false detection on A4000/A4000T. Patch 0013 fixes it; every accepted run uses the rebuilt r13 banks.','',
        'The matrix includes A500, A500+, A600, A1000, A1200, A2000, A3000, A4000, A4000T, CD32 and CDTV. Stock and expanded memory, 68000/68020/68030/68040, MMU and non-MMU profiles are distinguished below. Native boot media are used throughout except the explicitly labeled A500 guest-reboot directory-drive check.','',
        '| Model / configuration | Effective Chip / slow / total Fast KiB | Boot path | Effective CPU | Checks | Evidence |',
        '|---|---|---|---|---|---|']
    if (ROOT/'analysis/A4000T-NATIVE-SCSI.md').exists():
        lines[2:2]=['The later [native A4000T SCSI report](A4000T-NATIVE-SCSI.md) validates r16 banks, adds NCR boot/read/write/multi-target support, and repeats this classic matrix. The r13 results below retain their original hashes.','']
    for r in rows:
        c=r['config']; case=r['case']; name=case['name']
        cpu=r['effective_cpu_log'][-1].replace('CPU=','').split(' JIT=')[0].rstrip(',')
        path={'floppy':'Native floppy / OFS','directory':'Host directory + guest ColdReboot','ide':'Native Gayle/IDE / RDB','scsi':'Native A3000 SCSI / RDB','cd':'Native CD / ISO payload','cdfs':'Native CD / CDFS regression','audio':'Native mixed-mode CD / audio + swap','multi-lun':'Native SCSI / four logical units','lun7':'Native SCSI target 6 / LUN 7'}[case['transport']]
        memory=r['effective_memory']
        lines.append(f'| {name} | {memory["chip_kib"]} / {memory["slow_kib"]} / {memory["fast_total_kib"]} | {path} | {cpu} | {r["guest_checks_passed"]}/{r["guest_checks_passed"]} | [run]({relative}/{name}/run.json) |')
    lines += ['', '## Regression results','',
        'Memory values above are decoded from each emulator debug configuration, including preset defaults. A3000 and A4000-family profiles have 8 MiB Zorro-II Fast RAM plus 8 MiB onboard RAMSEY RAM, totaling 16 MiB Fast; the requested fast_memory=8192 setting alone does not describe that total. Stock A500/A500+/A600/CD profiles are verified to have no Fast RAM. Per-bank values and the debug-config hash are in the machine-readable report.','',
        'The 22-check core workload exercises cleared memory allocation/read-write, DOS/Utility/Graphics/Intuition/Layers loading, message-port signaling/queues, timer.device, and DOS create/write/reopen/read/seek/delete with persisted-data checks. Native floppy and RDB result files are extracted after emulator exit and compared with the recorded counts. The optical version adds a 64 KiB patterned payload comparison, giving 23 checks on each CD boot profile.','',
        'The A500 ColdReboot case completes two startup sequences, retains the reboot-once marker, and leaves a complete second 22-check result. Its two passes are counted once in the matrix total. A500 stock uses 512 KiB Chip and 512 KiB slow RAM; A500+ and A600 have additional 1 MiB Chip/no-Fast runs. The A1000 profile has 512 KiB Chip plus 8 MiB Fast and uses direct ROM loading.','',
        'A3000 boots through its native WD SCSI controller with the 68030 MMU active. A4000 IDE is checked with and without the 68040 MMU. A4000T has a verified native chipset override and IDE boot; this does not establish its onboard SCSI compatibility. A600/A1200 use native Gayle ATA. A2000 boots through native trackdisk with its chipset override verified in the emulator log.','',
        'The focused CDFS regressions pass 29 checks each on stock CD32 and 68000 CDTV: sector crossings, odd offsets, bounded seeks/EOF, empty files, long mixed-case Rock Ridge paths, directory enumeration/locks, read-only failures and OpenFromLock. This retests the earlier 68000 alignment and lock-conversion fixes.','',
        'Both audio/disc-change runs pass 23 checks and measured PCM validation: 440/880 Hz left/right on disc A, 660/1320 Hz on B, and pause silence. Actual eject/insert events, empty-drive NoDisk, change generations, raw volume identity, DOS content replacement, AbortIO and natural completion are retained.','',
        'The multi-LUN workload verifies distinct 16/24/32/40 MiB images at 0:0, 0:1, 2:3 and 6:7, then writes all four before reading any back. Every output image must match its original SHA-256 after scratch restoration. Missing and out-of-range units are rejected. A separate target-6/LUN-7-only disk boots and persists all 22 DOS checks without a target-0 disk.','',
        'The first full r12 sweep passed the guest workload on every model, but the serial audit found controller completion timeouts on A4000, A4000 MMU and A4000T. The A3000 driver identified its motherboard solely by Fast RAM in 07000000..07FFFFFF, a range also populated by these emulator profiles. It then reset a nonexistent WD33C93/SuperDMAC. A4000T instead maps an NCR controller in the same DD0000 window.','',
        'Patch 0013 first checks the read-only VPOSR AGA identification bit, using the same test as upstream graphics.library. AGA models are excluded before any WD/SuperDMAC access. This preserves A3000 detection independently of CPU upgrades. The final matrix requires no A3000-SCSI messages on other model profiles and still verifies native A3000 boot, multi-LUN I/O and LUN-7-only boot. The initial diagnostic sweep remains in emulator/classic-r12-20261117 and is excluded from the passing final total.','',
        'No guest faults, controller completion timeouts or CD32 data-read failures occur in the accepted r13 runs. The emulator binary and guest fixtures are unchanged. Harness changes add explicit stock A500+/A600 profiles, reject controller faults even when DOS checks pass, and supply a repeatable bounded-concurrency matrix runner.','',
        '## Identity and reproduction','',
        'Current ROM package: `artifacts/classic-r13/`; CDTV uses its separately F00000-linked extension in `artifacts/classic-r13/cdtv/`. General extension address is E00000; both main banks use F80000. The component resident scans still contain cdfs-handler and exclude cdrom-handler. CDFS source retains APL 1.1 and its notices. The earlier open-CDFS r12 banks remain preserved in artifacts/open-cdfs/.','']
    for label,pair in [('General',bank_hashes[False]),('CDTV',bank_hashes[True])]:
        lines.append(f'- {label} main SHA-256: `{pair[0]}`; extension: `{pair[1]}`.')
    lines += [f'- Test engine SHA-256: `{engine["binary_sha256"]}` (pinned FS-UAE plus the two recorded emulator patches).','',
        f'AROS base revision: `{manifest["source_revision"]}`, with recorded patches 0001 through 0013. [Patch 0013](../patches/0013-a3000-model-detection.patch) contains the AGA exclusion. The [general ROM manifest](../artifacts/classic-r13/build-manifest.json) and [CDTV manifest](../artifacts/classic-r13/cdtv/build-manifest.json) record the complete patch series, compiler, checksums, resident inventories, licensing notices and component link evidence.','',
        f'[Complete machine-readable matrix]({relative}/compatibility.json), [execution plan]({relative}/matrix-plan.json), and [combined compatibility index](emulator/compatibility.json). Each run retains private ROM snapshots, input identities, emulator config/log, native guest results and three screenshot hashes. Screenshots support the boot checks; the matrix does not establish a full GUI application suite.','',
        '```powershell',
        '# Build using the pinned source and the recorded patch series:',
        'wsl -d Ubuntu -- bash -lc "AROS_SOURCE_DIR=/home/jsopanen/.cache/amigarom/aros-source AROS_BUILD_DIR=/home/jsopanen/.cache/amigarom/aros-build JOBS=12 bash /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/build_aros.sh --with-cpu=68000 --with-serial-debug"',
        'wsl -d Ubuntu -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/record_aros_build.py',
        'wsl -d Ubuntu -- bash -lc "AROS_CDTV_OUTPUT_DIR=/mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/classic-r13/cdtv bash /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/link_cdtv_variant.sh"',
        'wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_classic_matrix.py --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/classic-fresh --jobs 4',
        'wsl -d Ubuntu -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/write_classic_report.py --directory /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/classic-fresh',
        '```','',
        'The runner requires a fresh output directory, copies all writable disks, freezes each ROM input, and runs emulators as jsopanen inside private WSL mount/Xvfb namespaces. The report validator requires the exact bank and emulator hashes, explicit ROM-load CRC evidence, expected CPU/chipset and memory settings, all guest results, media integrity and audio measurements. Earlier reports retain their original dates and hashes.','',
        '## Remaining limits','']
    lines += ['- '+limit for limit in limits]
    (ROOT/'analysis/CLASSIC-MATRIX.md').write_text('\n'.join(lines)+'\n',encoding='utf-8')
    print(f'Validated {len(rows)} runs / {len(boot_rows)} boot configurations / {total} guest checks; A4000-family SCSI probe regression fixed.')
    return summary

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--directory',type=Path)
    write_classic_report(parser.parse_args().directory)
