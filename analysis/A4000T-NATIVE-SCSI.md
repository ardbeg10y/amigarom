# Native A4000T NCR SCSI compatibility

**Historical r16 milestone.** See the [current r19 interrupt-completion report](STORAGE-INTERRUPTS.md) for native SCSI regressions and current banks. The [r17 report](STORAGE-RECOVERY.md) preserves the first flush/recovery milestone. The limitations below describe r16.

Validated 17 November 2026: **28/28 final runs pass, 713 guest checks**. Five native A4000T SCSI runs pass 180 checks; the rebuilt r16 ROM also passes the complete 23-run classic regression matrix (533 checks), including CD32/CDTV PCM and pause measurements.

The new APL 1.1 scsi_a4000t.device drives the onboard NCR53C710 through native register I/O and SCRIPTS DMA. The emulator binary is unchanged; no NCR backend patch, UAE guest trap, directory-drive boot or replacement Kickstart is used for these native tests.

The A4000T profiles use a 68040, 2 MiB Chip RAM and 16 MiB total Fast RAM (8 MiB onboard RAMSEY plus 8 MiB Zorro-II); MMU and non-MMU runs are explicit.

| Native NCR case | Result | Evidence |
|---|---|---|
| A4000T NCR boot target 0 / MMU | 22/22 | [run](emulator/ncr-boot-r16/run.json) |
| A4000T NCR boot target 0 / no MMU | 22/22 | [run](emulator/ncr-boot-nommu-r16/run.json) |
| A4000T NCR boot target 6 alone | 22/22 | [run](emulator/ncr-id6-r16/run.json) |
| A4000T four NCR targets / MMU | 57/57 | [run](emulator/ncr-multi-r16/run.json) |
| A4000T four NCR targets / no MMU | 57/57 | [run](emulator/ncr-multi-nommu-r16/run.json) |

## Controller and boot implementation

The driver uses the A4000T register window at DD0040 with big-endian CPU byte lanes. Register offsets are translated with XOR 3. DSP is written bytewise from least significant to most significant byte so that automatic script execution starts only after the full address is present. SCRIPTS, command bytes, IDENTIFY/status/message bytes and an aligned sector bounce buffer are allocated in chip RAM; caches are synchronized around DMA.

A script performs SELECT with ATN, IDENTIFY for LUN 0 with disconnect privilege disabled, command transfer, optional data transfer, STATUS, COMMAND COMPLETE, ACK release, disconnect and a completion interrupt consumed by polling. A direct STATUS transition bypasses the data phase for CHECK CONDITION. Selection timeouts identify absent targets without aliasing a present disk. READ CAPACITY validates 512-byte media and registers per-target RDB boot nodes using target numbers as device units.

The initial r14 boot attempt found no controller and executed no guest tests because it used the enclosing DD0000 region as the register base. The pinned emulator mapping showed the actual NCR window at DD0040. Patch 0015 corrects the board window; the failed attempt is preserved in emulator/ncr-boot-first and excluded from passing totals. Patch 0014 adds the original driver and ROM link dependency. No proprietary ROM implementation was copied.

The r15 classic sweep then exposed a stock A600 IDE startup regression: the older r13 ROM passed, while r15 still produced no guest result after 100 seconds. The NCR driver previously embedded all seven target structures in every device base, including machines without that controller. Patch 0016 allocates this state only after positive detection, reducing the always-present base from 462 to 88 bytes. Stock A600 passed again on r16, and the full final matrix repeats that pass. The exact failing allocation was not traced, so this report records the controlled before/after result rather than claiming a measured allocator failure. Expanded A600 was unaffected.

## Reads, writes and multiple targets

Native RDB boot is verified with the 68040 MMU enabled and disabled. Each boot runs 22 core Exec/DOS/timer checks and persists DOS create/write/reopen/read/seek/delete results through the NCR driver. A separate run boots exclusively from target 6, with target 0 and IDE disks absent.

| Target / LUN | Capacity | Marker |
|---|---|---|
| 0 / 0 | 16 MiB | AMIGAROM_NCR_0 |
| 2 / 0 | 24 MiB | AMIGAROM_NCR_2 |
| 5 / 0 | 32 MiB | AMIGAROM_NCR_5 |
| 6 / 0 | 40 MiB | AMIGAROM_NCR_6 |

