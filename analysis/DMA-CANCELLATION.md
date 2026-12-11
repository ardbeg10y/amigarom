# Active DMA recovery and request cancellation

**Historical r18 milestone.** The [r19 interrupt-completion report](STORAGE-INTERRUPTS.md) supersedes the polling and interrupt-test limits below.

Validated **18 November 2026, r18**: **36 positive emulator runs / 1,161 guest checks**, all passing. Four new DMA/cancellation runs pass 224 checks. The same final ROM also repeats the 937-check classic/native/cache-flush milestone. CD32/CDTV stereo tones and pause silence are measured again.

Four expected-negative controls are excluded from positive totals: two r17 controls expose synchronous SendIO and unimplemented AbortIO (four expected failed checks), and two r16 controls expose no-op flush durability despite guest success. All controls use the identical final emulator binary.

Current banks: [general manifest](../artifacts/cancel-r18/build-manifest.json) and [CDTV manifest](../artifacts/cancel-r18/cdtv/build-manifest.json). [Machine-readable compatibility](emulator/dma-cancellation.json) includes all configurations, exact hashes, host comparisons and traces. The [TODO list](../TODO.md) distinguishes this completed emulator work from remaining interrupts/protocol/hardware work.

## Request ownership and cancellation

Previously BeginIO performed an entire polled native transfer in the caller. SendIO could therefore block until a timeout, leaving no useful opportunity for the same caller to cancel. AbortIO returned IOERR_NOCMD.

Both drivers now own a FIFO queue and a priority-0 worker with an 8 KiB stack, created only after native controller detection. BeginIO clears IOF_QUICK, marks the message pending and enqueues it. The worker alone touches controller registers and the shared DMA buffer. Short interrupt-disabled sections protect queue removal, active assignment and final reply on uniprocessor m68k. The permanent NCR device base shrinks from 88 to 46 bytes; non-NCR models allocate no worker or queue.

Queued AbortIO removes only the matching owned request and replies once with IOERR_ABORTED and zero io_Actual. Active AbortIO sets a cancellation flag. The worker observes it while polling, stops/resets the controller (including hardware ABRT on NCR), preserves completed-sector counts and replies only after recovery. A failed or cancelled read sector is never copied to the caller. Completed/unowned requests are left unchanged. Clients still call WaitIO before reusing a request. See [AROS patch 0018](../patches/0018-storage-worker-cancellation.patch) and the [guest test source](../tools/guest_dma_cancel.c).

The final ownership change uses Disable/Enable rather than task-only Forbid/Permit, closing the handoff window for interrupt callers. First task-only pilot banks and traces remain under artifacts/cancel-r18-first and emulator/dma-first-*, and are excluded from these totals. The interrupted first classic sweep is also excluded. An overloaded concurrent launch exposed a 15-second serial-start deadline and a live-log read failure in the host runner; it now permits 60 seconds for startup, measures observation time after display readiness, receives the power-cut marker directly from the collector, and forcibly cleans up stalled launches. Failed/incomplete *-dma-final and *-flush-final attempts remain diagnostic only; accepted fault cases use the *-verified directories. Every accepted final run uses the final extension-bank hash below.

## Tests during real DMA

| Case | Checks | Coverage | Evidence |
|---|---:|---|---|
| A3000 target 0 / LUN 0 | 56/56 | Read/write recovery, cancellation and target-2 isolation | [run](emulator/cancel-r18-dma-verified/wd/run.json) |
| A3000 target 0 / LUN 1 | 56/56 | Read/write recovery, cancellation and target-2 isolation | [run](emulator/cancel-r18-dma-verified/wd-lun1/run.json) |
| A4000T / MMU | 56/56 | Read/write recovery, cancellation and target-2 isolation | [run](emulator/cancel-r18-dma-verified/ncr/run.json) |
| A4000T / no MMU | 56/56 | Read/write recovery, cancellation and target-2 isolation | [run](emulator/cancel-r18-dma-verified/ncr-nommu/run.json) |

