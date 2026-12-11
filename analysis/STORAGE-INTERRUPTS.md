# Native SCSI interrupt completion and cancellation races

**Historical r19 milestone.** The [r20 deadline and storm report](SCSI-DEADLINES.md) supersedes the fixed-deadline and stress-test limits below.

Validated **18 November 2026, r19**: **40 positive emulator runs / 1,309 guest checks**, all passing. Four new interrupt/race runs pass 148 checks; the same final ROM repeats the 1,161-check classic, native NCR, cache-flush and active-DMA matrix. CD32/CDTV stereo tones and pause silence are measured again. Six old-ROM controls are excluded from positive totals.

Current ROMs: [general manifest](../artifacts/irq-r19/build-manifest.json), [CDTV manifest](../artifacts/irq-r19/cdtv/build-manifest.json). [Machine-readable compatibility](emulator/storage-interrupts.json) records every accepted case, exact ROM/emulator/media identities, traces and host image checks. The [TODO list](../TODO.md) preserves remaining hardware/protocol work.

## Interrupt-driven implementation

The native WD and NCR workers now sleep on an Exec signal for command completion. Their PORTS interrupt servers acknowledge controller status, latch it in the controller queue and signal the owning worker. The worker performs cache synchronization, caller-buffer publication and recovery after waking. No ordinary worker command completes by reading controller status in a polling loop.

A3000 enables SuperDMAC INTEN for every worker command, including commands with no DMA payload. The handler checks that gate and WD ASR interrupt status, reads/acknowledges the WD status and masks the controller interrupt until the next command is armed. NCR enables fatal SCSI causes through SIEN and DMA completion/error causes through DIEN; its handler checks ISTAT, acknowledges DSTAT/SSTAT0 and latches the SCRIPTS completion cookie. The shared chain remains available to other devices.

A VBlank server decrements a 100-tick deadline only while a command is armed. If no IRQ arrives, it signals the worker with an expired deadline. AbortIO also signals the worker after setting cancellation, so it no longer depends on a polling loop noticing that flag. If cancellation and expiration are both ready, cancellation wins. Hardware masking, stale-status draining, queue ownership and command arming use short interrupt-disabled sections. Each NCR SCRIPTS INT embeds a command-generation cookie, which the handler validates before accepting completion.

Controller detection/probing before worker startup and hardware abort/reset recovery retain bounded polling. They are explicitly outside the interrupt-driven ordinary-command path. Native FIFO request queues, cache flushes and DMA bounce-buffer ownership are preserved. The permanent NCR base remains 46 bytes, with queues/interrupt servers allocated only after native controller detection. See [AROS patch 0019](../patches/0019-storage-interrupt-completion.patch).

## Interrupt, timeout and cancellation tests

| Case | Guest checks | Evidence |
|---|---:|---|
| A3000 target 0 / LUN 0 | 37/37 | [run](emulator/irq-r19-tests-final/wd/run.json) |
| A3000 target 0 / LUN 1 | 37/37 | [run](emulator/irq-r19-tests-final/wd-lun1/run.json) |
| A4000T / MMU | 37/37 | [run](emulator/irq-r19-tests-final/ncr/run.json) |
| A4000T / no MMU | 37/37 | [run](emulator/irq-r19-tests-final/ncr-nommu/run.json) |

Every case uses native RDB boot with the UAE boot ROM disabled and a separate target-2 peer. The original [guest suite](../tools/guest_irq_storage.c) installs a VBlank test server that calls AbortIO from interrupt context. A separate opt-in [emulator IRQ-wire fixture](../emulator-patches/0006-storage-interrupt-wire-tests.patch) suppresses/delays only interrupt delivery while controller status/data remain real. It also generates unowned shared PORTS pulses after cancelled or completed commands. No guest trap or guest-result override is used.

| Scenario | Required result |
|---|---|
| CPU PORTS masked after a good controller transfer | Independent watchdog expires after about 100 VBlank ticks; correct timeout, zero completed bytes and unchanged caller buffer |
| Delayed controller IRQ | One successful reply and correct read data; shared-chain service of already-pending status is allowed |
| 24 completion-versus-interrupt-handler-abort races | Both completed and cancelled outcomes observed; valid byte counts/data, one reply per request |
| Queued AbortIO from VBlank ISR | Only the queued request is removed; active request can subsequently be cancelled; peer still completes |
| Delayed callback after cancellation/reset | Callback is discarded; an unowned late shared pulse causes no reply or caller write |
| Duplicate shared pulse after completion | No second reply; next command succeeds |
| Watchdog and ISR cancellation simultaneously ready | Driver trace confirms both flags; cancellation wins with one aborted reply |
| Flush completion pending during ISR cancellation | Worker wakes and recovers; acknowledged data stays intact; explicit retry flush succeeds |
| Caller priorities +10 and -5 | Requests complete through the priority-0 worker without caller starvation |

