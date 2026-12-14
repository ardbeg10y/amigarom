# AMIGAROM TODO

Reviewed 7 December 2026 against **Universal Kickstart r5** and the
**r24** SCSIPrefs utility suite (`artifacts/prefs-r24/`).
The latest utility suite passed 570 checks across 64 emulator launches. It
covers 14 OFS exhaustion cases, 18 short-write cases and 32 fresh emulator
restarts. Earlier ROM, crash and flush evidence is in the milestone reports below.
Eight earlier controls expose older ROMs' no-op flush,
missing asynchronous cancellation, polling and absent deadline configuration.
Their 50 guest assertions (40 passes and ten expected failures) are excluded
from positive totals; no-op-flush controls also fail host durability as expected.
An additional controlled r20 A3000 run passes 30 save/setup checks, then faults
during MMU-active reboot. All nine negative controls are excluded from totals.
These establish the tested boot/storage paths and
smoke workloads; a universal physical ROM and broad software compatibility
remain unfinished.

[Latest disk-full and short-write report](analysis/SCSIPREFS-SPACE.md),
[historical first-save and flush-error report](analysis/SCSIPREFS-FAILURES.md),
[historical interrupted-save recovery report](analysis/SCSIPREFS-RECOVERY.md),
[historical NTSC/persistence report](analysis/NTSC-SCSI-PERSISTENCE.md),
[historical deadline/storm report](analysis/SCSI-DEADLINES.md),
[historical interrupt-completion report](analysis/STORAGE-INTERRUPTS.md),
[historical DMA/cancellation report](analysis/DMA-CANCELLATION.md),
[historical storage recovery report](analysis/STORAGE-RECOVERY.md),
[historical NCR report](analysis/A4000T-NATIVE-SCSI.md),
[classic matrix](analysis/CLASSIC-MATRIX.md), and
[CDFS/LUN coverage](analysis/OPEN-CDFS-AND-LUNS.md).
Earlier reports retain their original build-specific limitations; native
A4000T SCSI and the CDFS replacement are already implemented.

## P0 — Reliability and delivery blockers

- [x] **Package the classic Kickstart images for direct emulator loading.**
  One 1 MiB file covers the 68k desktop models and CD32. CDTV uses its own
  1 MiB image for its extension address. [Universal Kickstart report](analysis/UNIVERSAL-KICKSTART.md).
- [x] **Build and boot native Power Mac G5 PPC64 AROS in QEMU.** The PPC64
  package includes SCSIPrefs file validation and recovery. Tests cover sealed
  and legacy files, short writes and recovery across emulator restarts on FAT.
  [PPC64 build and validation](analysis/POWERMAC-PPC64.md).
- [x] **Test PPC64 SCSIPrefs with FAT disk exhaustion and short writes.** r2
  verifies error 221 at zero free sectors, retry after releasing space, short
  copy cleanup and preservation of complete snapshots. A fresh read-only
  boot and host FAT audit verify the resulting disk. The launcher supports
  raw disk images with an explicit write mode. [PPC64 FAT validation](analysis/POWERMAC-PPC64-FAT.md).
- [x] **Verify interrupted FAT recovery on PPC64.** Nine r3 cases kill QEMU at
  seven recovery checkpoints and reboot exact copies of the resulting disks. Recovery
  from a backup and from a sealed temporary file passes. A read-only restart
  and a clean FAT audit pass after each retry. [PPC64 interruption tests](analysis/POWERMAC-PPC64-INTERRUPTIONS.md).
- [x] **Optimize native PPC64 SCSIPrefs parsing and recovery.** The r4 build
  reduced the utility by 6.3% and passed the full FAT recovery suite. The
  QEMU benchmark measured a 1.45× speedup for validation and 2.52× for recovery
  with a valid main file. [PPC64 optimization report](analysis/POWERMAC-PPC64-OPTIMIZATION.md).
- [ ] **Qualify the PPC64 image on physical hardware.** Verify boot from
  Open Firmware and native storage on the intended Power Mac G5. A PPC64
  controller backend is needed for live SCSIPrefs deadline configuration.

