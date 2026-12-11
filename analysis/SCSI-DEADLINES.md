# Configurable SCSI deadlines and shared-interrupt stress

**Historical r20 milestone.** The [r21 NTSC/persistence report](NTSC-SCSI-PERSISTENCE.md) supersedes the NTSC and configuration-delivery limits below.

Validated **18 November 2026, r20**: **44 positive emulator runs / 1,561 guest checks**, all passing. Four new deadline/storm runs contribute 252 checks. The exact same final ROM repeats the 1,309-check native/classic/cache/DMA/IRQ matrix, including CD32/CDTV stereo and pause measurements. Eight expected-negative controls are excluded from positive totals.

Current banks: [general manifest](../artifacts/deadline-r20/build-manifest.json), [CDTV manifest](../artifacts/deadline-r20/cdtv/build-manifest.json). [Machine-readable compatibility](emulator/scsi-deadlines.json) retains configurations, exact hashes, callbacks, interrupt counts, captures and image validation. [TODO](../TODO.md) tracks the remaining work.

## Deadline configuration

Both native devices expose the original versioned [deadline control header](../tools/native_scsi_deadlines.h). These are private commands, not additions to the standard AmigaOS SCSI ABI. Pass a 16-byte NativeSCSIDeadlines structure via io_Data with io_Length=16; version must be 1. NSCMD_GETDEADLINES (8001) returns effective read_ms/write_ms/flush_ms. NSCMD_SETDEADLINES (8002) accepts 20..120000 milliseconds per field; zero selects 2000 milliseconds. Successful configuration commands return io_Actual=16. Invalid version, size, null buffer or range returns IOERR_BADLENGTH and zero bytes. All fields are validated before any setting changes.

Settings belong to the unit and are shared by all its open handles. Other targets/LUNs retain their own settings. Configuration requests use the existing FIFO worker: they take effect when executed, and cancelling a queued configuration request changes nothing. Each subsequent hardware command/attempt receives its class deadline, including zero-payload flushes. REQUEST SENSE inherits the active request class limit; discovery READ CAPACITY retains bounded startup polling. A timeout is not a total deadline for queueing, an entire multi-sector request or all transient retries combined. Settings are volatile and reset with the device.

The watchdog converts milliseconds to a ceiling number of ticks using Exec VBlankFrequency. At PAL 50 Hz, 150 ms becomes 8 ticks; 100 ms becomes 5; the 2000-ms default remains 100 ticks. A four-second read deadline lets the tested 120-frame (about 2.4-second) command complete. NTSC conversion is implemented but not runtime-validated in this milestone. See [AROS patch 0020](../patches/0020-scsi-configurable-deadlines.patch).

## Completion-ordering fix

Review found that the earlier worker checked latched IRQ completion before deadline expiration. If the worker was held off the CPU, a late IRQ could set completion after the watchdog expired and turn the result into success. r20 makes timeout terminal: IRQ handlers still acknowledge late controller status but do not accept it as completion; the watchdog stops decrementing once completion has been accepted. Cancellation keeps priority when both cancellation and expiry flags are ready.

The new regression test starts a 12-frame command with a 5-tick deadline, then holds the priority-0 worker off the CPU with a priority-10 caller while interrupts remain enabled. Expiry occurs, good status arrives later, and only then is the worker allowed to run. It must return timeout, io_Actual=0, unchanged caller data and one reply. Driver traces require at least one ignored controller event. This passes on both controllers and all four configurations.

## Slow completions and shared-interrupt storms

| Case | Checks | High-priority shared IRQ observer | Low-priority observer | Evidence |
|---|---:|---:|---:|---|
| A3000 target 0 / LUN 0 | 63/63 | 49,448 | 49,448 | [run](emulator/deadline-r20-tests-final/wd/run.json) |
| A3000 target 0 / LUN 1 | 63/63 | 48,058 | 48,058 | [run](emulator/deadline-r20-tests-final/wd-lun1/run.json) |
| A4000T / MMU | 63/63 | 50,202 | 50,202 | [run](emulator/deadline-r20-tests-final/ncr/run.json) |
| A4000T / no MMU | 63/63 | 48,205 | 48,205 | [run](emulator/deadline-r20-tests-final/ncr-nommu/run.json) |

Every positive run delays 36 controller status publications and schedules 54,756 independent shared PORTS pulses, one every four scanlines in each bounded train. The trains overlap and continue briefly after command reset/cancellation. Guest handlers at chain priorities +40 and -40 count actual serviced interrupts on both sides of the storage handler. Each must observe over 10,000 interrupts. Actual counts differ from scheduled pulse counts because interrupt requests can coalesce.