The validator requires all primary, peer and boot-LUN images to match their complete input hashes after marker restoration. Each positive IRQ run arms 32 wire cases (including 24 races), suppresses two native IRQs, accounts for all 30 deferred callbacks as delivered or discarded, and observes exactly two late/duplicate shared pulses. It requires more than 200 controller-IRQ completions, exactly one lost-IRQ watchdog result, a trace confirming cancellation and watchdog both ready, and matching NCR generation cookies.

Other devices can raise the shared PORTS line while storage status is pending. Several deferred callbacks are therefore discarded after the real interrupt server has already serviced that status. The test and report retain that behavior rather than claiming every requested delay is an isolated point-to-point interrupt delay. The explicit lost-IRQ test masks CPU PORTS, so this shared-chain behavior cannot make it pass through an incidental IRQ.

## Full regression matrix on the same final ROM

| Group | Runs | Guest checks |
|---|---:|---:|
| Interrupts, watchdogs and cancellation races | 4 | 148 |
| Active DMA recovery and cancellation | 4 | 224 |
| Cache flush and command-stage errors | 4 | 224 |
| Native NCR boot and target isolation | 5 | 180 |
| Full classic matrix | 23 | 533 |
| Total | **40** | **1,309** |

The classic matrix covers stock/expanded A500/A500+/A600, expanded A1000 direct-ROM loading, A1200/A2000/A3000/A4000/A4000T, CD32/CDTV, native boot transports, guest reboot, CDFS/media change, measured audio and WD multi-LUN/LUN-7 boot. NCR repeats target-0 boot with/without the MMU, target-6-only boot and four-target isolation. Cache and active-DMA cases retain exact byte-count, caller-buffer, restoration, flush-durability and peer-isolation checks. All three fixture flags are explicitly off in ordinary regressions.

| Accepted positive case | Checks | Evidence |
|---|---:|---|
| a500-stock | 22 | [run](emulator/irq-r19-classic-final/a500-stock/run.json) |
| a500-expanded | 22 | [run](emulator/irq-r19-classic-final/a500-expanded/run.json) |
| a500plus-stock | 22 | [run](emulator/irq-r19-classic-final/a500plus-stock/run.json) |
| a500plus | 22 | [run](emulator/irq-r19-classic-final/a500plus/run.json) |
| a1000-expanded | 22 | [run](emulator/irq-r19-classic-final/a1000-expanded/run.json) |
| a2000 | 22 | [run](emulator/irq-r19-classic-final/a2000/run.json) |
| a500-reboot | 22 | [run](emulator/irq-r19-classic-final/a500-reboot/run.json) |
| a600-stock | 22 | [run](emulator/irq-r19-classic-final/a600-stock/run.json) |
| a600 | 22 | [run](emulator/irq-r19-classic-final/a600/run.json) |
| a1200 | 22 | [run](emulator/irq-r19-classic-final/a1200/run.json) |
| a4000 | 22 | [run](emulator/irq-r19-classic-final/a4000/run.json) |
| a4000-mmu | 22 | [run](emulator/irq-r19-classic-final/a4000-mmu/run.json) |
| a4000t | 22 | [run](emulator/irq-r19-classic-final/a4000t/run.json) |
| a3000 | 22 | [run](emulator/irq-r19-classic-final/a3000/run.json) |
| cd32 | 23 | [run](emulator/irq-r19-classic-final/cd32/run.json) |
| cdtv-stock | 23 | [run](emulator/irq-r19-classic-final/cdtv-stock/run.json) |
| cdtv-expanded | 23 | [run](emulator/irq-r19-classic-final/cdtv-expanded/run.json) |
| cd32-filesystem | 29 | [run](emulator/irq-r19-classic-final/cd32-filesystem/run.json) |
| cd32-audio | 23 | [run](emulator/irq-r19-classic-final/cd32-audio/run.json) |
| cdtv-stock-filesystem | 29 | [run](emulator/irq-r19-classic-final/cdtv-stock-filesystem/run.json) |
| cdtv-stock-audio | 23 | [run](emulator/irq-r19-classic-final/cdtv-stock-audio/run.json) |
| a3000-multi-lun | 30 | [run](emulator/irq-r19-classic-final/a3000-multi-lun/run.json) |
| a3000-lun7-boot | 22 | [run](emulator/irq-r19-classic-final/a3000-lun7-boot/run.json) |
| irq-r19-ncr-boot | 22 | [run](emulator/irq-r19-ncr-boot/run.json) |
| irq-r19-ncr-boot-nommu | 22 | [run](emulator/irq-r19-ncr-boot-nommu/run.json) |
| irq-r19-ncr-id6 | 22 | [run](emulator/irq-r19-ncr-id6/run.json) |
| irq-r19-ncr-multi | 57 | [run](emulator/irq-r19-ncr-multi/run.json) |
| irq-r19-ncr-multi-nommu | 57 | [run](emulator/irq-r19-ncr-multi-nommu/run.json) |
| wd | 56 | [run](emulator/irq-r19-flush-final/wd/run.json) |
| wd-lun1 | 56 | [run](emulator/irq-r19-flush-final/wd-lun1/run.json) |
| ncr | 56 | [run](emulator/irq-r19-flush-final/ncr/run.json) |
| ncr-nommu | 56 | [run](emulator/irq-r19-flush-final/ncr-nommu/run.json) |
| wd | 56 | [run](emulator/irq-r19-dma-final/wd/run.json) |
| wd-lun1 | 56 | [run](emulator/irq-r19-dma-final/wd-lun1/run.json) |
| ncr | 56 | [run](emulator/irq-r19-dma-final/ncr/run.json) |
| ncr-nommu | 56 | [run](emulator/irq-r19-dma-final/ncr-nommu/run.json) |
| wd | 37 | [run](emulator/irq-r19-tests-final/wd/run.json) |
| wd-lun1 | 37 | [run](emulator/irq-r19-tests-final/wd-lun1/run.json) |
| ncr | 37 | [run](emulator/irq-r19-tests-final/ncr/run.json) |
| ncr-nommu | 37 | [run](emulator/irq-r19-tests-final/ncr-nommu/run.json) |