- [x] **Implement and emulator-test storage flush semantics.** WD and NCR
  `CMD_UPDATE` issue synchronous whole-medium SYNCHRONIZE CACHE(10) and propagate
  failures. Host image comparison after a simulated power cut verifies flushed
  persistence, unflushed loss and peer isolation. Old-ROM no-op-flush controls
  fail that host requirement as expected. See the r17 report for fixture limits.
- [x] **Harden and emulator-test bounded storage error recovery.** A3000
  LUN 0/1 and A4000T MMU/non-MMU pass 56 checks each: selection/completion
  timeouts, phase/short-transfer/reset errors, transient retry/exhaustion,
  permanent sense errors, write payload preservation, no transport-write replay,
  partial byte counts, failed-flush retry, caller-buffer integrity and peer
  isolation. NCR aborts hardware DMA before reset; WD verifies residual counts.
- [x] **Recover from failures during active DMA in the emulator.** Four r18
  configurations pass another 224 checks. Ten injections per run stop read/write
  DMA after 256 actual bytes, with 256 bytes pending. Phase/stall recovery and
  cancellation cover standalone and second-sector transfers; all stopped
  transactions are released and all primary/peer images are restored exactly.
- [x] **Implement queued and active request cancellation.** Native WD/NCR
  BeginIO now enqueues work and returns. AbortIO removes queued requests or asks
  the owning worker to stop active DMA before replying. Tests cover completed
  byte counts, pending peers, caller-buffer integrity, completed/unowned requests,
  repeated aborts and 32 request-reuse cycles with exactly one reply each.
  Short interrupt-disabled transitions protect request ownership. r17 controls
  fail both asynchronous/cancellation checks as expected.
- [ ] **Extend recovery beyond the injected fixture.** Test other DMA stop
  boundaries, disconnect/reselection, bus reset effects across active targets,
  broader sense errors and real-drive recovery. Define retry delays and handling
  of drives that reject SYNCHRONIZE CACHE. Verify physical cache flush/power-loss
  behavior and DMA coherency. Command/cache tests use reserved sectors 16–63;
  the separate active-DMA/cancellation fixture uses reserved sectors 64–81.
- [x] **Implement and emulator-test interrupt-driven completion.** Both native
  controllers now acknowledge/latch status in PORTS handlers and signal a
  sleeping worker. A separate 100-VBlank watchdog bounds lost-IRQ waits, and
  AbortIO wakes the worker immediately. Four r19 configurations pass 37 new
  checks each, including 24 ISR-cancellation/completion races, queued ISR abort,
  simultaneous cancellation/deadline readiness, stale callbacks, duplicate
  shared pulses, active flush cancellation and caller priorities +10/-5.
  All images are restored; old polling controls fail the masked-IRQ watchdog
  assertion as expected. Initialization and reset retain bounded polling.
- [x] **Configure per-unit read/write/flush deadlines.** r20 adds a versioned
  private GET/SET ABI, range 20–120000 ms, zero/default 2000 ms, with upward tick
  rounding using Exec VBlankFrequency. All fields validate before mutation;
  open handles share unit policy while other targets remain independent.
  Tests cover bounds, invalid buffers/version, cancelled queued configuration,
  separate command classes and a 120-frame read succeeding at 4000 ms.
- [x] **Broaden shared-interrupt storm and slow-completion tests.** Four r20
  configurations pass 63 checks each: 36 delayed status publications and
  54,756 scheduled shared pulses per run, with over 10,000 actual interrupts
  serviced by each +40/-40 chain observer. Tests cover 12 ISR cancellation
  races, priorities +10/-5, simultaneous cancellation/expiry, late callbacks,
  peer isolation and exact disk restoration. r20 also fixes late good status
  overriding an expired deadline when worker scheduling is delayed.