The [separate emulator fixture](../emulator-patches/0007-slow-status-interrupt-stress.patch), enabled only by AMIGAROM_STRESS_TEST, postpones publication of WD successful status or NCR SCRIPTS completion status. Shared pulses therefore cannot prematurely service a storage status that is already pending. Data/backend operations still occur normally before the delayed status; write/flush timeout is not rollback. Delayed callbacks carry a controller generation and are discarded after reset or a different command. Every callback and storm train must be accounted for by the host validator. No guest trap/result override is used.

| Scenario | Verified behavior |
|---|---|
| Invalid API version, null/short buffer, below/above bounds | Error, zero completed bytes and no partial policy mutation |
| Second open handle / different target | Same-unit configuration visible; independent target unchanged |
| Inclusive 20/120000-ms values; zero reset | Accepted and returned correctly; zero restores 2000-ms defaults |
| 30-frame read with 150 ms then 1000 ms | Timeout at 8 ticks, then the same slow operation succeeds with a longer limit |
| 120-frame read with default then 4000 ms | Old two-second default times out; extended limit permits correct completion under storm |
| Slow write with short read policy | Uses the separate write limit; payload intact and restored afterward |
| Slow flush with 100 ms then 600 ms | Correct timeout then success, acknowledged data intact and marker restored |
| 12 completion-versus-VBlank AbortIO races | Both cancellation and success, correct counts/buffers, one reply |
| Queued configuration cancellation | Update removed before execution; active read cancellation wakes worker; queued peer completes |
| Configured expiry and cancellation simultaneously ready | Trace confirms both; cancellation wins |
| Late good status while worker cannot run | Earlier timeout remains terminal; late IRQ acknowledged and ignored |
| Caller priorities +10 and -5 during storms | Repeated slow commands complete without starving worker or losing replies |

All primary, boot-LUN and target-2 peer images must match their complete original hashes after marker restoration. All 36 deferred status callbacks must end in completion or discard; all 36 storm trains must finish. Host checks require exact expired policies: 150 ms/8 ticks once, 2000 ms/100 ticks once and 100 ms/5 ticks three times. The suite restores default configuration and leaves no stale replies. First pilots under emulator/deadline-first-* used the earlier guest without the worker-starvation regression; they are excluded. Accepted guest/media identities are recorded separately.

## Full compatibility matrix

| Group | Runs | Guest checks |
|---|---:|---:|
| Configurable deadlines / slow status / shared storms | 4 | 252 |
| IRQ/watchdog/cancellation races | 4 | 148 |
| Active DMA recovery/cancellation | 4 | 224 |
| Cache flush / command-stage errors | 4 | 224 |
| Native NCR boot / multiple targets | 5 | 180 |
| Classic model matrix | 23 | 533 |
| Total | **44** | **1,561** |

The unchanged classic cases include stock/expanded A500/A500+/A600, expanded direct-ROM A1000, A1200/A2000/A3000/A4000/A4000T and CD32/CDTV. They repeat native boot paths, guest reboot, CDFS/media change, digital audio, WD independent LUNs and LUN-7-only boot. NCR repeats target-0 MMU/non-MMU boot, target-6-only boot and four-target restoration/isolation. All four fixture flags are off in the 28 ordinary regressions.