The 57-check workload opens all four targets, compares capacities and markers, saves three reserved sectors, writes different three-sector patterns to every target before reading any back, compares all four reads and restores the original sectors. Host validation requires the complete output images to match their original SHA-256, proving restoration and guarding against target aliasing. It also tests unaligned lengths/offsets, end-of-device overruns, reading the final sector, zero-length reads, missing target 4, initiator ID 7 and unsupported LUN/unit rejection. The whole workload is repeated with and without the MMU.

## Classic regressions on the same r16 banks

| Case | Checks | Evidence |
|---|---|---|
| a500-stock | 22/22 | [run](emulator/ncr-r16-classic/a500-stock/run.json) |
| a500-expanded | 22/22 | [run](emulator/ncr-r16-classic/a500-expanded/run.json) |
| a500plus-stock | 22/22 | [run](emulator/ncr-r16-classic/a500plus-stock/run.json) |
| a500plus | 22/22 | [run](emulator/ncr-r16-classic/a500plus/run.json) |
| a1000-expanded | 22/22 | [run](emulator/ncr-r16-classic/a1000-expanded/run.json) |
| a2000 | 22/22 | [run](emulator/ncr-r16-classic/a2000/run.json) |
| a500-reboot | 22/22 | [run](emulator/ncr-r16-classic/a500-reboot/run.json) |
| a600-stock | 22/22 | [run](emulator/ncr-r16-classic/a600-stock/run.json) |
| a600 | 22/22 | [run](emulator/ncr-r16-classic/a600/run.json) |
| a1200 | 22/22 | [run](emulator/ncr-r16-classic/a1200/run.json) |
| a4000 | 22/22 | [run](emulator/ncr-r16-classic/a4000/run.json) |
| a4000-mmu | 22/22 | [run](emulator/ncr-r16-classic/a4000-mmu/run.json) |
| a4000t | 22/22 | [run](emulator/ncr-r16-classic/a4000t/run.json) |
| a3000 | 22/22 | [run](emulator/ncr-r16-classic/a3000/run.json) |
| cd32 | 23/23 | [run](emulator/ncr-r16-classic/cd32/run.json) |
| cdtv-stock | 23/23 | [run](emulator/ncr-r16-classic/cdtv-stock/run.json) |
| cdtv-expanded | 23/23 | [run](emulator/ncr-r16-classic/cdtv-expanded/run.json) |
| cd32-filesystem | 29/29 | [run](emulator/ncr-r16-classic/cd32-filesystem/run.json) |
| cd32-audio | 23/23 | [run](emulator/ncr-r16-classic/cd32-audio/run.json) |
| cdtv-stock-filesystem | 29/29 | [run](emulator/ncr-r16-classic/cdtv-stock-filesystem/run.json) |
| cdtv-stock-audio | 23/23 | [run](emulator/ncr-r16-classic/cdtv-stock-audio/run.json) |
| a3000-multi-lun | 30/30 | [run](emulator/ncr-r16-classic/a3000-multi-lun/run.json) |
| a3000-lun7-boot | 22/22 | [run](emulator/ncr-r16-classic/a3000-lun7-boot/run.json) |

The regression sweep retains A500/A500+/A600 stock and expanded profiles, expanded direct-ROM A1000, A1200, A2000, A3000, A4000 with/without MMU, A4000T IDE, CD32 and stock/expanded CDTV. It repeats native floppy/IDE/SCSI/CD boot, the A500 guest reboot, CDFS seeks/directories/lock conversion, audio/disc replacement, WD nonzero-LUN isolation and LUN-7-only boot. The controller detector must produce no NCR-driver messages on other model profiles. Earlier r13 results remain in CLASSIC-MATRIX.md with their original hashes.

## Build identity and reproduction

The r16 banks and manifests remain in artifacts/ncr-r16/ and artifacts/ncr-r16/cdtv/. Main banks use F80000; general extension uses E00000 and the separate CDTV extension F00000. CDFS and the new NCR driver retain APL 1.1 notices. The package is still two 512 KiB banks.