## Expected-negative controls

All six controls use the identical final emulator binary. Two r18 polling controls fail the masked-IRQ timeout assertion: despite the masked CPU interrupt source, they read good controller status and return success immediately. This distinguishes IRQ/watchdog behavior from the old polling implementation. The earlier r17 controls fail asynchronous/cancellation assertions, and r16 controls fail host durability despite guest success. Their 38 guest assertions comprise 32 passes and six expected failures; all are excluded from positive totals.

| Control | Result | Evidence |
|---|---|---|
| negative-wd-r16 | No-op flush: expected host durability failure | [run](emulator/irq-r19-flush-final/negative-wd-r16/run.json) |
| negative-ncr-r16 | No-op flush: expected host durability failure | [run](emulator/irq-r19-flush-final/negative-ncr-r16/run.json) |
| negative-wd-r17 | Missing asynchronous cancellation: expected guest failures | [run](emulator/irq-r19-dma-final/negative-wd-r17/run.json) |
| negative-ncr-r17 | Missing asynchronous cancellation: expected guest failures | [run](emulator/irq-r19-dma-final/negative-ncr-r17/run.json) |
| negative-wd-r18 | Old polling bypasses masked-IRQ watchdog: expected guest failure | [run](emulator/irq-r19-tests-final/negative-wd-r18/run.json) |
| negative-ncr-r18 | Old polling bypasses masked-IRQ watchdog: expected guest failure | [run](emulator/irq-r19-tests-final/negative-ncr-r18/run.json) |

## Build identity and reproduction

AROS `656d2825b63dce8e3acca5e139197864169dc209` plus patches 0001..0019, retaining APL 1.1 notices. FS-UAE `4ae7ddaec50b567ed80d71ffbff067cb58e945a3` plus separate emulator patches 0001..0006, retaining GPL/LGPL notices. [Emulator manifest](emulator/emulator-irq-build.json), [IRQ fixtures](irq-storage-media.json), [DMA fixtures](dma-cancel-media.json), [flush fixtures](storage-recovery-media.json).

- general main: `c763e93856168ab6cc2ea6dfc524c4b2c646b007ee0bb63c8f2a33a74ada9f20`.
- general extension: `6f52774ab45fc11c2e42a6bb6f6e5617a1c4bd02b0da3f6e632f0392c9ba8918`.
- cdtv main: `66e7cb648cc77b41ab13d3580f81219b85bc109a30176b7abee6784d150509a3`.
- cdtv extension: `76ee0560bcb0860b542c5008f0c58034007ab6d68ef2649b8b65d898bb2f760f`.
- Emulator: `c3a0c35fdddb24db9c1ffbf1d7de206fbf020f7a146bd4ae4d929816ce288866`.

