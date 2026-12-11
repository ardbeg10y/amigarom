# NTSC deadlines and persistent native SCSI configuration

Validated **19 November 2026, r21**: **58 positive emulator runs / 2,017 guest checks**, all passing. Six PAL/NTSC timing runs contribute 252 checks; eight persistence/reset/restart runs contribute 204. The exact final ROM also repeats the complete 44-run / 1,561-check classic/native/storage matrix, including CD32/CDTV stereo and pause measurements. Nine expected-negative controls are excluded.

Current ROM banks and the tested utility are in [artifacts/prefs-r21](../artifacts/prefs-r21/). [ROM manifest](../artifacts/prefs-r21/build-manifest.json), [CDTV manifest](../artifacts/prefs-r21/cdtv/build-manifest.json), [utility manifest](../artifacts/prefs-r21/SCSIPrefs-manifest.json), [machine-readable results](emulator/ntsc-persistence.json), [TODO](../TODO.md).

## PAL and NTSC timing

The harness explicitly selects NTSC mode and the guest checks Exec VBlankFrequency=60; PAL controls check 50. Each of six settings (20, 21, 100, 150, 151 and 2000 ms) is applied, then a real command whose controller completion status is delayed must expire. A subsequent native IRQ command must succeed and the failed read buffer must remain untouched. VBlank ticks are counted in a guest interrupt server; CIA ReadEClock independently measures duration at 715909 Hz NTSC or 709379 Hz PAL.

| Configured ms | PAL watchdog ticks | NTSC watchdog ticks |
|---:|---:|---:|
| 20 | 1 | 2 |
| 21 | 2 | 2 |
| 100 | 5 | 6 |
| 150 | 8 | 9 |
| 151 | 8 | 10 |
| 2000 | 100 | 120 |

A 2000-ms default therefore uses 120 NTSC ticks and measures about two seconds. Rounding remains a VBlank-based budget; the first tick can occur partway through a frame. Tests account for that phase and small command/scheduling overhead rather than promising an absolute minimum wall-clock delay. Every measured EClock result is retained in JSON.

| Timing case | Checks | Mode | Evidence |
|---|---:|---|---|
| timing-wd | 42/42 | 60 Hz | [run](emulator/prefs-r21-new-final/timing-wd/run.json) |
| timing-wd-lun1 | 42/42 | 60 Hz | [run](emulator/prefs-r21-new-final/timing-wd-lun1/run.json) |
| timing-ncr | 42/42 | 60 Hz | [run](emulator/prefs-r21-new-final/timing-ncr/run.json) |
| timing-ncr-nommu | 42/42 | 60 Hz | [run](emulator/prefs-r21-new-final/timing-ncr-nommu/run.json) |
| timing-wd-pal | 42/42 | 50 Hz | [run](emulator/prefs-r21-new-final/timing-wd-pal/run.json) |
| timing-ncr-pal | 42/42 | 50 Hz | [run](emulator/prefs-r21-new-final/timing-ncr-pal/run.json) |

The first timing pilot masked CPU PORTS to force a timeout. That also masked the CIA overflow service used by ReadEClock, losing 16-bit wrap accounting. It was a test defect, not evidence of wrong deadline scaling. The corrected suite keeps the shared chain enabled and uses the existing slow-status fixture. The independent clock and deadline checks now pass on both controllers, A3000 LUN 1 and A4000T with/without the MMU. Diagnostic ntsc-first-* runs are excluded.

## Persistent configuration and user command

The original MIT-licensed SCSIPrefs utility implements show, set, save and load using the native deadline ABI. It stores a versioned text file on the boot disk, preserving unrelated unit records when saving another unit. Load rejects malformed versions/records, duplicate units, unsupported devices, invalid ranges, missing units and unavailable files before applying any settings. It opens/queries every listed unit first, then applies and verifies each setting; a subsequent error attempts rollback and reports a rollback failure explicitly.