- [x] **Validate PAL/NTSC deadline timing in the emulator.** Six r21 runs pass
  252 checks across A3000 LUN 0/1 and A4000T MMU/non-MMU plus PAL controls.
  Tests count actual 50/60 Hz VBlanks and independently measure CIA EClock
  duration for 20/21/100/150/151/2000 ms. NTSC uses 2/2/6/9/10/120 ticks.
  The clock remains interrupt-serviced while controller completion is delayed;
  the initial CPU-PORTS-masking clock-test defect is preserved as diagnostic.
- [x] **Deliver persistent configuration and a user command.** SCSIPrefs in
  artifacts/prefs-r21 supports show/set/save/load and versioned per-unit files,
  with validation, merge/replacement and filesystem flush. Four configurations
  pass 204 checks across guest reset and a fresh emulator process using the same
  disk. Default-before-load, exact saved values, malformed/missing files,
  unavailable units, CRLF and failed-save preservation are checked. Installation
  instructions restore S:SCSI.prefs after DOS startup. Initial ROM boot uses defaults.
- [x] **Fix MMU-active A3000 warm reset and metadata persistence.** Patch 0021
  clears detected 030/040 translation/vector/cache state before ROM memory
  probing. The old r20 control faults; r21 resets and restores preferences on
  A3000 and A4000T MMU/non-MMU. Save and reboot stages request filesystem
  ACTION_FLUSH, not only device-cache synchronization, before reboot.
- [x] **Recover interrupted SCSIPrefs saves on emulated OFS.** r22 adds automatic
  load/save recovery and explicit `recover`, version-2 record count/checksum,
  valid-main/backup/sealed-temporary precedence, quarantine and idempotent cleanup.
  The first crash sweep exposed non-atomic OFS renames. Save now flushes a copied
  backup before copying replacement; recovery retains its source until main is
  durable. Replacement avoids rename-induced stale OFS directory entries.
  Both A3000 and A4000T pass 11 save boundaries and five recovery boundaries,
  including backup-only recovery, using real emulator SIGKILL and hash-linked
  fresh boots. Thirty-two recoveries, two edge-case runs and eight new-utility
  reset/restart regressions pass 692 completed checks; crash setup adds 204.
  Initial failed expectations/test diagnostics are preserved outside totals.
- [x] **Test first-save crashes and one-shot flush errors.** r23 covers all
  eleven save checkpoints without a previous snapshot on A3000/A4000T, each
  followed by production recovery/retry and another emulator process. Nine
  save/recovery volume barriers each pass simulated before-call/after-success
  failure and real one-shot native SCSI cache-flush error tests on both controllers.
  The 54 error cases verify preserved snapshots/policy, retries and fresh restarts.
  A real quarantine-flush failure exposed OFS writefailed state blocking restore;
  recovery now retries a source barrier before rename/create. Error messages name
  the failed phase. Eight production-utility reset/restart regressions also pass.
  Drive tests validate propagation/retry; preference sectors use normal backing
  I/O and physical failed-barrier durability is not established.
- [x] **Recover from disk-full and short writes.** r24 removes incomplete
  destinations before retry and preserves complete sources and quarantined files.
  A3000 and A4000T exercise real OFS exhaustion during saves and restoration and
  short writes in the temporary header and body, backup, main and recovery copies.
  Recovery also preserves all records when a short legacy copy ends at an otherwise
  valid record boundary. Each case checks the final settings in a fresh emulator.
- [ ] **Expand deadline timing and physical shared-interrupt validation.**
  Runtime-test very long/minimum timing boundaries, disrupted VBlank,
  sustained level-held storms and other real shared PORTS devices. Test arbitrary
  stale WD status during a different live command, physical IRQ routing and DMA
  coherency. Current slow fixture delays final status after normal data/backend
  work; slow byte delivery, arbitration and disconnect/reselection remain open.
