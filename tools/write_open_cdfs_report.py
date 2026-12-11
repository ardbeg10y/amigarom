"""Validate exact ROM, emulator, guest and media evidence for open CDFS/LUNs."""
from pathlib import Path
import hashlib
import json
from rom_catalog import analyze
from analyze_audio import analyze as analyze_audio

ROOT=Path(__file__).resolve().parent.parent
def read(path): return json.loads(path.read_text(encoding='utf-8'))
def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()

def write_open_cdfs_report():
    analysis=ROOT/'analysis'
    artifacts=ROOT/'artifacts/open-cdfs'
    manifest=read(artifacts/'build-manifest.json')
    engine=read(analysis/'emulator/emulator-multi-lun-build.json')
    for patch in manifest['local_patches']+engine['patches']:
        assert sha(ROOT/patch['path'])==patch['sha256'],patch['path']
    for patch in manifest['local_patches']+engine['patches']:
        assert sha(ROOT/patch['path'])==patch['sha256'],patch
    assert sha(Path(engine['binary']))==engine['binary_sha256']
    fs=manifest['cd_filesystem']
    assert fs['license']=='APL 1.1' and fs['linked_resident']=='cdfs-handler'
    assert sha(artifacts/fs['link_map'])==fs['link_map_sha256']
    link_map=(artifacts/fs['link_map']).read_text()
    assert 'cdfs_handler.ko' in link_map and 'cdrom_handler.ko' not in link_map
    assert not (artifacts/'CDVDFS-NOTICE.txt').exists()
    banks={}
    for cdtv in (False,True):
        directory=artifacts/'cdtv' if cdtv else artifacts
        prefix='aros-cdtv' if cdtv else 'aros-amiga-m68k'
        infos=[dict(artifact=f'{prefix}-{b}.bin',**analyze((directory/f'{prefix}-{b}.bin').read_bytes())) for b in ('rom','ext')]
        for info in infos:
            assert info['checksum_valid'] and info['size']==524288
            assert info['footer']['size_matches'] and info['footer']['standard_tail']
        residents={r['name'] for i in infos for r in i['residents']}
        assert 'cdfs-handler' in residents and 'cdrom-handler' not in residents
        banks[cdtv]=[i['sha256'] for i in infos]
        if cdtv:
            variant={k:manifest[k] for k in ('source_repository','source_revision','local_patches','licensing_limit')}
            variant.update(banks=infos,link_addresses={'main':'0xf80000','extension':'0xf00000'},recipe='tools/link_cdtv_variant.sh',cd_filesystem=dict(fs,notice='../CDFS-NOTICE.txt',link_map='../'+fs['link_map']),component_notice='../CDFS-NOTICE.txt')
            (directory/'build-manifest.json').write_text(json.dumps(variant,indent=2))
        else: assert banks[False]==[i['sha256'] for i in manifest['banks']]
    cases=[
        ('CD32 ISO9660 / Rock Ridge filesystem','open-cd32-fs-r12',29,False),
        ('CDTV 68000 ISO9660 / Rock Ridge filesystem','open-cdtv-fs-r12b',29,True),
        ('CD32 audio and DOS disc replacement','open-cd32-audio-r12',23,False),
        ('CDTV audio and DOS disc replacement','open-cdtv-audio-r12b',23,True),
        ('A3000 independent SCSI target/LUN I/O','open-a3000-luns-r12',30,False),
        ('A3000 boot from target 6 / LUN 7 alone','open-a3000-lun7-boot-r12',22,False),
        ('A1200 native IDE regression','open-a1200-r12',22,False),
        ('A500 native floppy regression','open-a500-r12',22,False),
    ]
    rows=[]
    for label,name,checks,cdtv in cases:
        directory=analysis/'emulator'/name
        run=read(directory/'run.json')
        assert [run['rom_sha256'],run['ext_sha256']]==banks[cdtv],name
        assert run['emulator_sha256']==engine['binary_sha256'],name
        assert run['explicit_rom_load_verified'] and run['exit_code']==0,name
        assert run['guest_smoke_pass'] and run['guest_checks_failed']==0 and run['guest_checks_passed']==checks,name
        serial=(directory/'guest-serial.log').read_text(errors='replace')
        assert not any(s in serial for s in ('Software Failure!','Bus Error!','controller completion timeout','[CD32] data read failed')),name
        for observation in run['observations']:
            assert sha(directory/observation['screenshot'])==observation['sha256']
        log=(directory/'emulator-stdout.log').read_text(errors='replace')
        if run['profile']!='a500-stock':
            assert run['config']['uae_boot_rom_uae']=='disabled'
            assert 'set option "boot_rom_uae" to "disabled" (result: 1)' in log
        if '-fs-' in name:
            for text in ('unaligned cross-sector read','Rock Ridge nested long filename','directory enumeration and termination','read converted file handle','directory lock cannot become file handle'):
                assert 'PASS '+text in serial
            assert run['cd_image_sha256']==read(analysis/'cdfs-media.json')['sha256']
            assert sha(Path(run['boot_media'][0]['path']))==run['cd_image_sha256']
        if '-audio-' in name:
            assert 'PASS replacement disc B DOS filesystem identifier' in serial
            assert any('insert ""' in e for e in run['disc_change_events'])
            assert any('disc-B.cue' in e for e in run['disc_change_events'])
            for key in ('boot_media','replacement_media'):
                assert len(run[key])==3
                for media in run[key]: assert sha(Path(media['path']))==media['sha256']
            audio=analyze_audio(directory)
            assert audio['capture_sha256']==run['audio_capture_sha256']
            assert audio['disc_A_stereo_verified'] and audio['disc_B_stereo_verified'] and audio['pause_silence_verified'],name
            run['audio_verified']={k:v for k,v in audio.items() if k!='windows'}
        if name=='open-a3000-luns-r12':
            for medium in read(analysis/'lun-media.json'):
                target,lun=medium['target'],medium['lun']
                assert f'[A3000SCSI] target {target} LUN {lun} unit {target+10*lun}: {medium["sectors"]} sectors' in serial
                assert f'WD_LUN_BACKEND target={target} lun={lun} ' in log
                image=directory/('native-test.hdf' if not lun else f'extra-scsi{target}@{lun}.hdf')
                assert sha(image)==medium['sha256'] and sha(Path(medium['image']))==medium['sha256']
                with image.open('rb') as stream:
                    stream.seek(8*512)
                    assert stream.read(512).startswith(f'AMIGAROM_LUN_{target}{lun}'.encode())
                    assert stream.read(512)==bytes(512)
            assert serial.count('PASS cross-LUN read-back isolation')==4
            assert 'PASS missing LUN does not alias populated LUN' in serial
        if name=='open-a3000-lun7-boot-r12':
            assert run['config']['hard_drive_0_controller']=='scsi6@7' and 'hard_drive_1' not in run['config']
            assert '[A3000SCSI] target 6 LUN 7 unit 76:' in serial
        rows.append(dict(label=label,directory=name,cdtv_variant=cdtv,**run))
    limits=[
        'Physical hardware, socket/flash delivery and electrical DMA timing remain untested. ROMs still use two 512 KiB banks, with a separately linked F00000 CDTV extension.',
        'Positive nonzero-LUN coverage is target 0/LUN 1, target 2/LUN 3 and target 6/LUN 7. Targets 2 and 6 have no LUN 0. Other target/LUN combinations remain untested.',
        'The test engine is FS-UAE 3.2.35 with a separate experimental WD/A3000 multi-LUN backend patch. Stock packaged FS-UAE still rejects nonzero hardfile LUNs. Other controller types, generic PIO selection, save states and SCSI bus reselection are not validated.',
        'The guest SCSI driver remains limited to 512-byte sectors and 32-bit byte offsets. Generic passthrough, large disks, removable SCSI and comprehensive recovery are not implemented.',
        'CDFS coverage is ISO9660 with tested Rock Ridge names, directory enumeration, reads, bounded seeks, lock conversion and read-only errors. Joliet, HFS, multi-session, malformed-disc fuzzing, Rock Ridge continuation/symlinks and arbitrary commercial-title compatibility are not established.',
        'Disc changes cover A to empty to B once in each final audio run. Outstanding-lock combinations, rapid/repeated swaps and removal during active transfers remain untested.',
        'PCM measurements validate digital stereo track playback and pause silence. Analogue output, fades, CD+G, MPEG, NVRAM and application/game compatibility remain outside this matrix.',
        'The earlier broad model matrix retains its earlier ROM hashes; these eight final runs do not revalidate every classic model with the new banks.',
    ]
    snapshot_name='open-a3000-lun7-snapshot-r12'
    snapshot_dir=analysis/'emulator'/snapshot_name
    snapshot=read(snapshot_dir/'run.json')
    assert [snapshot['rom_sha256'],snapshot['ext_sha256']]==banks[False]
    assert snapshot['explicit_rom_load_verified'] and snapshot['guest_smoke_pass'] and snapshot['guest_checks_passed']==22 and snapshot['guest_checks_failed']==0
    assert snapshot['emulator_sha256']==engine['binary_sha256'] and snapshot['exit_code']==0
    assert snapshot['bank_inputs']
    assert sha(snapshot_dir/'input-main.bin')==banks[False][0]
    assert sha(snapshot_dir/'input-extension.bin')==banks[False][1]
    summary={'date':'2026-11-16','current_build':'artifacts/open-cdfs','validated_configurations':len(rows),'guest_checks_total':sum(r['guest_checks_passed'] for r in rows),'all_final_runs_passed':True,'cd_filesystem':fs,'banks':{'general':banks[False],'cdtv':banks[True]},'emulator_build':engine,'cases':rows,'limits':limits}
    summary['additional_harness_validation']={'directory':snapshot_name,'guest_checks_passed':22,'frozen_rom_inputs_verified':True,'excluded_from_matrix_total':True}
    (analysis/'emulator/open-cdfs-luns.json').write_text(json.dumps(summary,indent=2))
    compatibility=read(analysis/'emulator/compatibility.json')
    compatibility['open_cdfs_and_luns']=summary
    if 'full_classic_matrix' not in compatibility:
        compatibility['current_build']='artifacts/open-cdfs'
    (analysis/'emulator/compatibility.json').write_text(json.dumps(compatibility,indent=2))
    lines=['# Open CDFS and positive SCSI LUN compatibility','',
        f'The new ROM banks exclude CDVDFS and link AROS CDFS / ISO9660 under APL 1.1. All {len(rows)} final configurations pass, totaling {summary["guest_checks_total"]} guest checks, with stereo PCM and pause-silence checks passing on CD32 and CDTV. Successful native A3000 I/O is verified on three nonzero LUNs, including a boot from target 6/LUN 7 alone.','',
        '| Configuration | Result | Evidence |','|---|---|---|']
    if (analysis/'CLASSIC-MATRIX.md').exists():
        lines[2:2]=['The later [full classic matrix](CLASSIC-MATRIX.md) validates rebuilt r13 banks across all model profiles and records the A4000-family SCSI detection fix. The eight-run r12 milestone below retains its original hashes and results.','']
    lines += [f'| {r["label"]} | {r["guest_checks_passed"]}/{r["guest_checks_passed"]} pass | [run](emulator/{r["directory"]}/run.json) |' for r in rows]
    lines += ['', '## Filesystem replacement and fixes','',
        'Both native optical boot nodes now request DosType CDFS (0x43444653). The general and CDTV bank resident scans contain cdfs-handler and exclude cdrom-handler. The retained component link map includes cdfs_handler.ko and excludes cdrom_handler.ko. CDVDFS source remains in the pinned checkout for history, but is not linked into these ROM banks. Its previous patches and notices remain associated with the earlier artifacts/current build.','',
        'The replacement is the upstream AROS CDFS implementation by Jason S. McMullan. Every included CDFS C/header file carries an APL 1.1 header, preserved in artifacts/open-cdfs/CDFS-NOTICE.txt; the AROS license is included. Source and patch hashes are in the build manifest. This removes the CDVDFS non-commercial restriction from the optical filesystem component. Other upstream components retain their own licenses; no proprietary reference ROM bytes were imported.','',
        '- Cache invalidation now acknowledges the new change generation rather than restoring the old counter. An access after removal can mount inserted media even when no volume is currently mounted.',
        '- A stock 68000 CDTV initially faulted after the seven-byte Rock Ridge SP entry: the following signature was odd-aligned, but CDFS loaded it as a word. Tracing and disassembly isolated that access. System-use records are now packed and signatures decoded from bytes. Increasing the handler stack did not fix the fault and was reverted; final tests retain the 4 KiB stack.',
        '- OpenFromLock originally filled fh_Arg1 but returned DOSFALSE. It now validates the lock, rejects directory conversion, and returns DOSTRUE on success. The new workload checks conversion and subsequent file reads.',
        '', 'The 29-check filesystem workload boots directly from its original ISO, with no host-directory drive or replacement kickstart fallback. It covers a 65,537-byte patterned payload, sector crossings, unaligned reads, absolute/current/end seeks, failed-seek position preservation, short EOF reads, an empty file, nested long Rock Ridge names, case-insensitive lookup, missing paths, read-only create/delete errors, directory locks, enumeration, parent/duplicate locks and lock-to-handle conversion.','',
        '## Independent multi-LUN backend','',
        'The pinned stock FS-UAE hardfile path rejected every nonzero LUN. The separate GPL emulator patch adds an independent scsi_data/hardfile object for each configured target/LUN and uses the WD target/LUN registers to select that object for native select/transfer. Each backing object validates its own LUN. Missing LUNs still return INVALID LUN and cannot perform disk I/O. The guest ROM is not patched to fabricate capacities or return test data.','',
        'The new controller syntax scsiT@L selects target T (0..6) and LUN L (1..7); plain scsiT retains LUN 0. Internal slots 0..7 retain LUN 0 and slots 8/9 retain XT/ST-506; new LUN slots use 10 + 8*(LUN-1) + target. Guest unit numbers remain target + 10*LUN. The source patch and emulator binary hashes are recorded separately from the ROM.','',
        '| Target / LUN | Guest unit | Capacity | Marker |','|---|---|---|---|',
        '| 0 / 0 | 0 | 16 MiB | AMIGAROM_LUN_00 |',
        '| 0 / 1 | 10 | 24 MiB | AMIGAROM_LUN_01 |',
        '| 2 / 3 | 32 | 32 MiB | AMIGAROM_LUN_23 |',
        '| 6 / 7 | 76 | 40 MiB | AMIGAROM_LUN_67 |','',
        'The guest checks all capacities and markers, saves a reserved sector, writes different patterns to all four devices before reading any back, checks all four results, then restores each original sector. Host validation requires each complete output image to equal its original SHA-256. This detects LUN aliasing and verifies restoration. Targets 2 and 6 have no LUN 0. Missing LUN 2 and out-of-range LUN 8 are rejected. A separate 32 MiB RDB image boots solely through target 6/LUN 7, executes the 22-check DOS workload and persists its results; there is no target 0 disk.','',
        '## Audio and media','',
        'Both final mixed-mode tests use the unchanged original v4 A/B discs. Each passes 23 guest checks: TOC, native audio playback, pause/resume, AbortIO, natural completion, actual emulator eject/insert, generation counters, empty-drive NoDisk, new raw volume identity, new DOS file content and continued audio. OpenAL capture verifies A at 440 Hz left/880 Hz right, B at 660 Hz left/1320 Hz right, and silence during the controlled pause. These measure digital PCM, not analogue output.','',
        '- [CD32 PCM measurements](emulator/open-cd32-audio-r12/audio-analysis.json).',
        '- [CDTV PCM measurements](emulator/open-cdtv-audio-r12b/audio-analysis.json).','',
        '## Artifact identity and reproduction','',
        'Current package: artifacts/open-cdfs; earlier artifacts/current remains the unchanged r9 milestone. Banks contain build dates, so a fresh rebuild can have different byte hashes.','']
    for label,hashes in [('General',banks[False]),('CDTV',banks[True])]:
        lines += [f'- {label} main: `{hashes[0]}`; extension: `{hashes[1]}`.']
    lines += [f'- FS-UAE binary: `{engine["binary_sha256"]}`.','',
        'AROS uses pinned revision '+manifest['source_revision']+' plus patches 0001..0012. FS-UAE uses '+engine['source_revision']+' plus emulator patches 0001..0002. See the [ROM manifest](../artifacts/open-cdfs/build-manifest.json), [emulator manifest](emulator/emulator-multi-lun-build.json), and [machine-readable results](emulator/open-cdfs-luns.json).','',
        '```bash',
        'export AROS_SOURCE_DIR=/home/jsopanen/.cache/amigarom/aros-source',
        'export AROS_BUILD_DIR=/home/jsopanen/.cache/amigarom/aros-build',
        'JOBS=12 bash tools/build_aros.sh --with-cpu=68000 --with-serial-debug',
        'python3 tools/record_aros_build.py',
        'AROS_CDTV_OUTPUT_DIR="$PWD/artifacts/open-cdfs/cdtv" bash tools/link_cdtv_variant.sh',
        'JOBS=12 bash tools/build_fs_uae.sh',
        '# Fixture generators require a fresh output directory:',
        'python3 tools/prepare_cdfs_media.py --output /path/to/fresh-cdfs-media',
        'python3 tools/prepare_lun_media.py --output /path/to/fresh-lun-media',
        '# Each run.json records the complete emulator config and input hashes.',
        'python3 tools/write_open_cdfs_report.py',
        '```','',
        'Guest tests, fixture generators, emulator patches and isolated WSL runner are included in tools/ and emulator-patches/. Each emulator run uses disposable writable disk copies. The report validator checks banks, explicit emulator ROM-load CRC evidence, patch identity, screenshot hashes, guest results, restored media and PCM. Screenshots support these tests but do not establish full GUI or application compatibility.','',
        'The initial CDTV address fault and OpenFromLock failures are retained under cdfs-cdtv-debug2 and open-cd32-filesystem/open-cdtv-stock-filesystem. Two r12 CDTV attempts started while their banks were being recopied, failed exact load-identity validation and are excluded; the r12b reruns use stable final banks. The harness now snapshots ROM inputs before launch so end-of-run hashes always describe the loaded files. An [additional LUN-7 boot](emulator/open-a3000-lun7-snapshot-r12/run.json) verifies the frozen inputs and passes 22 checks; this repeat is excluded from the eight-run total.','',
        '## Remaining limits','']
    lines += ['- '+limit for limit in limits]
    (analysis/'OPEN-CDFS-AND-LUNS.md').write_text('\n'.join(lines)+'\n',encoding='utf-8')
    print(f'Validated {len(rows)} configurations and {summary["guest_checks_total"]} guest checks; both PCM checks passed.')
    return summary

if __name__=='__main__': write_open_cdfs_report()