Copy [SCSIPrefs](../artifacts/prefs-r21/SCSIPrefs) to C:. See the [installation guide](../artifacts/prefs-r21/SCSIPrefs-README.md) and [frozen source](../artifacts/prefs-r21/sources/scsi_prefs.c). For A3000 target 0/LUN 0:

```text
C:SCSIPrefs show scsi_a3000.device 0
C:SCSIPrefs set scsi_a3000.device 0 4000 700 900
C:SCSIPrefs save S:SCSI.prefs scsi_a3000.device 0
```

Use scsi_a4000t.device on A4000T. Repeat save with another unit to merge its current settings. Add this line to S:Startup-Sequence after DOS and assigns are available:

```text
C:SCSIPrefs load S:SCSI.prefs
```

Settings are restored after DOS startup, not before ROM discovery or the boot I/O needed to read the file. The utility requests a 32 KiB stack. Version 1 supports 16 records, files smaller than 4096 bytes, LF/CRLF, and the existing 20..120000-ms range; zero selects 2000 ms. Set changes runtime state; save records current effective values. The two example files in the package target separate machine types.

## Save and warm-reset fixes

The first utility mixed buffered FPuts for the version header with direct Write for records, placing the header last. r21 uses a single direct-write path. Save writes/closes a temporary file, replaces through a backup rename, removes that backup and requests ACTION_FLUSH from the filesystem handler. Existing .tmp/.bak files or malformed existing preferences block replacement. Error tests verify that valid preferences and live unit policies remain intact.

The first reboot test only closed files and issued device CMD_UPDATE. Filesystem metadata could still be dirty, so it restarted without its saved stage. The corrected save and reboot stage flush the filesystem itself before the drive cache. This is verified by repeated guest boot and a separate emulator launch using the saved output image. It does not prove crash-journal or physical power-loss safety.

The A3000 reboot also exposed retained 68030 translation state: RESET resets peripherals, not CPU MMU state, and ROM probing at C00000 entered the old bus-error path. [Patch 0021](../patches/0021-mmu-safe-warm-reset.patch) selects a reset stub using kernel.resource detection. It disables active 030/040 translation, vector/caching state as appropriate before the ROM entry; no-MMU CPUs retain the existing path. The controlled r20 A3000 run uses the final utility and flush barriers but still faults after PERSIST_SEED_PASS. The final r21 run reaches warm restoration and later cold restoration.

## Persistence across reset and process restart

Each configuration first changes and saves primary/target-2 settings, merges and replaces entries, resets live values and reloads them. It exercises invalid files, duplicate entries, missing later units, trailing tokens, truncated files, range/device rejection, CRLF input, failed destinations and recovery-file protection. It then flushes the filesystem, calls Exec ColdReboot once and verifies fresh defaults before loading the saved file again. A second, fresh emulator process boots a copy of that output disk and repeats the default-before-load and restored-value checks.

| Case | Guest-reset checks | Fresh-process checks | Evidence |
|---|---:|---:|---|
| persist-wd | 41/41 | 10/10 | [reset run](emulator/prefs-r21-new-final/persist-wd/run.json), [cold run](emulator/prefs-r21-new-final/persist-wd-cold/run.json) |
| persist-wd-lun1 | 41/41 | 10/10 | [reset run](emulator/prefs-r21-new-final/persist-wd-lun1/run.json), [cold run](emulator/prefs-r21-new-final/persist-wd-lun1-cold/run.json) |
| persist-ncr | 41/41 | 10/10 | [reset run](emulator/prefs-r21-new-final/persist-ncr/run.json), [cold run](emulator/prefs-r21-new-final/persist-ncr-cold/run.json) |
| persist-ncr-nommu | 41/41 | 10/10 | [reset run](emulator/prefs-r21-new-final/persist-ncr-nommu/run.json), [cold run](emulator/prefs-r21-new-final/persist-ncr-nommu-cold/run.json) |