- [ ] **Extend persistence failure coverage and define request-wide policy.**
  Inject persistent or transport cache-flush errors, filesystem metadata and
  block-write failures, and errors removing an incomplete destination. Test other
  filesystems, repeated interruptions with existing quarantine files, and physical
  power loss or torn sectors. Concurrent load/save/
  recovery on one file remains unsupported; add serialization before enabling it.
  Existing .bad collisions fail
  closed for manual inspection. Expand the 16-record/4096-byte format if needed.
  Define any total budget for
  queueing, multi-sector requests and all retries. The private ABI remains
  per-unit/per-attempt; saved files are loaded after DOS, not before discovery.
  Add standard-interface integration only after defining it. Validate reset
  stubs with relocated ROMs and accelerator MMUs separately.
- [x] **Define and produce physical ROM packages.** Added
  [package_physical_roms.py](tools/package_physical_roms.py) and generated 17
  physical EPROM/Flash images under
  `artifacts/universal-kickstart-r6/physical-roms/` with
  `physical-manifest.json`: 16-bit single-socket 27C400/27C800 (`16bit-single/`),
  32-bit dual-socket HI/LO (`32bit-dual/`), and CDTV 16-bit + 8-bit even/odd
  `U34`/`U35` (`cdtv/`), documenting byte-swap order, address mapping, and the
  A1000 256 KiB WCS limit (requires a 512 KiB/1 MiB adapter or ReKick).
  Stock 512 KiB single-bank images remain outside this 1 MiB universal target.
- [ ] **Validate real machines.** Start with A500 and A1200, then A3000,
  A4000/A4000T and CD32/CDTV. Verify cold/warm boot, RAM/cache/MMU behavior,
  native storage, audio and reset behavior. Emulator passes do not cover
  electrical timing or physical DMA coherency.
- [ ] **Finish A1000 delivery.** Implement and test the original
  bootstrap/WCS-loading path. The combined Kickstart passed direct loading in
  FS-UAE with 512 KiB Chip RAM and no Fast RAM, and with 8 MiB Fast RAM.

## P1 — Storage compatibility

- [ ] **Add nonzero NCR LUNs.** A4000T currently supports targets 0–6 at
  **LUN 0 only**. Use a backend with independent NCR LUN backing; verify
  discovery, distinct capacities/markers, write-all/read-all isolation,
  missing-LUN rejection and boot from a nonzero LUN alone.
- [x] **Expand WD target/LUN coverage.** Positive nonzero-LUN tests cover
  `0:0, 0:1, 2:3, 6:7` (`analysis/emulator/universal-kickstart-r6/a3000-multi-lun/`,
  30/30) and sparse targets/multiple LUNs per target `1:0, 1:2, 3:4, 5:6`
  ([guest_scsi_luns_sparse.c](tools/guest_scsi_luns_sparse.c),
  `analysis/emulator/r6-wd-sparse-luns-20261214/`, 30/30 on `universal-kickstart-r6`,
  verifying empty target `0:0` and missing intermediate LUN `1:1` rejection).
- [x] **Test simultaneous DOS volumes.** Added
  [prepare_native_disk.py](tools/prepare_native_disk.py) `--volume-name` /
  `--dos-name` / `--no-bootable`, [prepare_dos_multi_media.py](tools/prepare_dos_multi_media.py),
  and [guest_dos_multi.c](tools/guest_dos_multi.c) (`VOL0:`–`VOL3:`, `DH0`–`DH3`).
  Verified concurrent mounting, unique marker reads, simultaneous open/write/read
  isolation across all 4 DOS volumes (`24/24`, `guest_smoke_pass: True`) on
  `universal-kickstart-r6` under `analysis/emulator/r6-dos-multi-20261211/` for
  both A4000T NCR (`0,2,5,6`) and A3000 WD multi-LUN (`0@0,0@1,2@3,6@7`).
  Duplicate-name collision handling and cross-reboot persistence across all 4
  volumes remain untested.
- [ ] **Extend disk addressing and media support.** Current storage paths
  use 512-byte sectors and 32-bit byte offsets; NCR disks tested are 16–40 MiB.
  Define large-disk interfaces, test boundary arithmetic, and cover removable
  media and supported non-512-byte sector sizes.
