"""Validate the final emulator runs and publish the build/compatibility report."""
from pathlib import Path
import hashlib
import json
from rom_catalog import analyze

root = Path(__file__).resolve().parent.parent
artifacts = root / 'artifacts'
analysis = root / 'analysis'
manifest = json.loads((artifacts / 'build-manifest.json').read_text(encoding='utf-8'))
cases = [
    ('A500, cold boot and guest reboot', 'a500-final', False),
    ('A500, native floppy/OFS boot', 'a500-floppy-clean', False),
    ('A500+', 'a500plus-final', False),
    ('A600', 'a600-final', False),
    ('A1000, direct ROM loading', 'a1000-final', False),
    ('A1200', 'a1200-final', False),
    ('A2000 chipset profile', 'a2000-final', False),
    ('A3000, 68030 MMU', 'a3000-fixed', False),
    ('A4000, 68040 MMU', 'a4000-mmu-final', False),
    ('A4000T chipset profile', 'a4000t-final', False),
    ('CD32', 'cd32-final', False),
    ('CDTV, extension linked at F0', 'cdtv-f0', True),
]
hashes = {}
for is_cdtv in (False, True):
    paths = [artifacts / 'cdtv/aros-cdtv-rom.bin', artifacts / 'cdtv/aros-cdtv-ext.bin'] if is_cdtv else [artifacts / 'aros-amiga-m68k-rom.bin', artifacts / 'aros-amiga-m68k-ext.bin']
    infos = [analyze(p.read_bytes()) for p in paths]
    for info in infos:
        assert info['size'] == 524288 and info['checksum_valid']
        assert info['footer']['size_matches'] and info['footer']['standard_tail']
    hashes[is_cdtv] = [i['sha256'] for i in infos]
    if is_cdtv:
        variant = {'source_revision': manifest['source_revision'], 'local_patch': manifest['local_patch'],
                   'local_patch_sha256': manifest['local_patch_sha256'],
                   'link_addresses': {'main': '0xf80000', 'extension': '0xf00000'},
                   'recipe': 'tools/link_cdtv_variant.sh', 'banks': [dict(artifact=str(p.relative_to(artifacts)), **i) for p, i in zip(paths, infos)]}
        (artifacts / 'cdtv/build-manifest.json').write_text(json.dumps(variant, indent=2), encoding='utf-8')
rows = []
for label, directory, cdtv in cases:
    path = analysis / 'emulator' / directory / 'run.json'
    run = json.loads(path.read_text(encoding='utf-8'))
    assert [run['rom_sha256'], run['ext_sha256']] == hashes[cdtv], directory + ': wrong ROM build'
    assert run['explicit_rom_load_verified'], directory + ': ROM load not verified'
    assert run['exit_code'] == 0, directory + ': emulator did not exit cleanly'
    assert run['guest_smoke_pass'] and run['guest_checks_passed'] == 22 and run['guest_checks_failed'] == 0, directory + ': guest checks failed'
    serial = (path.parent / 'guest-serial.log').read_text(errors='replace')
    assert 'Software Failure!' not in serial and 'Bus Error!' not in serial, directory + ': guest fault logged'
    if directory == 'a500-final':
        assert run['startup_sequence_executions'] == 2, 'Guest reboot not confirmed'
    if run['profile'] in ('a2000', 'a4000t'):
        native = run['config']['uae_chipset_compatible']
        log = (path.parent / 'emulator-stdout.log').read_text(errors='replace')
        assert f'set option "chipset_compatible" to "{native}" (result: 1)' in log
    rows.append({'label': label, 'directory': directory, 'cdtv_variant': cdtv, **run})
summary = {'date': '2026-11-16', 'source_revision': manifest['source_revision'],
           'patch': manifest['local_patch'], 'validated_configurations': len(rows),
           'guest_checks_per_configuration': 22, 'all_final_runs_passed': True,
           'a500_guest_reboot_confirmed': True, 'a500_native_floppy_boot_confirmed': True,
           'cases': rows,
           'limits': ['Emulator tests only; physical hardware was not tested.',
                      'A1000 uses direct two-bank ROM loading, not stock bootstrap/WCS delivery.',
                      'A2000/A4000T use native UAE chipset_compatible overrides on FS-UAE base presets.',
                      'Directory-drive boot on other models does not validate their physical ATA/SCSI/CD controllers.',
                      'CD32/CDTV CD audio, NVRAM, MPEG and original extension firmware coexistence remain untested. Native storage results use a later build and are listed separately.']}