Each case injects ten failures after 256 bytes actually cross the native DMA path. WD stops after byte-wise DMA with transfer count 256 remaining. NCR stops its active SCRIPTS request after a 256-byte memory transfer, with DBC=256 and an outstanding request still owned by the controller. Four phase errors and six silent stalls cover reads/writes, standalone sectors and second sectors of larger requests. [Emulator patch 0005](../emulator-patches/0005-active-dma-faults.patch) is opt-in through AMIGAROM_DMA_TEST; it supplies no guest trap or result override.

| Scenario | Verified behavior |
|---|---|
| Phase error / timeout during read and write | Correct error, completed-byte count, unchanged caller data, next healthy command and no automatic write replay |
| Error on second sector | io_Actual=512; completed prefix retained; failed/later read suffix untouched; partial write not committed |
| Queued abort before worker starts | Immediate aborted reply; zero bytes; caller buffer untouched |
| Active read / write abort after DMA prefix | IOERR_ABORTED; DMA request released before reply; no partial read published or partial write committed |
| Active multi-sector abort | Completed prefix remains valid; io_Actual=512; incomplete and later sectors untouched |
| Another target queued behind cancelled command | Target-2 peer completes correctly after recovery |
| Abort after completion / unowned request | No mutation and no extra reply |
| 32 queued reuse cycles and repeated aborts | Exactly one aborted reply per request; no stale messages |

Host verification requires all primary, boot-LUN and peer image hashes to match their complete original images after scratch restoration. Trace validation requires exactly ten post-DMA stops and ten matching release events per positive run, always on the correct image/LUN, with 256-byte hardware residuals. NCR release events execute through the real outstanding-request cancellation callback. A subsequent native command must succeed; no stopped request is left pending at the next injection.

## Regression and negative controls

| Group | Positive runs | Guest checks |
|---|---:|---:|
| Active DMA recovery and request cancellation | 4 | 224 |
| Cache flush, command-stage errors and simulated power cuts | 4 | 224 |
| Native NCR boot and four-target isolation | 5 | 180 |
| Complete classic matrix, A500 through A4000T plus CD32/CDTV | 23 | 533 |
| Total | **36** | **1,161** |

The classic matrix retains stock-memory A500/A500+/A600, expanded A1000 direct-ROM loading, native boot transports, guest reboot, CDFS/media change, measured stereo/pause audio and WD multi-LUN/LUN-7-only boot. NCR repeats target-0 boot with/without the MMU, target-6-only boot and isolation across targets 0/2/5/6. Both fixture flags are explicitly disabled in all 28 ordinary regressions. Flush tests retain the r17 host proof of flushed persistence, unflushed loss and peer isolation.

| Expected-negative case | Result | Evidence |
|---|---|---|
| negative-wd-r16 | 8 guest checks pass; host flush durability fails as expected | [run](emulator/cancel-r18-flush-verified/negative-wd-r16/run.json) |
| negative-ncr-r16 | 8 guest checks pass; host flush durability fails as expected | [run](emulator/cancel-r18-flush-verified/negative-ncr-r16/run.json) |
| negative-wd-r17 | 4 setup checks pass; 2 asynchronous/cancellation checks fail as expected | [run](emulator/cancel-r18-dma-verified/negative-wd-r17/run.json) |
| negative-ncr-r17 | 4 setup checks pass; 2 asynchronous/cancellation checks fail as expected | [run](emulator/cancel-r18-dma-verified/negative-ncr-r17/run.json) |

