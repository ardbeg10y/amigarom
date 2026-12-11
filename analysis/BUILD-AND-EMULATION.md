# AROS ROM build and emulator results

**Latest disk-full and short-write milestone (23 November 2026).** r24 removes incomplete snapshot writes so a partial destination cannot block retry. A3000 and A4000T pass 14 real OFS space exhaustion cases, 18 injected short-write cases and 32 fresh restarts. [Current compatibility and limits](SCSIPREFS-SPACE.md).

**Earlier first-save and flush-error milestone.** r23 fixes recovery after OFS failed native commits. Its 182 launches and 2,114 assertions include 22 first-save crashes and 54 failed-barrier cases. [Historical report](SCSIPREFS-FAILURES.md).

**Earlier interrupted-save milestone:** r22 adds automatic SCSIPrefs recovery and fixes non-atomic OFS rename handling by retaining a durable source copy. Its 74 new launches / 896 assertions and original package remain in [the historical report](SCSIPREFS-RECOVERY.md) and `artifacts/recovery-r22/`.

**Earlier NTSC/persistence milestone:** r21 validates 50/60 Hz deadline timing and supplies SCSIPrefs disk-backed startup restoration. It fixes MMU-active warm reset and filesystem save barriers. Its 58 positive runs / 2,017 checks plus CD32/CDTV PCM measurements remain in [the historical report](NTSC-SCSI-PERSISTENCE.md) and `artifacts/prefs-r21/`.

**Earlier deadline/storm milestone:** r20 adds configurable command classes, slow completion and shared-interrupt stress. Its 44 positive runs / 1,561 checks remain in [the historical report](SCSI-DEADLINES.md) and `artifacts/deadline-r20/`.

**Earlier interrupt-completion milestone:** r19 adds native WD/NCR IRQ completion, watchdogs and cancellation wakeups. Its 40 positive runs / 1,309 checks remain in [the historical report](STORAGE-INTERRUPTS.md) and `artifacts/irq-r19/`.

**Earlier DMA/cancellation milestone:** r18 adds asynchronous requests, queued/active AbortIO and recovery after partial DMA. Its original 36 positive runs / 1,161 checks remain in [the historical report](DMA-CANCELLATION.md) and `artifacts/cancel-r18/`.

**Earlier storage recovery milestone:** r17 implements synchronous cache flushing and bounded WD/NCR error recovery. Its original 32 positive runs, 937 checks and no-op-flush controls remain in [the historical report](STORAGE-RECOVERY.md) and `artifacts/storage-r17/`.

**Earlier native A4000T SCSI milestone:** r16 adds an APL 1.1 NCR53C710 driver. Five native NCR runs pass 180 checks, and its complete 23-run classic regression sweep passes another 533 checks. Its original banks remain in `artifacts/ncr-r16/`. See [historical compatibility and limits](A4000T-NATIVE-SCSI.md).

**Earlier full classic matrix (17 November 2026):** The r13 banks pass 23 runs across 17 boot configurations, totaling 533 guest checks plus CD32/CDTV stereo PCM and pause measurements. An A4000-family SCSI detection regression was fixed. This includes A500 through A4000/A4000T, A1000, CD32/CDTV, stock/expanded memory, native storage and guest reboot. Its banks remain in `artifacts/classic-r13/`. See [the preserved r13 compatibility report](CLASSIC-MATRIX.md).

**Earlier open-CDFS/LUN milestone:** CDVDFS is replaced by APL 1.1 CDFS. Eight r12 runs pass 200 guest checks plus CD32/CDTV PCM/pause measurements. A3000 passes independent LUN 1/3/7 I/O and LUN-7-only boot. See [the focused results, fixes and limits](OPEN-CDFS-AND-LUNS.md). Its original banks remain in `artifacts/open-cdfs/`.

**Earlier audio/media/SCSI milestone:** CD32/CDTV audio and DOS replacement, A3000 multi-target storage and A1200/A500 regressions passed 145 checks. See [historical results](AUDIO-MEDIA-SCSI.md); `artifacts/current/` preserves that r9 build and its original licensing notice.

**Native storage follow-up:** A1200 IDE, A3000 SCSI, CD32 CD and CDTV CD boot all pass on the later native-storage build, together with an A500 floppy regression (112 checks). See [native storage results, fixes and packages](NATIVE-STORAGE.md) and `emulator/native-storage.json` for the current storage build hashes and scope.

**Built and tested:** 12 final emulator configurations passed all 22 Exec/DOS/timer checks. The A500 passed with 512 KiB Chip RAM and 512 KiB slow RAM, booted the native floppy test disk, and restarted through the guest Exec reboot path.