(analysis / 'emulator/compatibility.json').write_text(json.dumps(summary, indent=2), encoding='utf-8')
lines = [
    '# AROS ROM build and emulator results', '',
    '**Latest disk-full and short-write milestone (23 November 2026).** r24 removes incomplete snapshot writes so a partial destination cannot block retry. A3000 and A4000T pass 14 real OFS space exhaustion cases, 18 injected short-write cases and 32 fresh restarts. [Current compatibility and limits](SCSIPREFS-SPACE.md).', '',
    '**Earlier first-save and flush-error milestone.** r23 fixes recovery after OFS failed native commits. Its 182 launches and 2,114 assertions include 22 first-save crashes and 54 failed-barrier cases. [Historical report](SCSIPREFS-FAILURES.md).', '',
    '**Earlier interrupted-save milestone:** r22 adds automatic SCSIPrefs recovery and fixes non-atomic OFS rename handling by retaining a durable source copy. Its 74 new launches / 896 assertions and original package remain in [the historical report](SCSIPREFS-RECOVERY.md) and `artifacts/recovery-r22/`.', '',
    '**Earlier NTSC/persistence milestone:** r21 validates 50/60 Hz deadline timing and supplies SCSIPrefs disk-backed startup restoration. It fixes MMU-active warm reset and filesystem save barriers. Its 58 positive runs / 2,017 checks plus CD32/CDTV PCM measurements remain in [the historical report](NTSC-SCSI-PERSISTENCE.md) and `artifacts/prefs-r21/`.', '',
    '**Earlier deadline/storm milestone:** r20 adds configurable command classes, slow completion and shared-interrupt stress. Its 44 positive runs / 1,561 checks remain in [the historical report](SCSI-DEADLINES.md) and `artifacts/deadline-r20/`.', '',
    '**Earlier interrupt-completion milestone:** r19 adds native WD/NCR IRQ completion, watchdogs and cancellation wakeups. Its 40 positive runs / 1,309 checks remain in [the historical report](STORAGE-INTERRUPTS.md) and `artifacts/irq-r19/`.', '',
    '**Earlier DMA/cancellation milestone:** r18 adds asynchronous requests, queued/active AbortIO and recovery after partial DMA. Its original 36 positive runs / 1,161 checks remain in [the historical report](DMA-CANCELLATION.md) and `artifacts/cancel-r18/`.', '',
    '**Earlier storage recovery milestone:** r17 implements synchronous cache flushing and bounded WD/NCR error recovery. Its original 32 positive runs, 937 checks and no-op-flush controls remain in [the historical report](STORAGE-RECOVERY.md) and `artifacts/storage-r17/`.', '',
    '**Earlier native A4000T SCSI milestone:** r16 adds an APL 1.1 NCR53C710 driver. Five native NCR runs pass 180 checks, and its complete 23-run classic regression sweep passes another 533 checks. Its original banks remain in `artifacts/ncr-r16/`. See [historical compatibility and limits](A4000T-NATIVE-SCSI.md).', '',
    '**Earlier full classic matrix (17 November 2026):** The r13 banks pass 23 runs across 17 boot configurations, totaling 533 guest checks plus CD32/CDTV stereo PCM and pause measurements. An A4000-family SCSI detection regression was fixed. This includes A500 through A4000/A4000T, A1000, CD32/CDTV, stock/expanded memory, native storage and guest reboot. Its banks remain in `artifacts/classic-r13/`. See [the preserved r13 compatibility report](CLASSIC-MATRIX.md).', '',
    '**Earlier open-CDFS/LUN milestone:** CDVDFS is replaced by APL 1.1 CDFS. Eight r12 runs pass 200 guest checks plus CD32/CDTV PCM/pause measurements. A3000 passes independent LUN 1/3/7 I/O and LUN-7-only boot. See [the focused results, fixes and limits](OPEN-CDFS-AND-LUNS.md). Its original banks remain in `artifacts/open-cdfs/`.', '',
    '**Earlier audio/media/SCSI milestone:** CD32/CDTV audio and DOS replacement, A3000 multi-target storage and A1200/A500 regressions passed 145 checks. See [historical results](AUDIO-MEDIA-SCSI.md); `artifacts/current/` preserves that r9 build and its original licensing notice.', '',
    '**Native storage follow-up:** A1200 IDE, A3000 SCSI, CD32 CD and CDTV CD boot all pass on the later native-storage build, together with an A500 floppy regression (112 checks). See [native storage results, fixes and packages](NATIVE-STORAGE.md) and `emulator/native-storage.json` for the current storage build hashes and scope.', '',
    '**Built and tested:** 12 final emulator configurations passed all 22 Exec/DOS/timer checks. The A500 passed with 512 KiB Chip RAM and 512 KiB slow RAM, booted the native floppy test disk, and restarted through the guest Exec reboot path.', '',
    'The earlier broad matrix below uses pinned AROS plus one recorded MMU mapping patch. The native-storage build adds the recorded SCSI/CDTV source patch and is stored separately. CDTV uses the same compiled components with its extension bank linked at a different address. These are two-bank, 1 MiB ROM packages; a stock 512 KiB socket replacement was not produced.', '',
    '## Earlier matrix artifacts', '',
    'Current native-storage packages are in `artifacts/native-storage/` and its `cdtv/` subdirectory. The earlier matrix packages below are preserved with their original hashes.', '',
    '| Package | Main bank | Extension bank |', '|---|---|---|',
    '| General classic Amiga | `artifacts/aros-amiga-m68k-rom.bin` at F80000 | `artifacts/aros-amiga-m68k-ext.bin` at E00000 |',
    '| CDTV | `artifacts/cdtv/aros-cdtv-rom.bin` at F80000 | `artifacts/cdtv/aros-cdtv-ext.bin` at F00000 |', '',
    'Each bank is 524,288 bytes and passes the big-endian carry checksum, declared-size and footer checks. Full hashes, resident inventories and source details are in the build manifests.', '',
    f'- Source revision: `{manifest["source_revision"]}`; all Git submodules checked out at pinned revisions.',
    f'- Local patch: `{manifest["local_patch"]}`; SHA-256 `{manifest["local_patch_sha256"]}`.',
    f'- Cross compiler: {manifest["compiler"]}; configure minimum CPU: 68000, serial debug enabled.',
    '- Host: Ubuntu 26.04 WSL2; emulator: Ubuntu FS-UAE 3.2.35-2, software rendering under an isolated Xvfb server.',
    '- Unmodified upstream ROMs and manifest are preserved under `artifacts/upstream-baseline/` for comparison.', '',
    '## Earlier broad smoke-test matrix', '',
    'RAM values are KiB, listed as Chip / slow / Zorro-II Fast. Other model defaults, including A3000 mainboard RAM, remain recorded in the effective emulator logs. Except for the A500 floppy case, boot uses a per-run directory drive through UAE’s filesystem interface.', '',
    '| Configuration | Chip / slow / Fast | Effective CPU / MMU | Checks | Evidence |',
    '|---|---|---|---|---|',
]
for r in rows:
    c = r['config']
    cpu = r['effective_cpu_log'][-1].replace('CPU=', '').split(' JIT=')[0].rstrip(',')
    lines.append(f'| {r["label"]} | {c["chip_memory"]} / {c["slow_memory"]} / {c["fast_memory"]} | {cpu} | 22/22 pass | [run](emulator/{r["directory"]}/run.json) |')