Build/record with tools/build_aros.sh and tools/record_aros_build.py to artifacts/irq-r19, then link the CDTV extension with tools/link_cdtv_variant.sh and AROS_CDTV_OUTPUT_DIR pointing to artifacts/irq-r19/cdtv. Build the separate engine with tools/build_fs_uae.sh; prepare fresh IRQ media with tools/prepare_irq_media.py. Use fresh evidence directories for reruns and update validator paths to match.

```powershell
wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_irq_matrix.py --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/irq-r19-tests-final
wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_classic_matrix.py --artifacts /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/irq-r19 --emulator /home/jsopanen/.cache/amigarom/fs-uae-irq-source/fs-uae --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/irq-r19-classic-final
wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_dma_matrix.py --artifacts /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/irq-r19 --emulator /home/jsopanen/.cache/amigarom/fs-uae-irq-source/fs-uae --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/irq-r19-dma-final --jobs 1
wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_storage_recovery.py --artifacts /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/irq-r19 --emulator /home/jsopanen/.cache/amigarom/fs-uae-irq-source/fs-uae --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/irq-r19-flush-final --jobs 1
wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_native_ncr.py --artifacts /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/irq-r19 --emulator /home/jsopanen/.cache/amigarom/fs-uae-irq-source/fs-uae --prefix irq-r19-ncr --jobs 2
wsl -d Ubuntu -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/write_irq_report.py
```

The first native boot/IRQ pilots and artifacts/irq-r19-first remain diagnostic only. All accepted rows use the final hashes above. Earlier r16/r17/r18 ROMs, emulator binaries and reports remain intact.

## Remaining limits

- Emulator evidence only. Physical A3000/A4000T interrupt routing/timing, drive behavior and real DMA/cache coherency remain unvalidated.
- Ordinary worker command completion is interrupt-driven. Initialization/probing and controller abort/reset retain bounded polling. The command deadline is fixed at 100 VBlank ticks (about 2 seconds PAL / 1.67 seconds NTSC), so configurable per-command deadlines and slower drives need validation.
- Cancellation is exercised from a VBlank interrupt handler and from tasks at priorities +10 and -5, with a priority-0 worker. This is not an exhaustive interrupt-priority, interrupt-storm or scheduler stress test.
- The shared PORTS chain can service pending controller status when another source raises the shared interrupt. Delayed-wire cases may therefore finish before their scheduled wire callback; the validator accepts delivery or a discarded already-serviced callback. The lost-IRQ proof also masks the CPU PORTS source, preserving the independent VBlank watchdog.
- Late tests invalidate delayed emulator callbacks on controller reset, then inject an unowned shared PORTS pulse. They do not simulate arbitrary stale device status during a different live WD command. NCR generation cookies reject mismatched SIR completions, but arbitrary hardware status corruption is outside this suite.
- A cancelled write or flush can already have reached a physical drive. Cancellation does not promise rollback. Request memory must remain valid until WaitIO completes; the tests require one reply and preserve completed-sector counts.
- NCR remains narrow asynchronous targets 0-6 / LUN 0, one outstanding command, 512-byte sectors and 32-bit byte offsets. Disconnect/reselection, synchronous negotiation, tagged queues and NCR nonzero LUNs remain open.
- Cache, active-DMA and IRQ fixtures use independent opt-in flags. All are disabled in the 28 ordinary boot/storage regressions. Physical power-loss durability, broader sense handling, configurable retry delays, unsupported flush capability handling and drive removal remain open.
- The ROM remains two 512 KiB banks with a separate CDTV extension layout. Physical ROM delivery, original A1000 bootstrap/WCS loading, broad software compatibility and reproducible build dates remain unfinished.

## Primary references

- [Amiga AddIntServer autodoc](https://www.amigadev.elowar.com/read/ADCD_2.1/Includes_and_Autodocs_2._guide/node0326.html): shared interrupt-server chains.
- [NCR53C710 manufacturer manual](https://ftpmirror.your.org/pub/misc/bitsavers/components/ncr/scsi/NCR_53C710_53C710-1_SCSI_IO_Processor_Data_Manual_Jun92.pdf): SIEN/DIEN, ISTAT and destructive status acknowledgement.
- The pinned emulator motherboard mappings and register behavior were inspected locally; they remain a model, not proof of physical hardware timing.