- [ ] **Implement/test broader NCR protocol behavior.** Disconnect/reselection,
  synchronous negotiation and tagged queues are unsupported. Keep each feature
  separately gated until ordering, recovery and isolation tests pass.
- [ ] **Expand controller coverage.** A2000 expansion storage, A590/A2091,
  A4091 and accelerator controllers need dedicated implementation/validation.
  Test physical NCR revisions beyond the emulated revision 2. Do not infer
  support from a shared device name or chipset family.
- [ ] **Add generic SCSI passthrough where supported.** Define command,
  sense-data, direction, length and cancellation behavior and verify it with
  real guest utilities.

## P1 — Software and machine compatibility

- [x] **Run a paired FS-UAE game and demo suite.** The r1 Kickstart was tested
  against original ROMs in 43 launches covering nine titles.
  [Game and demo report](analysis/GAMES-AND-DEMOS.md).
- [x] **Fix the native display handoff for Alien Breed 3D.** The original
  CD32 disc reaches the manual-code screen on r2. A500 and CD32 pass raster
  DMA preservation and Copper-list handoff tests.
  [Game and demo results](analysis/GAMES-AND-DEMOS.md).
- [x] **Extend the Project X IPF comparison.** Both r3 and Kickstart 1.3
  reached level one and responded to movement and fire.
  [Gameplay captures](analysis/HARD-GAMES.md).
- [x] **Verify Hardwired through WHDLoad.** The A1200 test reached later demo
  scenes with the published installation.
- [x] **Verify Hardwired's native floppy swap.** On A500, swap disk 2 into
  DF0 and press the right mouse button. Both r3 and Kickstart 1.3 advanced.
  [Native playback and profile](analysis/HARD-DEMOS.md).
- [x] **Investigate Eon's boot requirements.** On stock A500 (512 KiB Chip +
  512 KiB Slow), r3 leaves 380,440 contiguous Slow bytes at boot vs 498,992
  on Kickstart 1.3, failing Eon's 400 KiB `AllocMem` (`FASTMEM REQUIRED`). On
  expanded profiles (A500+ 1 MiB Chip and A500 + 1 MiB Fast), both r3 and r5
  stall in the bootblock's LZ4 decruncher (`0x000250AA` / `0x0000405A`):
  `eon-bootblock.bin` gives `DoIO()`/`AllocMem()` only 128 bytes (`0x80`) of
  stack above its relocated `0x3a0`-byte block (`0x064`: `MOVEA.L A4,A7`),
  and AROS's 240–280-byte call stack overwrites the `0x3f4` size (`0x00006384`)
  with stack data (`0x8F500000` / `0x0BA80000`). [Demo results](analysis/HARD-DEMOS.md).
- [x] **Trace Desert Dream's later address error.** On A500+ 1 MiB Chip RAM,
  r5 reproduces r3's `Exception 3 (3973 ef2) at ef2`. Desert Dream's startup
  (`0x0007C864..0x0007C874`) subtracts `0x80000` from `ExecBase->MaxLocMem`
  (`+0x3e`) and `ExecBase->MaxExtMem` (`+0x4e`) into `$0104` and `$0100`.
  Kickstart 1.3 leaves `0x00080000` in both, whereas AROS leaves both `ExecBase`
  fields `0`, storing `0xFFF80000`. At the post-pyramid transition,
  `0x0004001A` (`MOVEA.L $0100,A0`) copies `0x8b00` longs from `0xFFF80000`
  (24-bit Kickstart ROM `0x00F80000`) into `0x00001532`, overwriting the
  Protracker module so the Level 6 replay routine (`0x00000EF0`) reads odd
  address `0x0000152B`. [Demo results](analysis/HARD-DEMOS.md).
- [x] **Test Alien Breed 3D beyond the code prompt.** Both r3 and the
  original CD32 ROM reached level one with matching graphics and CD
  music. [Gameplay and audio comparison](analysis/HARD-GAMES.md).
