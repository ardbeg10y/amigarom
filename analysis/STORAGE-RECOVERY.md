# Storage cache flushing and error recovery

**Historical r17 milestone.** The [r18 active-DMA and cancellation report](DMA-CANCELLATION.md) describes the current build and supersedes the cancellation/active-DMA limits below.

Validated 17 November 2026 on **r17**: **32 positive emulator runs, 937 guest checks**, with no failures. This includes four native storage fault runs (224 checks), the complete classic matrix (23 runs / 533 checks), and native NCR boot/multi-target regressions (5 runs / 180 checks). CD32/CDTV stereo tones and pause silence are measured again. Two expected-negative r16 controls pass 16 guest checks but correctly fail the host durability requirement; they are excluded from positive totals.

Current ROMs: [general manifest](../artifacts/storage-r17/build-manifest.json), [CDTV manifest](../artifacts/storage-r17/cdtv/build-manifest.json). [Machine-readable results](emulator/storage-recovery.json) retain exact inputs, configurations, captures and host checks. The [earlier NCR report](A4000T-NATIVE-SCSI.md) retains r16 evidence.

## Driver fixes

Both native devices now translate CMD_UPDATE into whole-medium SYNCHRONIZE CACHE(10), opcode 35, with IMMED clear, and return its actual error. A successful flush has zero io_Actual. This replaces the prior no-op implementation.

CHECK CONDITION triggers REQUEST SENSE. Unit Attention and becoming-ready sense (key 2, ASC 04, ASCQ 01) permit at most three total attempts. Permanent errors are returned immediately. REQUEST SENSE uses the same DMA buffer, so the pending write prefix is saved and restored before a retry; complete write-payload comparisons cover this case.

Selection, phase, incomplete-transfer, reset-status and timeout errors return to the caller after bounded controller recovery. WD stops DMA and resets the controller; NCR issues hardware ABRT, drains status and resets/reconfigures the controller. Transport writes are not automatically replayed. WD also checks residual transfer counts before accepting a successful status. The drivers report only completed sectors and never copy a failed sector from the DMA bounce buffer to the caller. See [AROS patch 0017](../patches/0017-storage-flush-recovery.patch).

The emulator previously had a no-op NCR cancellation callback. Its ABRT path now cancels current/queued controller requests before reset. This fix and the opt-in fixture are separate from the ROM source: [emulator patch 0003](../emulator-patches/0003-storage-fault-cache-tests.patch), [additional fault cases](../emulator-patches/0004-storage-retry-exhaustion.patch). The original emulator binary and all r16 evidence remain unchanged.

## Fault and durability results

| Native case | Guest checks | Host result | Evidence |
|---|---:|---|---|
| ncr-nommu | 56/56 | Flushed data persists; unflushed data is lost; peer unchanged | [run](emulator/storage-r17-faults/ncr-nommu/run.json) |
| ncr | 56/56 | Flushed data persists; unflushed data is lost; peer unchanged | [run](emulator/storage-r17-faults/ncr/run.json) |
| wd | 56/56 | Flushed data persists; unflushed data is lost; peer unchanged | [run](emulator/storage-r17-faults/wd/run.json) |
| wd-lun1 | 56/56 | Flushed data persists; unflushed data is lost; peer unchanged | [run](emulator/storage-r17-faults/wd-lun1/run.json) |

A3000 tests cover target 0 at LUN 0 and independently backed LUN 1 (guest unit 10). A4000T tests cover target 0 at LUN 0 with and without the 68040 MMU. Each run has a separate target-2 peer. Native RDB boot is used with the UAE boot ROM disabled.

| Injected condition | Required result, verified on all four runs |
|---|---|
| Selection timeout, phase mismatch, short read, controller reset status, silent timeout | Correct error; zero completed bytes; unchanged caller buffer; successful next read |
| One-shot Unit Attention / becoming-ready | REQUEST SENSE followed by successful bounded retry |
| Persistent Unit Attention / becoming-ready | Exactly three failed command attempts, then error; next read succeeds |
| Permanent medium errors | No retry; correct error and completed-prefix byte count |
| Unit Attention on write | Retry succeeds with all 512 payload bytes preserved |
| Phase / timeout on write | No automatic replay; injected pre-data failure leaves media unchanged |
| Failure on second sector of a three-sector request | io_Actual = 512; later read-buffer bytes untouched; completed write prefix readable |
| Flush failure | Error propagated; dirty data remains readable; subsequent explicit flush succeeds |