| Final positive case | Checks | Evidence |
|---|---:|---|
| a500-stock | 22 | [run](emulator/cancel-r18-classic-final/a500-stock/run.json) |
| a500-expanded | 22 | [run](emulator/cancel-r18-classic-final/a500-expanded/run.json) |
| a500plus-stock | 22 | [run](emulator/cancel-r18-classic-final/a500plus-stock/run.json) |
| a500plus | 22 | [run](emulator/cancel-r18-classic-final/a500plus/run.json) |
| a1000-expanded | 22 | [run](emulator/cancel-r18-classic-final/a1000-expanded/run.json) |
| a2000 | 22 | [run](emulator/cancel-r18-classic-final/a2000/run.json) |
| a500-reboot | 22 | [run](emulator/cancel-r18-classic-final/a500-reboot/run.json) |
| a600-stock | 22 | [run](emulator/cancel-r18-classic-final/a600-stock/run.json) |
| a600 | 22 | [run](emulator/cancel-r18-classic-final/a600/run.json) |
| a1200 | 22 | [run](emulator/cancel-r18-classic-final/a1200/run.json) |
| a4000 | 22 | [run](emulator/cancel-r18-classic-final/a4000/run.json) |
| a4000-mmu | 22 | [run](emulator/cancel-r18-classic-final/a4000-mmu/run.json) |
| a4000t | 22 | [run](emulator/cancel-r18-classic-final/a4000t/run.json) |
| a3000 | 22 | [run](emulator/cancel-r18-classic-final/a3000/run.json) |
| cd32 | 23 | [run](emulator/cancel-r18-classic-final/cd32/run.json) |
| cdtv-stock | 23 | [run](emulator/cancel-r18-classic-final/cdtv-stock/run.json) |
| cdtv-expanded | 23 | [run](emulator/cancel-r18-classic-final/cdtv-expanded/run.json) |
| cd32-filesystem | 29 | [run](emulator/cancel-r18-classic-final/cd32-filesystem/run.json) |
| cd32-audio | 23 | [run](emulator/cancel-r18-classic-final/cd32-audio/run.json) |
| cdtv-stock-filesystem | 29 | [run](emulator/cancel-r18-classic-final/cdtv-stock-filesystem/run.json) |
| cdtv-stock-audio | 23 | [run](emulator/cancel-r18-classic-final/cdtv-stock-audio/run.json) |
| a3000-multi-lun | 30 | [run](emulator/cancel-r18-classic-final/a3000-multi-lun/run.json) |
| a3000-lun7-boot | 22 | [run](emulator/cancel-r18-classic-final/a3000-lun7-boot/run.json) |
| cancel-final-ncr-boot | 22 | [run](emulator/cancel-final-ncr-boot/run.json) |
| cancel-final-ncr-boot-nommu | 22 | [run](emulator/cancel-final-ncr-boot-nommu/run.json) |
| cancel-final-ncr-id6 | 22 | [run](emulator/cancel-final-ncr-id6/run.json) |
| cancel-verified-ncr-multi | 57 | [run](emulator/cancel-verified-ncr-multi/run.json) |
| cancel-final-ncr-multi-nommu | 57 | [run](emulator/cancel-final-ncr-multi-nommu/run.json) |
| wd | 56 | [run](emulator/cancel-r18-flush-verified/wd/run.json) |
| wd-lun1 | 56 | [run](emulator/cancel-r18-flush-verified/wd-lun1/run.json) |
| ncr-nommu | 56 | [run](emulator/cancel-r18-flush-verified/ncr-nommu/run.json) |
| ncr | 56 | [run](emulator/cancel-r18-flush-verified/ncr/run.json) |
| wd | 56 | [run](emulator/cancel-r18-dma-verified/wd/run.json) |
| wd-lun1 | 56 | [run](emulator/cancel-r18-dma-verified/wd-lun1/run.json) |
| ncr | 56 | [run](emulator/cancel-r18-dma-verified/ncr/run.json) |
| ncr-nommu | 56 | [run](emulator/cancel-r18-dma-verified/ncr-nommu/run.json) |

## Build identity and reproduction

Pinned AROS `656d2825b63dce8e3acca5e139197864169dc209` plus patches 0001..0018; APL 1.1 changes. FS-UAE `4ae7ddaec50b567ed80d71ffbff067cb58e945a3` plus separate emulator patches 0001..0005, preserving GPL/LGPL notices. [Engine manifest](emulator/emulator-cancel-build.json), [DMA fixtures](dma-cancel-media.json), [flush fixtures](storage-recovery-media.json).