lines += [
    '',
    'The A500 guest reboot test uses a small original program that calls Exec `ColdReboot()` once and stores a persistent flag. Two startup markers and a second complete guest result verify the reboot. The first keyboard-only reset attempt did not reset the guest and is retained separately; it is not counted as a successful reset test.', '',
    'The floppy case boots an 880 KiB OFS image with the upstream AROS boot block and no directory drive. The guest writes its results to that floppy. After exit, `unadf` extracts the result file and verifies all 22 checks. This exercises the emulated floppy controller, trackdisk path and native filesystem rather than the host directory filesystem.', '',
    'Guest checks cover cleared memory allocation and read/write, loading DOS/Utility/Graphics/Intuition/Layers, message-port signaling and queues, a timer.device request, and DOS create/write/reopen/read/seek/delete with persisted-data verification. They are smoke tests, not a complete AmigaOS behavioral or application compatibility suite.', '',
    '## Fixes and diagnosis', '',
    'The initial build recipe omitted Git submodules. Empty DOS catalog directories led to missing MSG_* constants. The recipe now initializes pinned submodules before configure/build.', '',
    'On the unmodified A3000 build, the bootstrap task faulted in strcmp while OpenResource/FindName read address `00EFFEBE`. The emulator had placed its runtime ROM at `00EF0000`, but AROS had only mapped the `00F00000` window and ConfigDev I/O regions. UAE’s runtime ROM is not represented by a ConfigDev. The local patch maps its 64 KiB backup window with the existing uncached I/O mapping helper. With the same A3000 CPU, MMU and boot setup, the patched build passes. Other models were rerun against the final hashes.', '',
    'The initial CDTV attempt loaded the E00000-linked extension at F00000 because FS-UAE selects the extension address from the CDTV model. Relinking the extension at F00000 with the upstream final linker script fixes that layout mismatch. This is a separate package from the general E00000 layout, with separate hashes and a manifest.', '',
    '## Remaining compatibility work', '',
    '- Physical ROM address decoding, socket/chip layouts, flash/burn delivery and real-machine startup have not been tested.',
    '- A1000 bootstrap and writable-control-store loading are separate from the successful direct-ROM emulator test.',
    '- A2000/A4000T results use explicit native UAE chipset profiles; their physical expansion/storage devices remain separate tests.',
    '- Native storage boot now passes on the four targets in [the follow-up report](NATIVE-STORAGE.md). Other ATA/SCSI devices, CD audio, NVRAM, FMV and coexistence with original extension firmware remain untested.',
    '- Timing-sensitive games, large DOS/application suites and 68060 accelerator configurations remain outside this smoke matrix.', '',
    '## Reproduce', '',
    'The toolchain and sources are in `/home/jsopanen/.cache/amigarom/` inside the Ubuntu WSL distro; artifacts and logs are in this Windows workspace. The scripts preserve the pinned source and local patch identity. The build embeds dates, so a later rebuild can have different binary hashes.', '',
    '```bash',
    '# In a suitable Ubuntu/WSL environment, after installing the listed prerequisites:',
    'AROS_SOURCE_DIR=/home/jsopanen/.cache/amigarom/aros-source \\',
    'AROS_BUILD_DIR=/home/jsopanen/.cache/amigarom/aros-build JOBS=12 \\',
    'bash tools/build_aros.sh --with-cpu=68000 --with-serial-debug',
    'python3 tools/record_aros_build.py  # current build: artifacts/current',
    'bash tools/prepare_guest_disk.sh',
    'AROS_CDTV_OUTPUT_DIR="$PWD/artifacts/current/cdtv" bash tools/link_cdtv_variant.sh',
    '# The ADF creation script requires a fresh artifacts/a500-test.adf path:',
    'bash tools/prepare_test_floppy.sh',
    '```', '',
    'The Windows invocation of the isolated test harness is:', '',
    '```powershell',
    'wsl -d Ubuntu -u root -- bash /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_emulator_wsl.sh a500-stock --rom /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/aros-amiga-m68k-rom.bin --ext /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/aros-amiga-m68k-ext.bin --disk /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/test-disk --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/a500-fresh-run --seconds 60 --warm-reset',
    '```', '',
    'The root wrapper creates a private mount namespace and private `/tmp` for Xvfb, then runs the emulator as `jsopanen`. It does not replace WSLg’s shared socket directory. Every test receives its own writable disk copy. `run.json` records configuration, exact ROM hashes, CRC load confirmation, effective CPU settings, screenshots and guest results.', '',
    'Logs: `analysis/build/build.log`, `analysis/build/build-mmu-fix.log`, and each emulator run directory. The original ROM collection remains separate from the build and was not linked into any output.', '',
    '## Primary source references', '',
    '- [Pinned AROS source](https://github.com/aros-development-team/AROS/tree/656d2825b63dce8e3acca5e139197864169dc209).',
    '- [Upstream MMU setup](https://github.com/aros-development-team/AROS/blob/656d2825b63dce8e3acca5e139197864169dc209/arch/m68k-amiga/boot/mmu.c).',
    '- [Upstream final ROM link rules](https://github.com/aros-development-team/AROS/blob/656d2825b63dce8e3acca5e139197864169dc209/arch/m68k-amiga/boot/mmakefile.src).',
    '- [FS-UAE runtime-ROM relocation](https://github.com/FrodeSolheim/fs-uae/blob/v3.2.35/src/expansion.cpp#L1944).',
    '- [FS-UAE extended-ROM model mapping](https://github.com/FrodeSolheim/fs-uae/blob/v3.2.35/src/memory.cpp#L1370).',
    '- [FS-UAE model configuration](https://fs-uae.net/docs/options/amiga-model/) and [serial capture](https://fs-uae.net/docs/serial-port/).', '',
]
(analysis / 'BUILD-AND-EMULATION.md').write_text('\n'.join(lines), encoding='utf-8')
print(f'Validated {len(rows)} final configurations, 22 checks each; wrote BUILD-AND-EMULATION.md and compatibility.json.')
from write_native_report import write_native_report
write_native_report()
from write_audio_scsi_report import write_audio_scsi_report
write_audio_scsi_report()
from write_open_cdfs_report import write_open_cdfs_report
write_open_cdfs_report()
from write_classic_report import write_classic_report
write_classic_report()
from write_ncr_report import write_ncr_report
write_ncr_report()
from write_storage_recovery_report import write_storage_recovery_report
write_storage_recovery_report()
from write_dma_report import write_dma_report
write_dma_report()
from write_irq_report import write_irq_report
write_irq_report()
from write_deadline_report import write_deadline_report
write_deadline_report()
from write_ntsc_prefs_report import write_ntsc_prefs_report
write_ntsc_prefs_report()
from write_prefs_recovery_report import main as write_prefs_recovery_report
write_prefs_recovery_report()
from write_prefs_failure_report import main as write_prefs_failure_report
write_prefs_failure_report()
from write_prefs_space_report import main as write_prefs_space_report
write_prefs_space_report()