The fixture acknowledges writes to reserved sectors 16-63 into a volatile overlay. The guest writes a known pattern to sector 16, flushes it, exercises errors and restores scratch sectors. It then writes sector 63 without flushing and signals the host, which kills the emulator before process/DOS shutdown. Whole-image host comparison requires sector 16 to contain the flushed pattern, sector 63 to retain its original zeros, every other sector to match the input, and the entire peer image to remain unchanged. LUN-1 runs also require the target-0/LUN-0 boot image to remain unchanged. Trace validation checks each injection count, per-LUN identity, independent peer flush and hardware reset/ABRT after transport failures.

Two old-r16 controls use the identical final backend and a minimal eight-check workload. Their CMD_UPDATE reports success to the guest, but no SYNCHRONIZE CACHE reaches the backend and sector 16 is still zero after the cut. The host durability assertion therefore fails as expected. This demonstrates that guest success alone cannot pass this milestone.

| Expected-negative control | Guest checks | Host durability | Evidence |
|---|---:|---|---|
| negative-wd-r16 | 8/8 | Expected failure: acknowledged flush did not persist | [run](emulator/storage-r17-faults/negative-wd-r16/run.json) |
| negative-ncr-r16 | 8/8 | Expected failure: acknowledged flush did not persist | [run](emulator/storage-r17-faults/negative-ncr-r16/run.json) |

## Complete regression matrix on the same r17 ROM

| Case | Checks | Evidence |
|---|---:|---|
| a500-stock | 22/22 | [run](emulator/storage-r17-classic/a500-stock/run.json) |
| a500-expanded | 22/22 | [run](emulator/storage-r17-classic/a500-expanded/run.json) |
| a500plus-stock | 22/22 | [run](emulator/storage-r17-classic/a500plus-stock/run.json) |
| a500plus | 22/22 | [run](emulator/storage-r17-classic/a500plus/run.json) |
| a1000-expanded | 22/22 | [run](emulator/storage-r17-classic/a1000-expanded/run.json) |
| a2000 | 22/22 | [run](emulator/storage-r17-classic/a2000/run.json) |
| a500-reboot | 22/22 | [run](emulator/storage-r17-classic/a500-reboot/run.json) |
| a600-stock | 22/22 | [run](emulator/storage-r17-classic/a600-stock/run.json) |
| a600 | 22/22 | [run](emulator/storage-r17-classic/a600/run.json) |
| a1200 | 22/22 | [run](emulator/storage-r17-classic/a1200/run.json) |
| a4000 | 22/22 | [run](emulator/storage-r17-classic/a4000/run.json) |
| a4000-mmu | 22/22 | [run](emulator/storage-r17-classic/a4000-mmu/run.json) |
| a4000t | 22/22 | [run](emulator/storage-r17-classic/a4000t/run.json) |
| a3000 | 22/22 | [run](emulator/storage-r17-classic/a3000/run.json) |
| cd32 | 23/23 | [run](emulator/storage-r17-classic/cd32/run.json) |
| cdtv-stock | 23/23 | [run](emulator/storage-r17-classic/cdtv-stock/run.json) |
| cdtv-expanded | 23/23 | [run](emulator/storage-r17-classic/cdtv-expanded/run.json) |
| cd32-filesystem | 29/29 | [run](emulator/storage-r17-classic/cd32-filesystem/run.json) |
| cd32-audio | 23/23 | [run](emulator/storage-r17-classic/cd32-audio/run.json) |
| cdtv-stock-filesystem | 29/29 | [run](emulator/storage-r17-classic/cdtv-stock-filesystem/run.json) |
| cdtv-stock-audio | 23/23 | [run](emulator/storage-r17-classic/cdtv-stock-audio/run.json) |
| a3000-multi-lun | 30/30 | [run](emulator/storage-r17-classic/a3000-multi-lun/run.json) |
| a3000-lun7-boot | 22/22 | [run](emulator/storage-r17-classic/a3000-lun7-boot/run.json) |
| storage-ncr-boot | 22/22 | [run](emulator/storage-ncr-boot/run.json) |
| storage-ncr-boot-nommu | 22/22 | [run](emulator/storage-ncr-boot-nommu/run.json) |
| storage-ncr-id6 | 22/22 | [run](emulator/storage-ncr-id6/run.json) |
| storage-ncr-multi | 57/57 | [run](emulator/storage-ncr-multi/run.json) |
| storage-ncr-multi-nommu | 57/57 | [run](emulator/storage-ncr-multi-nommu/run.json) |