- [x] **Verify the direct-boot Archon floppy with genuine Kickstart 1.2.**
  Tested with `a500-33.180.rom` (SHA-256 `1d68ba18...921f`): `archon.adf`
  hits the exact same illegal instruction (`1246` at `0x00021214`, Guru
  `#00000004.00C01570`) on Kickstart 1.2, Kickstart 1.3, r3, and r5.
  Archon II's floppy stays at the stereo notice on Kickstart 1.2 and 1.3
  with zero exceptions, and raises an address error (`Exception 3`) on r3
  (`f84ff8`) and r5 (`1f0b4`). [Floppy and WHDLoad results](analysis/HARD-GAMES.md).
- [x] **Run real application and ABI suites.** Added [guest_abi.c](tools/guest_abi.c)
  and verified 20/20 checks (`AMIGAROM_GUEST_TEST_PASS`) on `universal-kickstart-r6`
  across `a500plus`, `a1200`, `a4000-mmu`, and `a4000-060` under
  `analysis/emulator/r6-abi-20261211-v2/`: Exec `AllocSignal`/`Signal`/`Wait`,
  semaphores, lists, `Cause()` software interrupt -> `Signal`, `timer.device`
  (`UNIT_MICROHZ` `TR_ADDREQUEST` + `GetSysTime`), DOS `ERROR_OBJECT_NOT_FOUND` /
  `ERROR_OBJECT_EXISTS` / `Examine` / `Info` / `CreateDir` / `DeleteFile`,
  `utility.library` `Stricmp`, and Intuition/GadTools `OpenScreenTags`,
  `OpenWindowTags`, `RectFill`, `CreateMenusA`, `LayoutMenusA`, and `SetMenuStrip`.
- [x] **Fix the Deluxe Paint V and DPlayer failures.** r4 returned to the shell
  after cancelling Deluxe Paint and completed a draw, save, clear and reopen
  cycle with a 640×256 ILBM. DPlayer played the bundled animation and exited
  to a responsive shell with the rebuilt AROS disk libraries.
  [Application compatibility report](analysis/APPLICATION-COMPATIBILITY.md).
- [x] **Verify the Deluxe Paint V requester workflow after mouse drawing.**
  r5 survived the repeated bitmap operation and drew with the mouse. Save
  and Load Picture preserved the ILBM after a canvas clear. DPlayer playback
  and return to the shell also passed on r5. An original Kickstart 3.1
  control completed the same draw, requester save, clear and requester
  reopen cycle (141 stroke pixels, exact canvas match).
  [Application compatibility report](analysis/APPLICATION-COMPATIBILITY.md).
- [x] **Compare Save Picture activation over the canvas with original Kickstart.**
  Right Amiga+S over the canvas hides the toolbar and shows a busy pointer on
  both Kickstart 3.1 and r5, and Escape restores it. This is not an r5
  regression. The requester opens from the title area on both ROMs.
- [x] **Identify why Deluxe Paint's Save Picture shortcut misbehaves over the
  canvas.** Paired debugger traces (`dpaint-r5-canvas-save-trace`,
  `dpaint-ks31-canvas-save-trace`), `dpaint.asm`, and `rom/intuition/inputhandler.c`
  show DPaint sets `WFLG_RMBTRAP` over the canvas (`0x53f56`) and clears it
  over the title bar (`0x53f4a`). With `WFLG_RMBTRAP` set, Intuition delivers
  Right Amiga+S as `IDCMP_RAWKEY` instead of `IDCMP_MENUPICK`, and DPaint's
  rawkey lookup (`0x172fc`) falls back (`0x173ac`) to `(0x53, 0)` = Show Page
  (`0x2e330`), which hides the toolbar (`0x2eeae`), sets the pointer (`0x31f02`),
  and waits until click or Escape.