The earlier broad matrix below uses pinned AROS plus one recorded MMU mapping patch. The native-storage build adds the recorded SCSI/CDTV source patch and is stored separately. CDTV uses the same compiled components with its extension bank linked at a different address. These are two-bank, 1 MiB ROM packages; a stock 512 KiB socket replacement was not produced.

## Earlier matrix artifacts

Current native-storage packages are in `artifacts/native-storage/` and its `cdtv/` subdirectory. The earlier matrix packages below are preserved with their original hashes.

| Package | Main bank | Extension bank |
|---|---|---|
| General classic Amiga | `artifacts/aros-amiga-m68k-rom.bin` at F80000 | `artifacts/aros-amiga-m68k-ext.bin` at E00000 |
| CDTV | `artifacts/cdtv/aros-cdtv-rom.bin` at F80000 | `artifacts/cdtv/aros-cdtv-ext.bin` at F00000 |

Each bank is 524,288 bytes and passes the big-endian carry checksum, declared-size and footer checks. Full hashes, resident inventories and source details are in the build manifests.

- Source revision: `656d2825b63dce8e3acca5e139197864169dc209`; all Git submodules checked out at pinned revisions.
- Local patch: `patches/0001-map-uae-runtime-rom.patch`; SHA-256 `921bf0960160c8ec30129efb6c11873a03c6f40e8705929555e9c254e96e3299`.
- Cross compiler: m68k-aros-gcc (GCC) 6.5.0; configure minimum CPU: 68000, serial debug enabled.
- Host: Ubuntu 26.04 WSL2; emulator: Ubuntu FS-UAE 3.2.35-2, software rendering under an isolated Xvfb server.
- Unmodified upstream ROMs and manifest are preserved under `artifacts/upstream-baseline/` for comparison.

## Earlier broad smoke-test matrix

RAM values are KiB, listed as Chip / slow / Zorro-II Fast. Other model defaults, including A3000 mainboard RAM, remain recorded in the effective emulator logs. Except for the A500 floppy case, boot uses a per-run directory drive through UAE’s filesystem interface.

| Configuration | Chip / slow / Fast | Effective CPU / MMU | Checks | Evidence |
|---|---|---|---|---|
| A500, cold boot and guest reboot | 512 / 512 / 0 | 68000, FPU=0, MMU=0 | 22/22 pass | [run](emulator/a500-final/run.json) |
| A500, native floppy/OFS boot | 512 / 512 / 0 | 68000, FPU=0, MMU=0 | 22/22 pass | [run](emulator/a500-floppy-clean/run.json) |
| A500+ | 1024 / 0 / 8192 | 68000, FPU=0, MMU=0 | 22/22 pass | [run](emulator/a500plus-final/run.json) |
| A600 | 1024 / 0 / 8192 | 68000, FPU=0, MMU=0 | 22/22 pass | [run](emulator/a600-final/run.json) |
| A1000, direct ROM loading | 512 / 0 / 0 | 68000, FPU=0, MMU=0 | 22/22 pass | [run](emulator/a1000-final/run.json) |
| A1200 | 2048 / 0 / 8192 | 68020, FPU=0, MMU=0 | 22/22 pass | [run](emulator/a1200-final/run.json) |
| A2000 chipset profile | 512 / 0 / 8192 | 68000, FPU=0, MMU=0 | 22/22 pass | [run](emulator/a2000-final/run.json) |
| A3000, 68030 MMU | 2048 / 0 / 8192 | 68030, FPU=68882, MMU=68030 | 22/22 pass | [run](emulator/a3000-fixed/run.json) |
| A4000, 68040 MMU | 2048 / 0 / 8192 | 68040, FPU=68040, MMU=68040 | 22/22 pass | [run](emulator/a4000-mmu-final/run.json) |
| A4000T chipset profile | 2048 / 0 / 8192 | 68040, FPU=68040, MMU=68040 | 22/22 pass | [run](emulator/a4000t-final/run.json) |
| CD32 | 2048 / 0 / 0 | 68020, FPU=0, MMU=0 | 22/22 pass | [run](emulator/cd32-final/run.json) |
| CDTV, extension linked at F0 | 512 / 0 / 0 | 68000, FPU=0, MMU=0 | 22/22 pass | [run](emulator/cdtv-f0/run.json) |

The A500 guest reboot test uses a small original program that calls Exec `ColdReboot()` once and stores a persistent flag. Two startup markers and a second complete guest result verify the reboot. The first keyboard-only reset attempt did not reset the guest and is retained separately; it is not counted as a successful reset test.

The floppy case boots an 880 KiB OFS image with the upstream AROS boot block and no directory drive. The guest writes its results to that floppy. After exit, `unadf` extracts the result file and verifies all 22 checks. This exercises the emulated floppy controller, trackdisk path and native filesystem rather than the host directory filesystem.

