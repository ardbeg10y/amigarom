"""Validate the audio/media and multi-target SCSI milestone independently."""
from pathlib import Path
import json
import hashlib
from rom_catalog import analyze
from analyze_audio import analyze as analyze_audio

ROOT=Path(__file__).resolve().parent.parent
def read(path): return json.loads(path.read_text(encoding='utf-8'))
def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()

def write_audio_scsi_report():
    analysis=ROOT/'analysis'
    artifacts=ROOT/'artifacts/current'
    manifest=read(artifacts/'build-manifest.json')
    engine=read(analysis/'emulator/emulator-build.json')
    assert sha(ROOT/engine['patch'])==engine['patch_sha256']
    for patch in manifest['local_patches']:
        assert sha(ROOT/patch['path'])==patch['sha256']
    banks={}
    for cdtv in (False,True):
        directory=artifacts/'cdtv' if cdtv else artifacts
        prefix='aros-cdtv' if cdtv else 'aros-amiga-m68k'
        infos=[dict(artifact=f'{prefix}-{bank}.bin',**analyze((directory/f'{prefix}-{bank}.bin').read_bytes())) for bank in ('rom','ext')]
        for info in infos:
            assert info['checksum_valid'] and info['size']==524288
            assert info['footer']['size_matches'] and info['footer']['standard_tail']
        banks[cdtv]=[i['sha256'] for i in infos]
        if cdtv:
            variant={k:manifest[k] for k in ('source_repository','source_revision','local_patches')}
            variant.update(banks=infos,link_addresses={'main':'0xf80000','extension':'0xf00000'},recipe='tools/link_cdtv_variant.sh')
            variant['licensing_limit']=manifest['licensing_limit']
            variant['component_notice']='../CDVDFS-NOTICE.txt'
            (directory/'build-manifest.json').write_text(json.dumps(variant,indent=2))
        else: assert banks[False]==[b['sha256'] for b in manifest['banks']]
    cases=[
        ('CD32 audio, media and DOS replacement','cd32-audio-r9',23,False),
        ('CDTV audio, media and DOS replacement','cdtv-audio-r9',23,True),
        ('A3000 targets 0, 2, 5, 6 and LUN rejection','a3000-multi-r9',33,False),
        ('A3000 boot from SCSI ID 6 alone','a3000-id6-r9',22,False),
        ('A1200 IDE regression','a1200-extended-r9',22,False),
        ('A500 native floppy regression','a500-extended-r9',22,False),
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
        if run['profile']!='a500-stock':
            assert run['config']['uae_boot_rom_uae']=='disabled'
            log=(directory/'emulator-stdout.log').read_text(errors='replace')
            assert 'set option "boot_rom_uae" to "disabled" (result: 1)' in log
        if 'audio-' in name:
            assert 'PASS replacement disc B DOS filesystem identifier' in serial
            assert 'PASS replacement disc B raw volume identifier' in serial
            assert any('insert ""' in e for e in run['disc_change_events'])
            assert any('disc-B.cue' in e for e in run['disc_change_events'])
            for key in ('boot_media','replacement_media'):
                assert len(run[key])==3
                for media in run[key]: assert sha(Path(media['path']))==media['sha256']
            audio=analyze_audio(directory)
            assert audio['capture_sha256']==run['audio_capture_sha256']
            assert audio['disc_A_stereo_verified'] and audio['disc_B_stereo_verified'] and audio['pause_silence_verified'],name
            run['audio_verified']={k:v for k,v in audio.items() if k!='windows'}
        if name=='a3000-multi-r9':
            for target in (0,2,5,6):
                assert f'[A3000SCSI] target {target} LUN 0 unit {target}:' in serial
                image=directory/('native-test.hdf' if target==0 else f'extra-scsi{target}.hdf')
                with image.open('rb') as stream:
                    stream.seek(8*512)
                    assert stream.read(512).startswith(f'AMIGAROM_SCSI_{target}'.encode())
                    assert stream.read(512)==bytes(512),name+': scratch sector not restored'
            for lun in range(1,8): assert f'CMD=25 LUN={lun} ignored' in log
        if name=='a3000-id6-r9':
            assert run['config']['hard_drive_0_controller']=='scsi6'
            assert 'hard_drive_1' not in run['config']
            assert '[A3000SCSI] target 6 LUN 0 unit 6:' in serial
        rows.append(dict(label=label,directory=name,cdtv_variant=cdtv,**run))
    limits=[
        'Physical hardware, socket/flash delivery, electrical DMA timing and real drive error recovery remain untested.',
        'SCSI target IDs 0..6 and LUNs 0..7 are addressed using target + 10*LUN; initiator ID 7 is reserved. Successful I/O is verified only on targets 0, 2, 5 and 6 at LUN 0.',
        'FS-UAE hardfiles reject all nonzero LUNs with CHECK CONDITION/INVALID LUN. CDB routing for LUNs 1..7 and rejection without aliasing were verified; successful nonzero-LUN I/O requires another emulator/backend or real hardware.',
        'SCSI remains a 512-byte-sector, 32-bit byte-offset boot/data driver; generic SCSI passthrough, large disks, removable SCSI and comprehensive retry/recovery are not implemented.',
        'Audio coverage is mixed-mode track play, short LSN play, pause/resume, AbortIO, natural completion and digital PCM output. Analogue output, fades/attenuation, MSF edge cases, CD+G, CD32 MPEG and title/application compatibility are not established.',
        'Disc changes cover A -> empty -> B once per final run, change counters, raw reads, DOS file content and continued audio. Rapid swaps, removal during active data transfer, repeated-cycle endurance and all outstanding-lock combinations remain untested.',
        'The new build has six focused configurations; the earlier broad 12-model matrix remains associated with its earlier ROM hashes.',
        'CDVDFS source retains a non-commercial redistribution notice. This component prevents claiming that the combined ROM is wholly OSI-open-source under the recorded notices; license cleanup or replacement is still needed for the original unrestricted open-source-ROM objective.',
        'ADDCHANGEINT/REMCHANGEINT support is implemented; this matrix validates polling-based media detection and DOS remount, without separately counting callbacks or exercising all registration/abort combinations.',
    ]
    summary={'date':'2026-11-16','source_revision':manifest['source_revision'],
             'artifact_directory':'artifacts/current','local_patches':manifest['local_patches'],
             'emulator':engine,'all_final_runs_passed':True,'validated_configurations':len(rows),
             'guest_checks_total':sum(r['guest_checks_passed'] for r in rows),
             'positive_nonzero_lun_verified':False,'cases':rows,'limits':limits}
    (analysis/'emulator/audio-scsi.json').write_text(json.dumps(summary,indent=2))
    compatibility=read(analysis/'emulator/compatibility.json')
    compatibility['audio_scsi']=summary
    compatibility['current_build']='artifacts/current'
    compatibility['limits']=limits
    (analysis/'emulator/compatibility.json').write_text(json.dumps(compatibility,indent=2))
    lines=['# CD audio, disc changes and extended A3000 SCSI','',
           f'**Six final configurations pass {summary["guest_checks_total"]} guest checks.** Both optical models additionally pass stereo PCM and pause-silence measurements. Nonzero SCSI LUNs are routed and safely rejected by the available emulator; successful nonzero-LUN storage remains unverified.','',
           '| Configuration | Result | Evidence |','|---|---|---|']
    for row in rows:
        lines.append(f'| {row["label"]} | {row["guest_checks_passed"]}/{row["guest_checks_passed"]} pass | [run](emulator/{row["directory"]}/run.json) |')
    lines += ['', '## Audio and media evidence','',
        'The original CUE fixtures each contain a bootable ISO data track and a 12-second stereo WAVE audio track. Disc A carries 440 Hz left / 880 Hz right; disc B carries 660 Hz left / 1320 Hz right. Data volume names and disc-id.txt contents also differ. Each run records the CUE, referenced ISO and referenced WAVE hashes before boot and verifies they stayed unchanged.','',
        'Guest serial and persisted disk results provide the verdict. Screenshots are retained, but some concurrent Xvfb captures are blank; this matrix does not establish GUI application behavior.','',
        'The guest checks mixed-mode TOC/track types, asynchronous play, playing/paused states, pause/resume, pending requests during pause, aborted completion and natural completion. The emulator media menu then physically ejects A and inserts B. The guest verifies both counter transitions, empty-drive NoDisk, the new raw PVD, new DOS file content and audio completion on B. Menu events and input sequences are retained in run.json.','',
        'OpenAL Soft writes the actual emulator stereo PCM output to audio.wav. The analyzer measures the expected frequencies in quarter-second windows, requires at least one second of channel-correct tones for each disc, and checks near-silence during the controlled pause. Pause analysis estimates the waveform clock offset from the shared shutdown time and excludes 0.6 seconds at either boundary to allow buffering. These are digital-output measurements, not an analogue listening test.','',
        '- [CD32 measured PCM](emulator/cd32-audio-r9/audio-analysis.json) and [capture](emulator/cd32-audio-r9/audio.wav).',
        '- [CDTV measured PCM](emulator/cdtv-audio-r9/audio-analysis.json) and [capture](emulator/cdtv-audio-r9/audio.wav).','',
        '## Fixes','',
        '- **CDTV audio:** added native play/stop/pause commands, TOC queries, volume-latch initialization, asynchronous retained requests and completion/abort handling. A play acknowledgement can precede PLAYING; the driver now waits for the playing transition before treating a later idle state as natural completion.',
        '- **Disc coherency:** both backends now support retained ADDCHANGEINT registrations, removal/AbortIO cleanup and Cause callbacks. CDVDFS normally polls every three seconds; on-access Mount_Check now compares media generations before resolving a new path. It runs before the empty-volume packet gate and clears cached sectors before remounting, so insertion does not leave a new open returning NoDisk or old contents until the next timer tick. Interrupt-driven clients can also receive notifications. The final source leaves the unused legacy cdfs implementation unchanged.',
        '- **CD32 protocol:** sector waits check actual DMA completion after shared-signal wakeups. Command handling now validates and consumes one complete, checksummed response at a time. Multiple notifications can share the RX ring; summing the entire ring produced checksums such as FD/FC and falsely rejected valid replies. Media events invalidate the software TOC/read range and stop data DMA.',
        '- **FS-UAE cache:** v3.2.35 retained Akiko host sectors across media changes and returned A data after B was inserted at the same LBA. The separately recorded emulator patch invalidates both host sector caches on actual changes. It does not change the ROM or fake a guest result. The packaged emulator remains installed unchanged.',
        '- **A3000 addressing:** added per-target/per-LUN capacity, unit state and boot nodes; WD destination/LUN and legacy CDB LUN bits now follow target + 10*LUN. Selection/check-condition errors stay on the addressed device. Probe failures issue REQUEST SENSE and absent units do not alias ID 0.',
        '- **SCSI completion window:** one earlier ID-6-only boot reached the guest success message but failed an AFFS metadata flush with error 42, leaving no persisted result file. The bounded polling window was widened and timeout/status diagnostics added. The final ID-6 run must retain its full 22-check disk result and contain no controller timeout. The earlier log did not distinguish the precise underlying WD phase/timeout cause.','',
        '## SCSI coverage','',
        'The four-drive run uses independent disposable RDB images with per-target markers. The guest opens IDs 0, 2, 5 and 6, checks media identity, writes/reads a reserved scratch sector, verifies target isolation, restores that sector and rejects unaligned I/O. Host validation confirms that every marker and restored scratch sector is intact. An additional run boots and performs DOS writes from ID 6 with ID 0 absent.','',
        'FS-UAE logs show READ CAPACITY routed to every nonzero LUN (1..7), followed by its INVALID LUN rejection. Guest unit 10 and unit 70 fail to open, rather than exposing LUN 0; the initiator and out-of-range LUN are also rejected. This does not prove successful data I/O to an existing nonzero LUN.','',
        '## Packages and reproduction','',
        'Latest banks and manifests: `artifacts/current/` and `artifacts/current/cdtv/`. They remain two 512 KiB banks: main F80000, extension E00000 (general) or F00000 (CDTV). The checksum, size and footer checks pass. Earlier artifacts and diagnostic candidates are preserved; their test results must not be attributed to this build.','',
        f'AROS source: `{manifest["source_revision"]}`. FS-UAE source: `{engine["source_revision"]}`, binary SHA-256 `{engine["binary_sha256"]}`.','']
    for patch in manifest['local_patches']:
        lines.append(f'- `{patch["path"]}` — `{patch["sha256"]}`')
    lines += [f'- `{engine["patch"]}` — `{engine["patch_sha256"]}` (emulator only).','',
        'The build tree is verified against the recorded patch series. See the two build manifests for bank hashes and the emulator-build.json for test-engine identity.','',
        '## Licensing status','',
        'The original m68k driver additions use APL 1.1. The included [CDVDFS source header](https://github.com/aros-development-team/AROS/blob/656d2825b63dce8e3acca5e139197864169dc209/rom/filesys/CDVDFS/src/device.c) permits redistribution for non-commercial purposes. Its notice is preserved in artifacts/current/CDVDFS-NOTICE.txt; this component has not been relicensed by these patches. The [Open Source Definition](https://opensource.org/osd) requires unrestricted redistribution and use in business. Accordingly, the combined ROM is not yet represented as a fully unrestricted open-source release. The FS-UAE test-engine patch is separate GPL v2 code.','',
        '```bash',
        '# Ubuntu/WSL; AROS source/build environment as in the earlier report.',
        'JOBS=12 bash tools/build_aros.sh --with-cpu=68000 --with-serial-debug',
        'AROS_ARTIFACT_DIR="$PWD/artifacts/current" python3 tools/record_aros_build.py',
        'AROS_CDTV_OUTPUT_DIR="$PWD/artifacts/current/cdtv" bash tools/link_cdtv_variant.sh',
        '# FS-UAE prerequisites: libsdl2-dev libglib2.0-dev libpng-dev libopenal-dev',
        '# libfreetype-dev libxi-dev libmpeg2-4-dev autoconf automake libtool gettext zip.',
        'JOBS=12 bash tools/build_fs_uae.sh',
        'python3 tools/prepare_audio_media.py --output /home/jsopanen/.cache/amigarom/fresh-audio-media',
        'python3 tools/prepare_scsi_media.py  # requires a fresh multi-scsi-media/base directory',
        '# Use run_emulator_wsl.sh with the explicit latest ROMs and:',
        '# Optical: --cd .../disc-A.cue --cd-swap .../disc-B.cue --capture-audio',
        '# Engine: --emulator /home/jsopanen/.cache/amigarom/fs-uae-source/fs-uae',
        '# Multi-SCSI: --controller scsi0 --hardfile .../target-0.hdf --serial-results',
        '#   --extra-hardfile scsi2=.../target-2.hdf --extra-hardfile scsi5=.../target-5.hdf',
        '#   --extra-hardfile scsi6=.../target-6.hdf',
        'python3 tools/write_build_report.py',
        '```','', '## Remaining limits','']
    lines.extend('- '+limit for limit in limits)
    lines += ['', '## Primary references','',
        '- [AROS CDVDFS source](https://github.com/aros-development-team/AROS/tree/656d2825b63dce8e3acca5e139197864169dc209/rom/filesys/CDVDFS/src).',
        '- [FS-UAE Akiko cache and media detection](https://github.com/FrodeSolheim/fs-uae/blob/v3.2.35/src/akiko.cpp).',
        '- [FS-UAE CDTV commands and volume latch](https://github.com/FrodeSolheim/fs-uae/blob/v3.2.35/src/cdtv.cpp).',
        '- [FS-UAE hardfile LUN rejection](https://github.com/FrodeSolheim/fs-uae/blob/v3.2.35/src/hardfile.cpp).',
        '- [OpenAL Soft wave backend](https://github.com/kcat/openal-soft/blob/master/alsoftrc.sample).','']
    (analysis/'AUDIO-MEDIA-SCSI.md').write_text('\n'.join(lines),encoding='utf-8')
    print(f'Validated extended milestone: {len(rows)} configurations, {summary["guest_checks_total"]} checks.')
    return summary

if __name__=='__main__': write_audio_scsi_report()