Saved values are primary read/write/flush 3000/800/1000 ms and target-2 6000/1100/1300 ms. Host extraction requires the exact two-record file and stage 2, identical utility/guest executable hashes, no leftover save recovery files and an unchanged RDB/reserved prefix. Peer and nonboot-LUN images must remain byte-identical. Every cold-run input hash must equal its corresponding guest-reset output hash.

## Full same-ROM regression coverage

| Group | Runs | Checks |
|---|---:|---:|
| PAL/NTSC deadline timing | 6 | 252 |
| Save/load, guest reset and fresh-process restore | 8 | 204 |
| Repeated r20 classic/native/storage matrix | 44 | 1,561 |
| Total | **58** | **2,017** |

All classic A500 through A4000T and CD32/CDTV cases, stock-memory profiles, native boot, guest reboot, CDFS/media change, measured audio, WD LUN coverage and native NCR target isolation are repeated on the final r21 bank hashes. Existing command-error/cache-flush/DMA/IRQ/storm validators remain active. The unchanged emulator binary retains all prior fixture identities. In the initial r21 IRQ LUN-1 run, one cancellation happened before hardware dispatch, so guest checks passed but only 23 of 24 intended command-race traces existed. That incomplete-coverage run is preserved as diagnostic; the accepted recheck requires the full original 24-event trace and is linked below.

