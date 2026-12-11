"""Validate native boot evidence and update the compatibility reports."""
from pathlib import Path
import hashlib
import json
from rom_catalog import analyze

ROOT = Path(__file__).resolve().parent.parent

def read(path):
    return json.loads(path.read_text(encoding='utf-8'))

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def write_native_report():
    analysis = ROOT / 'analysis'
    artifact = ROOT / 'artifacts/native-storage'
    manifest = read(artifact / 'build-manifest.json')
    for patch in manifest['local_patches']:
        assert sha(ROOT / patch['path']) == patch['sha256'], patch['path']
    banks = {}
    for cdtv in (False, True):
        directory = artifact / 'cdtv' if cdtv else artifact
        prefix = 'aros-cdtv' if cdtv else 'aros-amiga-m68k'
        paths = [directory / f'{prefix}-{bank}.bin' for bank in ('rom', 'ext')]
        infos = [analyze(p.read_bytes()) for p in paths]
        for info in infos:
            assert info['size'] == 524288 and info['checksum_valid']
            assert info['footer']['size_matches'] and info['footer']['standard_tail']
        banks[cdtv] = [i['sha256'] for i in infos]
        if cdtv:
            variant = {**{k: manifest[k] for k in ('source_repository', 'source_revision', 'local_patches')},
                       'link_addresses': {'main': '0xf80000', 'extension': '0xf00000'},
                       'recipe': 'tools/link_cdtv_variant.sh',
                       'banks': [dict(artifact=p.name, **i) for p, i in zip(paths, infos)]}
            (directory / 'build-manifest.json').write_text(json.dumps(variant, indent=2), encoding='utf-8')
        else:
            assert [b['sha256'] for b in manifest['banks']] == banks[False]
    cases = [
        ('A1200 IDE', 'a1200-native-final', 'ide0', 22, False),
        ('A3000 WD33C93/SuperDMAC SCSI', 'a3000-native-confirm', 'scsi0', 22, False),
        ('CD32 Akiko CD', 'cd32-native-final', 'cd', 23, False),
        ('CDTV DMAC/TriPort CD, stock 1 MiB Chip RAM', 'cdtv-native-final', 'cd', 23, True),
        ('A500 native floppy regression', 'a500-native-regression', 'floppy', 22, False),
    ]
    rows = []
    for label, name, controller, checks, cdtv in cases:
        directory = analysis / 'emulator' / name
        run = read(directory / 'run.json')
        assert [run['rom_sha256'], run['ext_sha256']] == banks[cdtv], name + ': wrong ROM build'
        assert run['explicit_rom_load_verified'] and run['exit_code'] == 0, name
        assert run['guest_smoke_pass'] and run['guest_checks_failed'] == 0, name
        assert run['guest_checks_passed'] == checks, name
        config = run['config']
        log = (directory / 'emulator-stdout.log').read_text(errors='replace')
        serial = (directory / 'guest-serial.log').read_text(errors='replace')
        assert not any(s in serial for s in ('Software Failure!', 'Bus Error!', 'timed out', 'DMA timeout')), name
        for observation in run['observations']:
            assert sha(directory / observation['screenshot']) == observation['sha256'], name
        if controller != 'floppy':
            assert config['uae_boot_rom_uae'] == 'disabled', name
            assert 'set option "boot_rom_uae" to "disabled" (result: 1)' in log, name
        if controller in ('ide0', 'scsi0'):
            assert config['hard_drive_0_controller'] == controller
            assert 'hard_drive_0' in config and 'cdrom_drive_0' not in config
            assert sha(directory / 'native-test.hdf') == run['hardfile_output_sha256']
            assert run['hardfile_output_sha256'] != run['hardfile_input_sha256']
            results = (directory / 'partition-extracted/smoke-results.txt').read_text()
            assert 'PASS DOS persisted-data comparison' in results
        elif controller == 'cd':
            assert 'cdrom_drive_0' in config and 'hard_drive_0' not in config
            assert 'PASS native optical 64KiB payload read/compare' in serial
        if name == 'a3000-native-confirm':
            assert '[A3000SCSI] WD33C93/SuperDMAC target 0: 65536 sectors' in serial
            assert 'MMU=68030' in run['effective_cpu_log'][-1]
        if cdtv:
            assert config['chip_memory'] == 1024 and config['fast_memory'] == 0
            assert '[CDTV] native DMAC/TriPort backend ready=1' in serial
        rows.append(dict(label=label, directory=name, controller=controller, cdtv_variant=cdtv, **run))
    limits = [
        'Emulator tests only; physical machines, ROM sockets and flash delivery are untested.',
        'New SCSI and CDTV backends are experimental boot/data implementations, not complete device replacements.',
        'A3000 SCSI covers target 0/LUN 0, 512-byte sectors and 32-bit byte-offset I/O; other IDs, large disks, removable SCSI, error recovery and passthrough are untested or unimplemented.',
        'CDTV covers fixed inserted ISO data media, 2048-byte sectors and read-only boot. Audio, TOC/playback APIs, hot swaps, NVRAM, remote control, FMV and coexistence with original extension firmware are untested or unimplemented.',
        'CD32 optical boot/data passed; CD audio, MPEG and application/game compatibility were not validated by this workload.',
        'Only these five configurations were rerun on the native-storage build; the earlier 12-model matrix retains its original hashes.',
    ]
    summary = {'date': '2026-11-16', 'source_revision': manifest['source_revision'],
               'artifact_directory': 'artifacts/native-storage', 'local_patches': manifest['local_patches'],
               'all_final_runs_passed': True, 'validated_configurations': len(rows),
               'native_storage_targets_passed': 4, 'guest_checks_total': sum(r['guest_checks_passed'] for r in rows),
               'cases': rows, 'limits': limits}
    (analysis / 'emulator/native-storage.json').write_text(json.dumps(summary, indent=2), encoding='utf-8')
    compatibility = read(analysis / 'emulator/compatibility.json')
    compatibility['native_storage'] = summary
    compatibility['limits'] = [s for s in compatibility['limits'] if 'CD boot' not in s]
    compatibility['limits'].append('Native ATA/SCSI/CD results and their build hashes are in native_storage; controller coverage is limited to its explicit cases.')
    compatibility['limits'] = list(dict.fromkeys(compatibility['limits']))
    (analysis / 'emulator/compatibility.json').write_text(json.dumps(compatibility, indent=2), encoding='utf-8')
    lines = [
        '# Native ATA, SCSI and CD boot results', '',
        '**All four requested native storage targets pass.** The final storage build also passes the A500 floppy regression: 112 guest checks across five configurations.', '',
        '| Target | Boot medium and controller | Guest result | Evidence |',
        '|---|---|---|---|',
    ]
    media = {'ide0': '32 MiB RDB/OFS HDF, Gayle IDE 0', 'scsi0': '32 MiB RDB/OFS HDF, mainboard SCSI ID 0/LUN 0',
             'cd': 'ISO 9660 data disc, native model controller', 'floppy': '880 KiB OFS ADF, trackdisk'}
    for row in rows:
        lines.append(f'| {row["label"]} | {media[row["controller"]]} | {row["guest_checks_passed"]}/{row["guest_checks_passed"]} pass | [run](emulator/{row["directory"]}/run.json) |')
    lines += [
        '', '## Evidence and scope', '',
        'Each storage target boots without a host directory drive. UAE filesystem boot ROM support is explicitly disabled, and the effective configuration is checked in the emulator log. The exact main/extension CRCs must match the supplied ROMs. No reference Kickstart or original extension firmware is used.', '',
        'Hard disks contain a conventional checksum-valid RDSK/PART table and one bootable DOS0/OFS partition. The input image contains no smoke-results.txt. The guest loads its executable, creates/writes/reopens/reads/seeks/deletes a file on that disk, and writes its 22-check result to disk. After emulator exit the harness extracts those newly written results; output image hashes differ from the pristine input.', '',
        'The optical workload loads its executable from the ISO, checks all 65,536 bytes of a deterministic payload, and reports 23 checks through native serial. Its temporary write/read tests use RAM:, since the boot medium is read-only. These tests validate CD boot and data reads; they do not demonstrate CD writing. CD32 and CDTV end on a plain grey display after startup; serial output supplies the test verdict. A3000 was repeated alone with the same ROM and media hashes after a blank concurrent display capture; both runs passed the disk tests and the repeat also shows the completed guest console.', '',
        'A3000 uses the 68030 MMU. CD32 uses its 2 MiB Chip RAM without Fast RAM. CDTV uses a 68000, 1 MiB Chip RAM and no Fast RAM. The older CDTV profile incorrectly used 512 KiB; it is corrected for this matrix. The A500 regression retains 512 KiB Chip plus 512 KiB slow RAM.', '',
        '## Fixes', '',
        '1. **RDB test fixture:** initial hardfile images advertised a raw boot-block path with de_TableSize=19/de_BootBlocks=2. The bootstrap consequently examined block zero (RDSK) as a boot block. A conventional 16-entry RDB DOS environment fixes the media fixture. A1200 IDE then passes with the existing ATA driver; no ATA source patch was needed.',
        '2. **A3000 SCSI:** the checked-in WD33C93 stub did not provide native boot. Added an original scsi_a3000.device with WD33C93/SuperDMAC register I/O, capacity/read/write commands, a 512-byte Chip-RAM DMA bounce buffer, bounded status waits, serialized I/O, geometry and boot-node registration. Ending-disconnect IRQ suppression avoids stale completion notifications. Target 0/LUN 0 is the implemented scope.',
        '3. **CDTV optical:** cd.device previously offered only the Akiko backend. Added a CDTV backend detected through its ConfigDev manufacturer 514/product 3, with native DMAC DMA and TriPort command I/O. Timer polling missed brief STEN acknowledgements; mode-1 TriPort status latching fixes that failure. DMA completion uses a PORTS interrupt server, bounded waits, and checks controller error/media status before copying data. The ISO primary volume descriptor supplies capacity.', '',
        'The patches contain original source additions under AROS Public License 1.1. Register behavior was checked against the pinned FS-UAE hardware emulation; proprietary ROM code was not imported. The final build has no temporary partition/boot diagnostic modifications.', '',
        'Diagnostic runs (including bad media, the initial CD32 image lacking its executable, and CDTV status-poll timeouts) remain separate from the five final cases. They are not counted as successful tests.', '',
        '## Packages and provenance', '',
        'The latest packages are in `artifacts/native-storage/` and `artifacts/native-storage/cdtv/`. Each contains two 512 KiB banks; general extension E00000, CDTV extension F00000, main F80000. Checksums, sizes and footer checks pass. The earlier root artifacts and their 12-model matrix are preserved as an earlier build, with their original hashes.', '',
        f'Pinned AROS revision: `{manifest["source_revision"]}`. Source patch content is verified against an independently constructed Git tree before recording a build.', '',
    ]
    for patch in manifest['local_patches']:
        lines.append(f'- `{patch["path"]}` — SHA-256 `{patch["sha256"]}`')
    lines += ['', '| Bank | SHA-256 |', '|---|---|']
    for cdtv in (False, True):
        for bank, digest in zip(('main', 'extension'), banks[cdtv]):
            lines.append(f'| {"CDTV" if cdtv else "General"} {bank} | `{digest}` |')
    lines += ['', '## Reproduce', '',
        'Run inside the configured Ubuntu WSL environment. The recorded build toolchain is GCC 6.5.0; FS-UAE is 3.2.35. Image creation uses the built copytoafs and install-bootblock helper plus genisoimage. Use a fresh output directory for each image/test.', '',
        '```bash',
        'export AROS_SOURCE_DIR=/home/jsopanen/.cache/amigarom/aros-source',
        'export AROS_BUILD_DIR=/home/jsopanen/.cache/amigarom/aros-build',
        'JOBS=12 bash tools/build_aros.sh --with-cpu=68000 --with-serial-debug',
        'python3 tools/record_aros_build.py  # latest series defaults to artifacts/current',
        'AROS_CDTV_OUTPUT_DIR="$PWD/artifacts/current/cdtv" bash tools/link_cdtv_variant.sh',
        'gcc "$AROS_SOURCE_DIR/arch/m68k-amiga/boot/floppy/install.c" -o "$AROS_BUILD_DIR/install-test-bootblock"',
        'python3 tools/prepare_native_disk.py --disk-dir artifacts/test-disk --output /tmp/fresh-native-media \\',
        '  --copytoafs "$AROS_BUILD_DIR/bin/linux-x86_64/tools/copytoafs" \\',
        '  --install-bootblock "$AROS_BUILD_DIR/install-test-bootblock"',
        'python3 tools/prepare_cd_media.py',
        '# From Windows, use tools/run_emulator_wsl.sh as in the main report.',
        '# A1200/A3000: --hardfile .../native-test.hdf --controller ide0 / scsi0',
        '# CD32/CDTV: --cd /home/jsopanen/.cache/amigarom/native-cd.iso',
        '# Pass the explicit native-storage ROM banks and fresh --output path.',
        'python3 tools/write_build_report.py  # includes native evidence validation',
        '```', '', '## Remaining limits', '',
    ]
    lines.extend('- ' + limit for limit in limits)
    lines += ['', '## Primary references', '',
        '- [Pinned AROS source and structures](https://github.com/aros-development-team/AROS/tree/656d2825b63dce8e3acca5e139197864169dc209).',
        '- [FS-UAE v3.2.35 A3000/WD33C93 register behavior](https://github.com/FrodeSolheim/fs-uae/blob/v3.2.35/src/a2091.cpp).',
        '- [FS-UAE v3.2.35 CDTV DMAC/TriPort behavior](https://github.com/FrodeSolheim/fs-uae/blob/v3.2.35/src/cdtv.cpp).',
        '- [Commodore CDTV service manual, specifications](https://amiga.net.au/files/Tech_Amiga/Commodore_CDTV_Servicemanual_%28pn-400403-01%29%281991-05%29_ocr.pdf).', '',
    ]
    (analysis / 'NATIVE-STORAGE.md').write_text('\n'.join(lines), encoding='utf-8')
    print(f'Validated {len(rows)} native-build configurations and {summary["guest_checks_total"]} checks.')
    return summary

if __name__ == '__main__':
    write_native_report()