- [x] **Repeat the Deluxe Paint requester round trip on other CPUs.** Added
  r5 requester round-trip controls on A4000/68030 (`dpaint-r5-68030-keymouse`,
  `5,166`-byte ILBM, 136 non-zero pixels) and A1200/68020
  (`dpaint-r5-68020-keymouse3`, `5,266`-byte ILBM, 161 non-zero pixels) using
  the keyboard-driven pointer. Both verified pixel-exact `cleared == blank` and
  `reopened == saved` matches on crop `560x400+30+95` with zero guest failure
  strings (`xdotool` relative motion without button-focus failed on 68020/68030
  just as on Kickstart 3.1).
- [x] **Broaden CPU/accelerator configurations.** Added `a500-010` (`68010`),
  `a1200-020` (`68020`), `a1200-030` (`68030`+MMU), `a4000-060` (`68060`+FPU+MMU+Z3),
  `a4000-060-nommu` (`68060`+FPU+Z3), and `a4000-z3` (`68040`+Z2+Z3) to
  [emulator_smoke.py](tools/emulator_smoke.py), recorded `actual_autoconfig_cards`
  and `actual_memory_banks` from FS-UAE's post-autoconfig memory map, and added
  [guest_cpu_accel.c](tools/guest_cpu_accel.c) (Exec `MemList`, `CacheControl`
  `EnableI`/`EnableD` transitions, `CacheClearE`/`CacheClearU` code modification,
  and FPU arithmetic) plus multi-reset support in [guest_reboot.c](tools/guest_reboot.c).
  All 8 Universal Kickstart r5 runs (including 3x consecutive `ColdReboot()` resets
  on `a1200-030` and `a4000-060`) passed `GuestSmoke` (22/22) and `GuestCpuAccel`
  (`3/3`–`6/6`) under `analysis/emulator/cpu-accel-r5-20261209/`.
- [x] **Test peripherals explicitly.** Added [guest_peripherals.c](tools/guest_peripherals.c)
  and ran it on `universal-kickstart-r6` across `a1200` (with `--capture-audio`),
  `a600`, `a4000-mmu`, and `a500plus` under `analysis/emulator/r6-peripherals-20261211-v2/`.
  All 4 profiles passed 14/14 checks (`AMIGAROM_GUEST_TEST_PASS`):
  `keyboard.device` (`KBD_READMATRIX`), `gameport.device` unit 0 (`GPD_ASKCTYPE`)
  and unit 1 (`GPD_ASKCTYPE`/`GPD_SETCTYPE` `ABSJOYSTICK`), PAL HIRES `640x256`
  and PAL LORES `320x256` `OpenScreen`, `audio.device` (`CMD_WRITE` Paula
  playback; `a1200/audio.wav`: `channels=2 rate=48000 total_samples=1963008 nonzero=555695 peak=4047`),
  and `battclock.resource` (`ReadBattClock`). Observed gaps recorded as `INFO`:
  `serial.device` and `parallel.device` are absent from the ROM and `AROS/Devs/`
  (AROS builds only `Devs/Drivers/serial.hidd` and `Devs/Drivers/parallel.hidd`),
  and `OpenResource("card.resource")` returns `NULL` on `a600`/`a1200` without
  an inserted PCMCIA card.

## P2 — CD32/CDTV and optical media

- [x] **Protect replacement floppies from stale requests.** A500, A500+ and
  A1200 pass generation checks, notification delivery and byte-for-byte
  replacement image verification. [Disc operation tests](analysis/DISC-OPERATIONS.md).
- [x] **Complete audio requests on CD eject.** CD32 and CDTV pass active
  eject, stale file handle rejection and change-listener cancellation.
  [Disc operation tests](analysis/DISC-OPERATIONS.md).
- [x] **Retest reinsertion with an open file handle.** CD32 with the Akiko
  cache patch and CDTV on stock FS-UAE pass the A → B → A sequence.
  [Disc operation tests](analysis/DISC-OPERATIONS.md).
- [ ] **Stress disc changes during data reads.** Test removal during DMA
  and shorter swap intervals. Measure recovery while files are open.