| Accepted case | Checks | Evidence |
|---|---:|---|
| a500-stock | 22 | [run](emulator/deadline-r20-classic-final/a500-stock/run.json) |
| a500-expanded | 22 | [run](emulator/deadline-r20-classic-final/a500-expanded/run.json) |
| a500plus-stock | 22 | [run](emulator/deadline-r20-classic-final/a500plus-stock/run.json) |
| a500plus | 22 | [run](emulator/deadline-r20-classic-final/a500plus/run.json) |
| a1000-expanded | 22 | [run](emulator/deadline-r20-classic-final/a1000-expanded/run.json) |
| a2000 | 22 | [run](emulator/deadline-r20-classic-final/a2000/run.json) |
| a500-reboot | 22 | [run](emulator/deadline-r20-classic-final/a500-reboot/run.json) |
| a600-stock | 22 | [run](emulator/deadline-r20-classic-final/a600-stock/run.json) |
| a600 | 22 | [run](emulator/deadline-r20-classic-final/a600/run.json) |
| a1200 | 22 | [run](emulator/deadline-r20-classic-final/a1200/run.json) |
| a4000 | 22 | [run](emulator/deadline-r20-classic-final/a4000/run.json) |
| a4000-mmu | 22 | [run](emulator/deadline-r20-classic-final/a4000-mmu/run.json) |
| a4000t | 22 | [run](emulator/deadline-r20-classic-final/a4000t/run.json) |
| a3000 | 22 | [run](emulator/deadline-r20-classic-final/a3000/run.json) |
| cd32 | 23 | [run](emulator/deadline-r20-classic-final/cd32/run.json) |
| cdtv-stock | 23 | [run](emulator/deadline-r20-classic-final/cdtv-stock/run.json) |
| cdtv-expanded | 23 | [run](emulator/deadline-r20-classic-final/cdtv-expanded/run.json) |
| cd32-filesystem | 29 | [run](emulator/deadline-r20-classic-final/cd32-filesystem/run.json) |
| cd32-audio | 23 | [run](emulator/deadline-r20-classic-final/cd32-audio/run.json) |
| cdtv-stock-filesystem | 29 | [run](emulator/deadline-r20-classic-final/cdtv-stock-filesystem/run.json) |
| cdtv-stock-audio | 23 | [run](emulator/deadline-r20-classic-final/cdtv-stock-audio/run.json) |
| a3000-multi-lun | 30 | [run](emulator/deadline-r20-classic-final/a3000-multi-lun/run.json) |
| a3000-lun7-boot | 22 | [run](emulator/deadline-r20-classic-final/a3000-lun7-boot/run.json) |
| deadline-r20-ncr-boot | 22 | [run](emulator/deadline-r20-ncr-boot/run.json) |
| deadline-r20-ncr-boot-nommu | 22 | [run](emulator/deadline-r20-ncr-boot-nommu/run.json) |
| deadline-r20-ncr-id6 | 22 | [run](emulator/deadline-r20-ncr-id6/run.json) |
| deadline-r20-ncr-multi | 57 | [run](emulator/deadline-r20-ncr-multi/run.json) |
| deadline-r20-ncr-multi-nommu | 57 | [run](emulator/deadline-r20-ncr-multi-nommu/run.json) |
| wd | 56 | [run](emulator/deadline-r20-flush-final/wd/run.json) |
| wd-lun1 | 56 | [run](emulator/deadline-r20-flush-final/wd-lun1/run.json) |
| ncr | 56 | [run](emulator/deadline-r20-flush-final/ncr/run.json) |
| ncr-nommu | 56 | [run](emulator/deadline-r20-flush-final/ncr-nommu/run.json) |
| wd | 56 | [run](emulator/deadline-r20-dma-final/wd/run.json) |
| wd-lun1 | 56 | [run](emulator/deadline-r20-dma-final/wd-lun1/run.json) |
| ncr | 56 | [run](emulator/deadline-r20-dma-final/ncr/run.json) |
| ncr-nommu | 56 | [run](emulator/deadline-r20-dma-final/ncr-nommu/run.json) |
| wd | 37 | [run](emulator/deadline-r20-irq-final/wd/run.json) |
| wd-lun1 | 37 | [run](emulator/deadline-r20-irq-final/wd-lun1/run.json) |
| ncr | 37 | [run](emulator/deadline-r20-irq-final/ncr/run.json) |
| ncr-nommu | 37 | [run](emulator/deadline-r20-irq-final/ncr-nommu/run.json) |
| wd | 63 | [run](emulator/deadline-r20-tests-final/wd/run.json) |
| wd-lun1 | 63 | [run](emulator/deadline-r20-tests-final/wd-lun1/run.json) |
| ncr | 63 | [run](emulator/deadline-r20-tests-final/ncr/run.json) |
| ncr-nommu | 63 | [run](emulator/deadline-r20-tests-final/ncr-nommu/run.json) |

## Expected-negative controls

Two r19 controls reject the new GET/SET commands, producing four expected failed assertions and eight successful setup checks. Together with the prior polling, asynchronous-cancellation and no-op-flush controls, eight controls have 50 guest assertions (40 passes / 10 expected failures), excluded from positive totals; no-op flush controls also fail host durability despite guest success. All use the identical final emulator binary.

| Control | Expected limitation | Evidence |
|---|---|---|
| negative-wd-r16 | No-op flush fails host durability | [run](emulator/deadline-r20-flush-final/negative-wd-r16/run.json) |
| negative-ncr-r16 | No-op flush fails host durability | [run](emulator/deadline-r20-flush-final/negative-ncr-r16/run.json) |
| negative-wd-r17 | No asynchronous cancellation | [run](emulator/deadline-r20-dma-final/negative-wd-r17/run.json) |
| negative-ncr-r17 | No asynchronous cancellation | [run](emulator/deadline-r20-dma-final/negative-ncr-r17/run.json) |
| negative-wd-r18 | Polling bypasses masked-IRQ watchdog | [run](emulator/deadline-r20-irq-final/negative-wd-r18/run.json) |
| negative-ncr-r18 | Polling bypasses masked-IRQ watchdog | [run](emulator/deadline-r20-irq-final/negative-ncr-r18/run.json) |
| negative-wd-r19 | No configurable deadline API | [run](emulator/deadline-r20-tests-final/negative-wd-r19/run.json) |
| negative-ncr-r19 | No configurable deadline API | [run](emulator/deadline-r20-tests-final/negative-ncr-r19/run.json) |