- general main: `a95ed95f01a0b09c1c8e5b9991d5aadbfee63d1544816fca1b079ab0a438d449`.
- general extension: `7d846e6260b6e983e49b5e609df89590639f8a3a8786c52ec31128a403a24f56`.
- cdtv main: `2ff109256300b418c578b40fb919679a37a7043313030f720ee69d203ac39740`.
- cdtv extension: `0c595dd3eba053723706ff069a0d7adc5471731712d94a0e6a531e68f703257d`.
- Emulator: `8dcc3869b2ee68250f1b319d31adf31066c940ab7e816292acae55bf4a1c42aa`.

Build with tools/build_aros.sh using the recorded source/configure settings, record to artifacts/cancel-r18, and link the CDTV extension with tools/link_cdtv_variant.sh and AROS_CDTV_OUTPUT_DIR set accordingly. Build the separate emulator using tools/build_fs_uae.sh. Prepare fresh media with tools/prepare_dma_media.py and retain the existing flush/NCR fixtures. Use fresh output directories for reruns.

```powershell
wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_dma_matrix.py --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/cancel-r18-dma-verified
wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_storage_recovery.py --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/cancel-r18-flush-verified
wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_native_ncr.py --prefix cancel-final-ncr
wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_native_ncr.py --prefix cancel-verified-ncr --case multi
wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_classic_matrix.py --artifacts /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/cancel-r18 --emulator /home/jsopanen/.cache/amigarom/fs-uae-cancel-source/fs-uae --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/cancel-r18-classic-final
wsl -d Ubuntu -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/write_dma_report.py
```

The validators read the accepted paths shown above. For fresh output paths, update validator inputs before publishing new evidence. Original r16/r17 artifacts and emulator binaries remain intact.

## Remaining limits

- Emulator tests only. Physical A3000/A4000T timing, DMA/cache coherency, real drive behavior and physical power-loss durability remain unvalidated.
- Controller completion still uses bounded polling in the device worker. Interrupt-driven completion is not implemented. Interrupt-context AbortIO is not separately exercised by the guest suite, although ownership transitions disable interrupts.
- Active-DMA injection covers phase mismatch and silent stall after exactly 256 of 512 real DMA bytes, for reads and writes. Tests cover automatic recovery and active cancellation, including second-sector failures/cancellation. Other transfer boundaries, bus-reset propagation, disconnect/reselection and late device-generated interrupts/DMA require more coverage.
- Queued cancellation and 32 request-reuse cycles are deterministic task-level tests. Concurrent native transfers are serialized to one command per controller; no tagged queues, synchronous negotiation or NCR nonzero-LUN support is added.
- On real hardware a cancelled or failed write can have an uncertain committed state. The emulator partial-write tests stop before backend command commit; they do not prove rollback after a drive has committed data. Applications must WaitIO after AbortIO before reusing request memory.
- The prior opt-in volatile-cache fixture is restricted to reserved sectors 16-63 and host fsync. The separate DMA fixture uses reserved LBAs 64-81 below the filesystem partition. Both are disabled for all ordinary classic/native boot regressions.
- Unit Attention and becoming-ready retries remain three immediate attempts. Retry delays, broader sense handling, unsupported SYNCHRONIZE CACHE negotiation and drive-removal recovery remain open.
- The ROM remains two 512 KiB banks with a CDTV-specific extension layout. Physical ROM packaging, original A1000 bootstrap/WCS delivery, broad application compatibility and deterministic build dates remain unfinished.

## API references

- [AROS Exec autodocs](https://developers.aros.org/cs/documentation/autodocs/exec.html): task creation and asynchronous request lifecycle.
- [Amiga Exec device I/O manual](https://wiki.amigaos.net/wiki/Exec_Device_I/O): AbortIO attempts cancellation; callers still wait for completion before reusing request memory.