| Accepted case | Checks | Evidence |
|---|---:|---|
| a500-stock | 22 | [run](emulator/prefs-r21-classic-final/a500-stock/run.json) |
| a500-expanded | 22 | [run](emulator/prefs-r21-classic-final/a500-expanded/run.json) |
| a500plus-stock | 22 | [run](emulator/prefs-r21-classic-final/a500plus-stock/run.json) |
| a500plus | 22 | [run](emulator/prefs-r21-classic-final/a500plus/run.json) |
| a1000-expanded | 22 | [run](emulator/prefs-r21-classic-final/a1000-expanded/run.json) |
| a2000 | 22 | [run](emulator/prefs-r21-classic-final/a2000/run.json) |
| a500-reboot | 22 | [run](emulator/prefs-r21-classic-final/a500-reboot/run.json) |
| a600-stock | 22 | [run](emulator/prefs-r21-classic-final/a600-stock/run.json) |
| a600 | 22 | [run](emulator/prefs-r21-classic-final/a600/run.json) |
| a1200 | 22 | [run](emulator/prefs-r21-classic-final/a1200/run.json) |
| a4000 | 22 | [run](emulator/prefs-r21-classic-final/a4000/run.json) |
| a4000-mmu | 22 | [run](emulator/prefs-r21-classic-final/a4000-mmu/run.json) |
| a4000t | 22 | [run](emulator/prefs-r21-classic-final/a4000t/run.json) |
| a3000 | 22 | [run](emulator/prefs-r21-classic-final/a3000/run.json) |
| cd32 | 23 | [run](emulator/prefs-r21-classic-final/cd32/run.json) |
| cdtv-stock | 23 | [run](emulator/prefs-r21-classic-final/cdtv-stock/run.json) |
| cdtv-expanded | 23 | [run](emulator/prefs-r21-classic-final/cdtv-expanded/run.json) |
| cd32-filesystem | 29 | [run](emulator/prefs-r21-classic-final/cd32-filesystem/run.json) |
| cd32-audio | 23 | [run](emulator/prefs-r21-classic-final/cd32-audio/run.json) |
| cdtv-stock-filesystem | 29 | [run](emulator/prefs-r21-classic-final/cdtv-stock-filesystem/run.json) |
| cdtv-stock-audio | 23 | [run](emulator/prefs-r21-classic-final/cdtv-stock-audio/run.json) |
| a3000-multi-lun | 30 | [run](emulator/prefs-r21-classic-final/a3000-multi-lun/run.json) |
| a3000-lun7-boot | 22 | [run](emulator/prefs-r21-classic-final/a3000-lun7-boot/run.json) |
| prefs-r21-ncr-boot | 22 | [run](emulator/prefs-r21-ncr-boot/run.json) |
| prefs-r21-ncr-boot-nommu | 22 | [run](emulator/prefs-r21-ncr-boot-nommu/run.json) |
| prefs-r21-ncr-id6 | 22 | [run](emulator/prefs-r21-ncr-id6/run.json) |
| prefs-r21-ncr-multi | 57 | [run](emulator/prefs-r21-ncr-multi/run.json) |
| prefs-r21-ncr-multi-nommu | 57 | [run](emulator/prefs-r21-ncr-multi-nommu/run.json) |
| wd | 56 | [run](emulator/prefs-r21-flush-final/wd/run.json) |
| wd-lun1 | 56 | [run](emulator/prefs-r21-flush-final/wd-lun1/run.json) |
| ncr | 56 | [run](emulator/prefs-r21-flush-final/ncr/run.json) |
| ncr-nommu | 56 | [run](emulator/prefs-r21-flush-final/ncr-nommu/run.json) |
| wd | 56 | [run](emulator/prefs-r21-dma-final/wd/run.json) |
| wd-lun1 | 56 | [run](emulator/prefs-r21-dma-final/wd-lun1/run.json) |
| ncr | 56 | [run](emulator/prefs-r21-dma-final/ncr/run.json) |
| ncr-nommu | 56 | [run](emulator/prefs-r21-dma-final/ncr-nommu/run.json) |
| wd | 37 | [run](emulator/prefs-r21-irq-final/wd/run.json) |
| wd-lun1 | 37 | [run](emulator/prefs-r21-irq-recheck/wd-lun1/run.json) |
| ncr | 37 | [run](emulator/prefs-r21-irq-final/ncr/run.json) |
| ncr-nommu | 37 | [run](emulator/prefs-r21-irq-final/ncr-nommu/run.json) |
| wd | 63 | [run](emulator/prefs-r21-tests-final/wd/run.json) |
| wd-lun1 | 63 | [run](emulator/prefs-r21-tests-final/wd-lun1/run.json) |
| ncr | 63 | [run](emulator/prefs-r21-tests-final/ncr/run.json) |
| ncr-nommu | 63 | [run](emulator/prefs-r21-tests-final/ncr-nommu/run.json) |
| timing-wd | 42 | [run](emulator/prefs-r21-new-final/timing-wd/run.json) |
| timing-wd-lun1 | 42 | [run](emulator/prefs-r21-new-final/timing-wd-lun1/run.json) |
| timing-ncr | 42 | [run](emulator/prefs-r21-new-final/timing-ncr/run.json) |
| timing-ncr-nommu | 42 | [run](emulator/prefs-r21-new-final/timing-ncr-nommu/run.json) |
| timing-wd-pal | 42 | [run](emulator/prefs-r21-new-final/timing-wd-pal/run.json) |
| timing-ncr-pal | 42 | [run](emulator/prefs-r21-new-final/timing-ncr-pal/run.json) |
| persist-wd | 41 | [run](emulator/prefs-r21-new-final/persist-wd/run.json) |
| persist-wd-cold | 10 | [run](emulator/prefs-r21-new-final/persist-wd-cold/run.json) |
| persist-wd-lun1 | 41 | [run](emulator/prefs-r21-new-final/persist-wd-lun1/run.json) |
| persist-wd-lun1-cold | 10 | [run](emulator/prefs-r21-new-final/persist-wd-lun1-cold/run.json) |
| persist-ncr | 41 | [run](emulator/prefs-r21-new-final/persist-ncr/run.json) |
| persist-ncr-cold | 10 | [run](emulator/prefs-r21-new-final/persist-ncr-cold/run.json) |
| persist-ncr-nommu | 41 | [run](emulator/prefs-r21-new-final/persist-ncr-nommu/run.json) |
| persist-ncr-nommu-cold | 10 | [run](emulator/prefs-r21-new-final/persist-ncr-nommu-cold/run.json) |

## Negative controls and exact identities