Guest checks cover cleared memory allocation and read/write, loading DOS/Utility/Graphics/Intuition/Layers, message-port signaling and queues, a timer.device request, and DOS create/write/reopen/read/seek/delete with persisted-data verification. They are smoke tests, not a complete AmigaOS behavioral or application compatibility suite.

## Fixes and diagnosis

The initial build recipe omitted Git submodules. Empty DOS catalog directories led to missing MSG_* constants. The recipe now initializes pinned submodules before configure/build.

On the unmodified A3000 build, the bootstrap task faulted in strcmp while OpenResource/FindName read address `00EFFEBE`. The emulator had placed its runtime ROM at `00EF0000`, but AROS had only mapped the `00F00000` window and ConfigDev I/O regions. UAE’s runtime ROM is not represented by a ConfigDev. The local patch maps its 64 KiB backup window with the existing uncached I/O mapping helper. With the same A3000 CPU, MMU and boot setup, the patched build passes. Other models were rerun against the final hashes.

The initial CDTV attempt loaded the E00000-linked extension at F00000 because FS-UAE selects the extension address from the CDTV model. Relinking the extension at F00000 with the upstream final linker script fixes that layout mismatch. This is a separate package from the general E00000 layout, with separate hashes and a manifest.

## Remaining compatibility work

- Physical ROM address decoding, socket/chip layouts, flash/burn delivery and real-machine startup have not been tested.
- A1000 bootstrap and writable-control-store loading are separate from the successful direct-ROM emulator test.
- A2000/A4000T results use explicit native UAE chipset profiles; their physical expansion/storage devices remain separate tests.
- Native storage boot now passes on the four targets in [the follow-up report](NATIVE-STORAGE.md). Other ATA/SCSI devices, CD audio, NVRAM, FMV and coexistence with original extension firmware remain untested.
- Timing-sensitive games, large DOS/application suites and 68060 accelerator configurations remain outside this smoke matrix.

## Reproduce

The toolchain and sources are in `/home/jsopanen/.cache/amigarom/` inside the Ubuntu WSL distro; artifacts and logs are in this Windows workspace. The scripts preserve the pinned source and local patch identity. The build embeds dates, so a later rebuild can have different binary hashes.

```bash
# In a suitable Ubuntu/WSL environment, after installing the listed prerequisites:
AROS_SOURCE_DIR=/home/jsopanen/.cache/amigarom/aros-source \
AROS_BUILD_DIR=/home/jsopanen/.cache/amigarom/aros-build JOBS=12 \
bash tools/build_aros.sh --with-cpu=68000 --with-serial-debug
python3 tools/record_aros_build.py  # current build: artifacts/current
bash tools/prepare_guest_disk.sh
AROS_CDTV_OUTPUT_DIR="$PWD/artifacts/current/cdtv" bash tools/link_cdtv_variant.sh
# The ADF creation script requires a fresh artifacts/a500-test.adf path:
bash tools/prepare_test_floppy.sh
```

The Windows invocation of the isolated test harness is:

```powershell
wsl -d Ubuntu -u root -- bash /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_emulator_wsl.sh a500-stock --rom /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/aros-amiga-m68k-rom.bin --ext /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/aros-amiga-m68k-ext.bin --disk /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/test-disk --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/a500-fresh-run --seconds 60 --warm-reset
```

The root wrapper creates a private mount namespace and private `/tmp` for Xvfb, then runs the emulator as `jsopanen`. It does not replace WSLg’s shared socket directory. Every test receives its own writable disk copy. `run.json` records configuration, exact ROM hashes, CRC load confirmation, effective CPU settings, screenshots and guest results.

Logs: `analysis/build/build.log`, `analysis/build/build-mmu-fix.log`, and each emulator run directory. The original ROM collection remains separate from the build and was not linked into any output.

## Primary source references

- [Pinned AROS source](https://github.com/aros-development-team/AROS/tree/656d2825b63dce8e3acca5e139197864169dc209).
- [Upstream MMU setup](https://github.com/aros-development-team/AROS/blob/656d2825b63dce8e3acca5e139197864169dc209/arch/m68k-amiga/boot/mmu.c).
- [Upstream final ROM link rules](https://github.com/aros-development-team/AROS/blob/656d2825b63dce8e3acca5e139197864169dc209/arch/m68k-amiga/boot/mmakefile.src).
- [FS-UAE runtime-ROM relocation](https://github.com/FrodeSolheim/fs-uae/blob/v3.2.35/src/expansion.cpp#L1944).
- [FS-UAE extended-ROM model mapping](https://github.com/FrodeSolheim/fs-uae/blob/v3.2.35/src/memory.cpp#L1370).
- [FS-UAE model configuration](https://fs-uae.net/docs/options/amiga-model/) and [serial capture](https://fs-uae.net/docs/serial-port/).