- General main: `75ef6b8ac75af28b8b56f3aed3056d8f569debcba17675e7c6aa191f9073a818`; extension: `90b70093b83007ab23ed141a39fc0b78d90d0eb531184a745533079a7a7e9553`.
- CDTV main: `cf6f5f72195cfc591b20e9bdef443f7b4d21c3e88329cabeebf838b5ff5fbf73`; extension: `3c28498cdf0048b5a2c40e192e39c9703a8f6cd0a3b4c73955a1ba9cf213978b`.
- FS-UAE binary: `66b8422cc84ebd1a09ed0aae2bd9d651aa92efeff05fc2079dcc3e11290667c1`.

AROS base revision `656d2825b63dce8e3acca5e139197864169dc209` plus patches 0001..0016. See the [ROM manifest](../artifacts/ncr-r16/build-manifest.json), [new driver patch](../patches/0014-a4000t-native-ncr.patch), [board-window correction](../patches/0015-a4000t-ncr-register-window.patch), [on-demand target-state allocation](../patches/0016-ncr-on-demand-unit-state.patch), [media identity](ncr-media.json) and [machine-readable results](emulator/a4000t-native-scsi.json).

Use tools/build_aros.sh with the pinned source/build paths, then tools/record_aros_build.py and tools/link_cdtv_variant.sh with AROS_CDTV_OUTPUT_DIR pointing at artifacts/ncr-r16/cdtv. Prepare fresh multi-target media with tools/prepare_ncr_media.py. The native emulator controller syntax is scsi0_a4000t through scsi6_a4000t. All accepted run.json files record the complete configuration and exact frozen ROM/media identities.

The multi-target checks exercise block I/O to every target; persisted DOS file I/O is verified on the target-0 and target-6 boot disks. Simultaneous DOS volume naming/mounting across all four target fixtures is not separately validated.

```powershell
wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_classic_matrix.py --artifacts /mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/ncr-r16 --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/ncr-classic-fresh
wsl -d Ubuntu -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/write_ncr_report.py
```

## Remaining limits

- Emulator tests only. Physical A4000T hardware, electrical timing, real drive negotiation/error recovery, socket/flash delivery and power-loss durability remain untested.
- NCR support is narrow asynchronous SCSI at targets 0-6, LUN 0, with one outstanding command and a chip-RAM bounce buffer. Nonzero NCR LUNs, disconnect/reselection, tagged queues and synchronous negotiation are not supported.
- The driver exposes 512-byte sectors and 32-bit byte offsets. Tested disks are 16-40 MiB. Large disks, other sector sizes, removable media and generic SCSI passthrough are outside this matrix.
- Completion is bounded polling. AbortIO cancellation is not implemented and CMD_UPDATE does not issue a drive cache synchronization command. Comprehensive timeout/phase-error recovery remains unvalidated.
- Controller detection combines AGA identification, read-only NCR FIFO/revision checks and reversible SCRATCH read-back. A4091, accelerator NCR controllers and physical NCR revisions other than the emulated revision 2 are untested.
- The earlier classic-model delivery limits still apply: A1000 uses expanded direct-ROM loading; these are two-bank 1 MiB packages; arbitrary AmigaOS applications/games and 68060 accelerators are not validated.

## Primary implementation references

- [NCR 53C710 data manual (June 1992, manufacturer document)](https://bitsavers.org/components/ncr_symbios/scsi/NCR_53C710_53C710-1_SCSI_IO_Processor_Data_Manual_Jun92.pdf): register byte order and SCRIPTS instruction encoding.
- [Pinned emulator motherboard mapping](https://github.com/FrodeSolheim/fs-uae/blob/4ae7ddaec50b567ed80d71ffbff067cb58e945a3/src/gayle.cpp): A4000T NCR window and byte lanes.
- [Pinned NCR controller integration](https://github.com/FrodeSolheim/fs-uae/blob/4ae7ddaec50b567ed80d71ffbff067cb58e945a3/src/ncr_scsi.cpp) and [SCRIPTS engine](https://github.com/FrodeSolheim/fs-uae/blob/4ae7ddaec50b567ed80d71ffbff067cb58e945a3/src/qemuvga/lsi53c710.cpp): emulator behavior inspected during bring-up.