Eight prior controls retain their expected missing-feature/durability results. The additional controlled old-ROM A3000 run completes 30 setup/save checks, then faults during reset; it is an expected hardware-fault control, not a passing guest suite. All nine controls are excluded from positive totals. Initial file-save and reboot diagnostic runs are also excluded.

AROS base `656d2825b63dce8e3acca5e139197864169dc209` plus patches 0001..0021; [ROM manifest](../artifacts/prefs-r21/build-manifest.json). The test engine is unchanged from r20: [engine manifest](emulator/emulator-deadline-build.json). [Timing fixtures](ntsc-timing-media.json), [persistence fixtures and utility hashes](scsi-prefs-media.json).

- general main: `1f64b1d00d6f1f590c9ca6ddefa4c5c88af768a25dff403058ba752c389c5e03`.
- general extension: `5ca956db377d997b58a33c69c78bd1344e119cdf732653ddc9275377cc594980`.
- cdtv main: `75143d45246e08086ffe10a03f1d0ec62cc20196622a87c4901207b267a398b8`.
- cdtv extension: `d698508eaf60fdde7793d5267e905ceb4184cc2581a1c09464d8d248fda90894`.
- Emulator: `f291aebea404083a2eb7af81d0c5364a28dced68a9f1ba82fa84b6814e0aecde`.
- SCSIPrefs: `f8a4d93f61e9a5e7807b438a0aa8a662c6a31e1dd25d2afc3af30fe3658cd63f`.

Prepare fresh media with tools/prepare_ntsc_media.py and tools/prepare_prefs_media.py. Build/record the r21 ROM and CDTV layout, then package the tested utility with tools/package_scsi_prefs.py. Run tools/run_ntsc_prefs.py for new timing/persistence cases; use the existing classic/deadline/IRQ/flush/NCR/DMA runners with explicit r21 artifacts and fresh directories. Accepted validator paths are recorded in source; use fresh paths and update validators before publishing rerun evidence.

```powershell
wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_ntsc_prefs.py
wsl -d Ubuntu -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/write_ntsc_prefs_report.py
```

## Remaining limits

- Emulator evidence only. Physical NTSC oscillators, IRQ wiring, DMA coherency, reboot behavior and drive durability remain unvalidated.
- Timing is measured at nominal Exec rates 50/60 Hz and independently checked with CIA EClock rates 709379/715909 Hz. Tick-phase quantization and command overhead allow up to one tick before the nominal interval and a small measured upper tolerance; this is not a hard real-time absolute deadline.
- Persistent settings live on a writable boot filesystem, not in the ROM or NVRAM. Drivers start with defaults after each reset; the utility loads settings after DOS is available. Initial discovery and the I/O needed to load DOS/preferences therefore retain defaults.
- The version-1 file supports at most 16 records and fewer than 4096 bytes, with only the two native device names. Load validates and opens all units before applying settings; rollback after a later apply/readback failure is best effort and reports any rollback failure. Concurrent configuration writers are not supported.
- Save uses temporary/backup renames and a filesystem flush barrier. Reboots and clean emulator restarts are tested; interruption between renames, handler/drive flush failures and physical power loss are not fully validated. Existing .tmp/.bak files require inspection before another save.
- The MMU reset stubs are tested on emulated 68030/68040, including MMU/non-MMU A4000T. They execute in identity-mapped ROM; relocated ROMs, accelerator MMUs, physical 68060/68080 and remapped software-kickstart layouts need separate validation.
- Deadlines remain per-unit/per-command-attempt, not an end-to-end budget for queueing, multi-sector requests or all retries. Minimum/maximum long waits, disrupted VBlank and broader scheduler/interrupt stress remain open.
- The earlier controller/media limits remain: NCR LUN 0 only, single outstanding asynchronous command, 512-byte sectors/32-bit offsets; no disconnect/reselection, tagged queues or synchronous negotiation. Physical ROM packaging, original A1000 WCS/bootstrap delivery, broad application compatibility and deterministic build dates remain unfinished.