- [ ] **Extend and harden CDFS.** Establish requirements for Joliet,
  multi-session, Rock Ridge continuation/symlink handling and HFS. Test malformed
  records, boundary cases and memory use before enabling additional formats.
- [ ] **Expand CD audio tests.** Cover MSF/LSN boundaries, attenuation/fades,
  analogue output and error recovery. Current measured coverage is digital
  stereo playback, pause/resume, abort and natural completion.
- [ ] **Validate platform-specific features.** CD32 NVRAM, CD+G, MPEG/FMV,
  CDTV/A570 behavior, player interfaces and coexistence with extension firmware
  remain outside the accepted matrix. Define required features before adding
  them to the universal-ROM compatibility claim.

## P2 — Reproducibility and release readiness

- [x] **Unify test execution and reporting.** Updated
  [run_classic_matrix.py](tools/run_classic_matrix.py) to require `--output`,
  default `--artifacts` to `artifacts/universal-kickstart-r6` with automatic
  combined-ROM detection, add `--cases` filtering, include the broadened
  CPU/accelerator profiles, record `cpu_accel_pass` and `actual_memory_banks`,
  and reject emulator faults via `check_emulator_faults`. Verified `a500-010`
  and `a4000t-ncr` on `r6` under `analysis/emulator/r6-unified-smoke-20261211/`.
- [x] **Add clean-build regression automation.** Added
  [clean_build_regression.py](tools/clean_build_regression.py) to validate the
  pinned AROS revision and `patches/` (`aros_patches.py`), run the guest smoke
  and CPU/accel suite, and reject emulator faults (`Exception 3`, `CPU halted`,
  `Software Failure`, `Bus Error`, and non-probe `Illegal instruction`). Passed
  `5/5` (`a500-stock`, `a500plus-stock`, `a1200`, `a4000-mmu`, `a4000-060`) on
  `universal-kickstart-r6` under `analysis/emulator/r6-regression-20261211/`.
- [x] **Make builds reproducible.** Exported `SOURCE_DATE_EPOCH` (default
  `1700000000`), `ZERO_AR_DATE=1`, and `TZ=UTC` in
  [build_aros.sh](tools/build_aros.sh) and verified that touching and
  recompiling `arch/m68k-amiga/boot/start.c` reproduces identical SHA-256
  hashes for `aros-amiga-m68k-rom.bin` (`49aaa03f...6650`) and
  `aros-amiga-m68k-ext.bin` (`27247693...d21c1`).
- [x] **Complete linked-component license/provenance inventory.** Added
  [inventory_licenses.py](tools/inventory_licenses.py) and generated
  `artifacts/universal-kickstart-r6/LICENSE-INVENTORY.json` (70 residents, 194
  linked objects from `aros-amiga-m68k-reloc.elf.map`, `cdvdfs_excluded=True`,
  and verified `AROS-LICENSE.txt`, `CDFS-NOTICE.txt`, and `NCR-NOTICE.txt`).
- [ ] **Investigate the exact A600 allocation failure.** The r15 startup
  regression was resolved by reducing the permanent NCR base from 462 to
  88 bytes; r18 reduces it further to 46 bytes by replacing the unused semaphore
  with a controller-only queue pointer. On `universal-kickstart-r6` `a600-stock`
  (1 MiB Chip RAM, 0 Fast RAM), `AvailMem(MEMF_CHIP)` measures `794,360` bytes
  (`0x000c1ef8`) and `AvailMem(MEMF_CHIP | MEMF_LARGEST)` measures `787,792` bytes
  (`0x000c0550`). The historical r15 failed allocation was not traced.

## Recommended next milestone

Extend physical/shared-interrupt validation, persistence cleanup failure tests,
other DMA boundaries and accelerator reset coverage. Then extend NCR LUN support and
simultaneous DOS-volume tests. Begin physical ROM
packaging and A500/A1200 hardware validation alongside those software tasks.

Every accepted milestone should retain exact ROM/emulator hashes, input media
identities, guest results and stated limits, and rerun affected classic profiles.