## Build identity and reproduction

AROS `656d2825b63dce8e3acca5e139197864169dc209` plus patches 0001..0020; original changes retain APL 1.1. FS-UAE `4ae7ddaec50b567ed80d71ffbff067cb58e945a3` plus separate patches 0001..0007, preserving GPL/LGPL notices. [Engine manifest](emulator/emulator-deadline-build.json), [stress media](deadline-stress-media.json), [guest source](../tools/guest_deadline_stress.c).

- general main: `6de2dc85c0c350b3c2f011d297281d4300741beabbe65d3f415b88bbed3d74b0`.
- general extension: `d6cbcb6d20dd770e94b220d5d003e51627ffbe3e81bac5f392356580d7d07d40`.
- cdtv main: `fe13ab9a5a69a36c8cafd6effba44dd6cb237d70aeed2d7e5bcc31df19ac27d8`.
- cdtv extension: `dc0ec13567f9c9051f40c9e69a901ebff57640ff4ba8ce8110e7c9c2914afbb7`.
- Emulator: `f291aebea404083a2eb7af81d0c5364a28dced68a9f1ba82fa84b6814e0aecde`.

Build/record with tools/build_aros.sh and tools/record_aros_build.py to artifacts/deadline-r20; link CDTV with AROS_CDTV_OUTPUT_DIR set to artifacts/deadline-r20/cdtv. Build the separate engine with tools/build_fs_uae.sh, prepare fresh stress fixtures with tools/prepare_deadline_media.py, and run tools/run_deadline_matrix.py. Repeat run_classic_matrix.py, run_storage_recovery.py, run_dma_matrix.py, run_irq_matrix.py and run_native_ncr.py with explicit r20 artifacts/emulator and fresh evidence paths. The accepted paths are named in the validators; update them for fresh reruns before publishing evidence.

```powershell
wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_deadline_matrix.py --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/deadline-r20-tests-final
wsl -d Ubuntu -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/write_deadline_report.py
```

Earlier ROMs/emulator binaries and build-specific evidence remain intact. The [r19 report](STORAGE-INTERRUPTS.md) preserves the original fixed-deadline milestone.

## Remaining limits

- Emulator evidence only. Physical A3000/A4000T IRQ timing/routing, real drive latency, DMA coherency and power-loss durability remain unvalidated.
- The configuration ABI is private to these two native devices; it is not a standard AmigaOS scsi.device interface. Settings are per unit, persist until reset/reconfiguration and affect subsequent hardware commands/attempts. They are not persistent preferences or an end-to-end deadline for a queued/multi-sector request.
- Deadline resolution is one VBlank tick, rounded upward from 20..120000 ms using Exec VBlankFrequency. This suite measures PAL 50 Hz only; NTSC 60 Hz conversion, very long waits, all minimum/maximum timing boundaries and disrupted/missing VBlank service still need runtime validation.
- Slow-command injection postpones controller completion-status publication after the actual data/backend operation. It models completion latency without pre-existing pending status that shared pulses could service early. It does not model slow byte-by-byte target data delivery, disconnect/reselection or physical bus arbitration.
- Storms inject a bounded train of shared PORTS pulses every four scanlines. High/low priority guest observers verify service; pulses can coalesce and overlapping trains do not imply one interrupt per scheduled pulse. Sustained level-held storms, other real shared devices and a broader scheduler/IRQ priority matrix remain untested.
- Timeout is terminal once latched. Cancellation still takes priority when its flag and deadline expiry are both ready. Applications must wait for the single final reply before reusing memory. Cancelled/timed-out writes or flushes may already be committed and do not promise rollback.
- Initialization/probing and controller abort/reset retain bounded polling; ordinary command completion remains ISR/signal driven. NCR remains targets 0-6 at LUN 0, asynchronous, one outstanding command, 512-byte sectors and 32-bit byte offsets.
- Cache, active-DMA, IRQ-wire and slow-status/storm fixtures have independent flags, all disabled for the 28 ordinary regressions. Broader sense handling, retry backoff, unsupported flush capability handling, removable/large/non-512-byte disks and NCR nonzero LUNs remain open.
- The ROM remains two 512 KiB banks with a CDTV-specific extension. Physical ROM packages, original A1000 bootstrap/WCS delivery, broad software compatibility, source/license release inventory and reproducible dates remain unfinished.