The sweep includes stock/expanded A500/A500+/A600, expanded direct-ROM A1000, A2000, A1200, A3000, A4000, A4000T and CD32/CDTV. It repeats guest reboot, native boot transports, CDFS and optical media replacement, measured CD audio, WD multi-LUN isolation/LUN-7-only boot, NCR target-6-only boot and four-target isolation with/without the MMU. NCR multi-target images must match their complete original hashes after restoration. The fixture is explicitly disabled for all 28 regression runs.

## Identity and reproduction

AROS base `656d2825b63dce8e3acca5e139197864169dc209` plus patches 0001..0017. Source changes retain APL 1.1 notices. FS-UAE base `4ae7ddaec50b567ed80d71ffbff067cb58e945a3` plus emulator patches 0001..0004; its GPL/LGPL notices are preserved. [Engine manifest](emulator/emulator-storage-build.json), [fixture identities](storage-recovery-media.json), [guest source](../tools/guest_storage_recovery.c).

- General main: `1577654fe5d5519d706a93d3696c0e7f9d7d1101cbc1dbe768e42570f0c3730d`.
- General extension: `cf58927fe7e5449dec2b2c30edbbb0ab77dbc1a6f9ccdafb6ba54f2c767a506e`.
- CDTV main: `100739313a39e7ed42d9c2cc109c04ed7e1cb1c2935ff99ee139eca49e0a60c7`.
- CDTV extension: `f4ef91b86b3b4cbffb0f38b3aac6a2fd1bf973a10e78563251794ed9a6cf986a`.
- Test emulator: `bc7475519f534f5550601ce051a09e9e3bd53d18c4c63dd02bd05a3befb46a95`.

Build with tools/build_aros.sh, record to artifacts/storage-r17/ using tools/record_aros_build.py, and link the CDTV variant with AROS_CDTV_OUTPUT_DIR set to artifacts/storage-r17/cdtv. Build the separately pinned test engine with tools/build_fs_uae.sh. Prepare fresh reserved-sector fixtures with tools/prepare_recovery_media.py. The following commands use WSL; choose fresh output directories for reruns.

```powershell
wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_storage_recovery.py --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/storage-fresh
wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_classic_matrix.py --artifacts /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/storage-r17 --emulator /home/jsopanen/.cache/amigarom/fs-uae-storage-source/fs-uae --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/storage-classic-fresh
wsl -d Ubuntu -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/write_storage_recovery_report.py
```

The report validator reads the accepted milestone directories named in its source. For new evidence directories, update those inputs before validating. Native NCR command configurations are retained in each run.json; a combined configurable runner remains TODO. Diagnostic first attempts and old test engines are excluded from accepted totals.

## Remaining limits

- Emulator evidence only. No physical A3000/A4000T or real-drive power-loss, DMA coherency or timing validation.
- The opt-in Linux/WSL fixture caches only reserved sectors 16-63; ordinary filesystem sectors use unchanged upstream I/O. SYNCHRONIZE CACHE writes dirty fixture sectors and calls host fsync. SIGKILL simulates loss of that volatile cache; it does not simulate physical disk firmware or all host power-loss behavior.
- Selection, phase, reset-status, silent timeout and write failures are injected at native controller command processing before data transfer. The short read really transfers 256 of 512 bytes. Failures during ongoing DMA, disconnect/reselection and real-drive recovery remain untested.
- Transient sense handling is limited to three immediate attempts for Unit Attention or becoming-ready (02/04/01). Real-time backoff, unsupported SYNCHRONIZE CACHE capability handling and a wider sense/error matrix remain open.
- Transport failures reset the controller and are returned without automatic write replay. A real failed write can have an uncertain committed state. Completed-prefix byte counts are validated for the injected sector failures.
- Recovery uses the NCR hardware ABRT command, but Amiga AbortIO request cancellation remains unimplemented. Completion is still polling, not interrupt-driven.
- NCR remains asynchronous, targets 0-6 at LUN 0 only, one command at a time, 512-byte sectors and 32-bit byte offsets. WD fault tests cover target 0 LUN 0/1 plus isolation peer target 2 LUN 0; earlier independent LUN 1/3/7 checks are repeated in the classic matrix.
- Two 512 KiB banks are required; CDTV has a separately linked extension. Physical socket packages, original A1000 bootstrap/WCS loading, broad application compatibility and reproducible build dates remain unfinished.

## Protocol reference

[T10 SBC-3 SYNCHRONIZE CACHE proposal](https://t10.org/ftp/t10/document.05/05-344r0.pdf) describes opcode 35 and synchronous versus IMMED behavior. Actual physical-drive support is not inferred from the emulator tests.
