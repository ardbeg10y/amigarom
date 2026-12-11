# Full classic Amiga matrix — open CDFS ROM

The later [native A4000T SCSI report](A4000T-NATIVE-SCSI.md) validates r16 banks, adds NCR boot/read/write/multi-target support, and repeats this classic matrix. The r13 results below retain their original hashes.

Validated on 17 November 2026: **23/23 final runs pass, 533/533 guest checks**, covering 17 boot configurations plus six focused CD/SCSI runs. The initial r12 sweep found A3000 SCSI false detection on A4000/A4000T. Patch 0013 fixes it; every accepted run uses the rebuilt r13 banks.

The matrix includes A500, A500+, A600, A1000, A1200, A2000, A3000, A4000, A4000T, CD32 and CDTV. Stock and expanded memory, 68000/68020/68030/68040, MMU and non-MMU profiles are distinguished below. Native boot media are used throughout except the explicitly labeled A500 guest-reboot directory-drive check.

| Model / configuration | Effective Chip / slow / total Fast KiB | Boot path | Effective CPU | Checks | Evidence |
|---|---|---|---|---|---|
| a500-stock | 512 / 512 / 0 | Native floppy / OFS | 68000, FPU=0, MMU=0 | 22/22 | [run](emulator/classic-r13-20261117/a500-stock/run.json) |
| a500-expanded | 512 / 512 / 8192 | Native floppy / OFS | 68000, FPU=0, MMU=0 | 22/22 | [run](emulator/classic-r13-20261117/a500-expanded/run.json) |
| a500plus-stock | 1024 / 0 / 0 | Native floppy / OFS | 68000, FPU=0, MMU=0 | 22/22 | [run](emulator/classic-r13-20261117/a500plus-stock/run.json) |
| a500plus | 1024 / 0 / 8192 | Native floppy / OFS | 68000, FPU=0, MMU=0 | 22/22 | [run](emulator/classic-r13-20261117/a500plus/run.json) |
| a1000-expanded | 512 / 0 / 8192 | Native floppy / OFS | 68000, FPU=0, MMU=0 | 22/22 | [run](emulator/classic-r13-20261117/a1000-expanded/run.json) |
| a2000 | 512 / 0 / 8192 | Native floppy / OFS | 68000, FPU=0, MMU=0 | 22/22 | [run](emulator/classic-r13-20261117/a2000/run.json) |
| a500-reboot | 512 / 512 / 0 | Host directory + guest ColdReboot | 68000, FPU=0, MMU=0 | 22/22 | [run](emulator/classic-r13-20261117/a500-reboot/run.json) |
| a600-stock | 1024 / 0 / 0 | Native Gayle/IDE / RDB | 68000, FPU=0, MMU=0 | 22/22 | [run](emulator/classic-r13-20261117/a600-stock/run.json) |
| a600 | 1024 / 0 / 8192 | Native Gayle/IDE / RDB | 68000, FPU=0, MMU=0 | 22/22 | [run](emulator/classic-r13-20261117/a600/run.json) |
| a1200 | 2048 / 0 / 8192 | Native Gayle/IDE / RDB | 68020, FPU=0, MMU=0 | 22/22 | [run](emulator/classic-r13-20261117/a1200/run.json) |
| a4000 | 2048 / 0 / 16384 | Native Gayle/IDE / RDB | 68040, FPU=68040, MMU=0 | 22/22 | [run](emulator/classic-r13-20261117/a4000/run.json) |
| a4000-mmu | 2048 / 0 / 16384 | Native Gayle/IDE / RDB | 68040, FPU=68040, MMU=68040 | 22/22 | [run](emulator/classic-r13-20261117/a4000-mmu/run.json) |
| a4000t | 2048 / 0 / 16384 | Native Gayle/IDE / RDB | 68040, FPU=68040, MMU=68040 | 22/22 | [run](emulator/classic-r13-20261117/a4000t/run.json) |
| a3000 | 2048 / 0 / 16384 | Native A3000 SCSI / RDB | 68030, FPU=68882, MMU=68030 | 22/22 | [run](emulator/classic-r13-20261117/a3000/run.json) |
| cd32 | 2048 / 0 / 0 | Native CD / ISO payload | 68020, FPU=0, MMU=0 | 23/23 | [run](emulator/classic-r13-20261117/cd32/run.json) |
| cdtv-stock | 1024 / 0 / 0 | Native CD / ISO payload | 68000, FPU=0, MMU=0 | 23/23 | [run](emulator/classic-r13-20261117/cdtv-stock/run.json) |
| cdtv-expanded | 1024 / 0 / 8192 | Native CD / ISO payload | 68000, FPU=0, MMU=0 | 23/23 | [run](emulator/classic-r13-20261117/cdtv-expanded/run.json) |
| cd32-filesystem | 2048 / 0 / 0 | Native CD / CDFS regression | 68020, FPU=0, MMU=0 | 29/29 | [run](emulator/classic-r13-20261117/cd32-filesystem/run.json) |
| cd32-audio | 2048 / 0 / 0 | Native mixed-mode CD / audio + swap | 68020, FPU=0, MMU=0 | 23/23 | [run](emulator/classic-r13-20261117/cd32-audio/run.json) |
| cdtv-stock-filesystem | 1024 / 0 / 0 | Native CD / CDFS regression | 68000, FPU=0, MMU=0 | 29/29 | [run](emulator/classic-r13-20261117/cdtv-stock-filesystem/run.json) |
| cdtv-stock-audio | 1024 / 0 / 0 | Native mixed-mode CD / audio + swap | 68000, FPU=0, MMU=0 | 23/23 | [run](emulator/classic-r13-20261117/cdtv-stock-audio/run.json) |
| a3000-multi-lun | 2048 / 0 / 16384 | Native SCSI / four logical units | 68030, FPU=68882, MMU=68030 | 30/30 | [run](emulator/classic-r13-20261117/a3000-multi-lun/run.json) |
| a3000-lun7-boot | 2048 / 0 / 16384 | Native SCSI target 6 / LUN 7 | 68030, FPU=68882, MMU=68030 | 22/22 | [run](emulator/classic-r13-20261117/a3000-lun7-boot/run.json) |

## Regression results

Memory values above are decoded from each emulator debug configuration, including preset defaults. A3000 and A4000-family profiles have 8 MiB Zorro-II Fast RAM plus 8 MiB onboard RAMSEY RAM, totaling 16 MiB Fast; the requested fast_memory=8192 setting alone does not describe that total. Stock A500/A500+/A600/CD profiles are verified to have no Fast RAM. Per-bank values and the debug-config hash are in the machine-readable report.

The 22-check core workload exercises cleared memory allocation/read-write, DOS/Utility/Graphics/Intuition/Layers loading, message-port signaling/queues, timer.device, and DOS create/write/reopen/read/seek/delete with persisted-data checks. Native floppy and RDB result files are extracted after emulator exit and compared with the recorded counts. The optical version adds a 64 KiB patterned payload comparison, giving 23 checks on each CD boot profile.

The A500 ColdReboot case completes two startup sequences, retains the reboot-once marker, and leaves a complete second 22-check result. Its two passes are counted once in the matrix total. A500 stock uses 512 KiB Chip and 512 KiB slow RAM; A500+ and A600 have additional 1 MiB Chip/no-Fast runs. The A1000 profile has 512 KiB Chip plus 8 MiB Fast and uses direct ROM loading.

A3000 boots through its native WD SCSI controller with the 68030 MMU active. A4000 IDE is checked with and without the 68040 MMU. A4000T has a verified native chipset override and IDE boot; this does not establish its onboard SCSI compatibility. A600/A1200 use native Gayle ATA. A2000 boots through native trackdisk with its chipset override verified in the emulator log.

The focused CDFS regressions pass 29 checks each on stock CD32 and 68000 CDTV: sector crossings, odd offsets, bounded seeks/EOF, empty files, long mixed-case Rock Ridge paths, directory enumeration/locks, read-only failures and OpenFromLock. This retests the earlier 68000 alignment and lock-conversion fixes.

Both audio/disc-change runs pass 23 checks and measured PCM validation: 440/880 Hz left/right on disc A, 660/1320 Hz on B, and pause silence. Actual eject/insert events, empty-drive NoDisk, change generations, raw volume identity, DOS content replacement, AbortIO and natural completion are retained.

The multi-LUN workload verifies distinct 16/24/32/40 MiB images at 0:0, 0:1, 2:3 and 6:7, then writes all four before reading any back. Every output image must match its original SHA-256 after scratch restoration. Missing and out-of-range units are rejected. A separate target-6/LUN-7-only disk boots and persists all 22 DOS checks without a target-0 disk.

The first full r12 sweep passed the guest workload on every model, but the serial audit found controller completion timeouts on A4000, A4000 MMU and A4000T. The A3000 driver identified its motherboard solely by Fast RAM in 07000000..07FFFFFF, a range also populated by these emulator profiles. It then reset a nonexistent WD33C93/SuperDMAC. A4000T instead maps an NCR controller in the same DD0000 window.

Patch 0013 first checks the read-only VPOSR AGA identification bit, using the same test as upstream graphics.library. AGA models are excluded before any WD/SuperDMAC access. This preserves A3000 detection independently of CPU upgrades. The final matrix requires no A3000-SCSI messages on other model profiles and still verifies native A3000 boot, multi-LUN I/O and LUN-7-only boot. The initial diagnostic sweep remains in emulator/classic-r12-20261117 and is excluded from the passing final total.

No guest faults, controller completion timeouts or CD32 data-read failures occur in the accepted r13 runs. The emulator binary and guest fixtures are unchanged. Harness changes add explicit stock A500+/A600 profiles, reject controller faults even when DOS checks pass, and supply a repeatable bounded-concurrency matrix runner.

## Identity and reproduction

Current ROM package: `artifacts/classic-r13/`; CDTV uses its separately F00000-linked extension in `artifacts/classic-r13/cdtv/`. General extension address is E00000; both main banks use F80000. The component resident scans still contain cdfs-handler and exclude cdrom-handler. CDFS source retains APL 1.1 and its notices. The earlier open-CDFS r12 banks remain preserved in artifacts/open-cdfs/.

- General main SHA-256: `a90d6ce067ccb362c5908a733ebbb16f81eb10fb99be107dc8ad00f91f202195`; extension: `c4d2fe752d30ee3fd1effdb2ffc9834d1060e00c5b1b5cdf3e45585614670157`.
- CDTV main SHA-256: `7f6c37cabc111de78787c2d00e1933df4d18d17fd7500791c6cc15a480187f4d`; extension: `6fbd052e6587b6f197b43da939d5c2b6cfa9355eb86f2d5d36a66dd6267dacae`.
- Test engine SHA-256: `66b8422cc84ebd1a09ed0aae2bd9d651aa92efeff05fc2079dcc3e11290667c1` (pinned FS-UAE plus the two recorded emulator patches).

AROS base revision: `656d2825b63dce8e3acca5e139197864169dc209`, with recorded patches 0001 through 0013. [Patch 0013](../patches/0013-a3000-model-detection.patch) contains the AGA exclusion. The [general ROM manifest](../artifacts/classic-r13/build-manifest.json) and [CDTV manifest](../artifacts/classic-r13/cdtv/build-manifest.json) record the complete patch series, compiler, checksums, resident inventories, licensing notices and component link evidence.

[Complete machine-readable matrix](emulator/classic-r13-20261117/compatibility.json), [execution plan](emulator/classic-r13-20261117/matrix-plan.json), and [combined compatibility index](emulator/compatibility.json). Each run retains private ROM snapshots, input identities, emulator config/log, native guest results and three screenshot hashes. Screenshots support the boot checks; the matrix does not establish a full GUI application suite.

```powershell
# Build using the pinned source and the recorded patch series:
wsl -d Ubuntu -- bash -lc "AROS_SOURCE_DIR=/home/jsopanen/.cache/amigarom/aros-source AROS_BUILD_DIR=/home/jsopanen/.cache/amigarom/aros-build JOBS=12 bash /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/build_aros.sh --with-cpu=68000 --with-serial-debug"
wsl -d Ubuntu -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/record_aros_build.py
wsl -d Ubuntu -- bash -lc "AROS_CDTV_OUTPUT_DIR=/mnt/c/Users/jsopanen/Development/AMIGAROM/artifacts/classic-r13/cdtv bash /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/link_cdtv_variant.sh"
wsl -d Ubuntu -u root -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/run_classic_matrix.py --output /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/classic-fresh --jobs 4
wsl -d Ubuntu -- python3 /mnt/c/Users/jsopanen/Development/AMIGAROM/tools/write_classic_report.py --directory /mnt/c/Users/jsopanen/Development/AMIGAROM/analysis/emulator/classic-fresh
```

The runner requires a fresh output directory, copies all writable disks, freezes each ROM input, and runs emulators as jsopanen inside private WSL mount/Xvfb namespaces. The report validator requires the exact bank and emulator hashes, explicit ROM-load CRC evidence, expected CPU/chipset and memory settings, all guest results, media integrity and audio measurements. Earlier reports retain their original dates and hashes.

## Remaining limits

- Emulator validation only. Physical hardware, electrical timing, socket layouts and flash delivery remain untested. Packages contain two 512 KiB banks rather than a stock 512 KiB socket image.
- A1000 is tested with 8 MiB Fast RAM and direct ROM loading. Its original bootstrap/WCS loading and unexpanded 512 KiB configuration are not validated.
- A2000/A4000T use verified chipset_compatible overrides on FS-UAE base presets. A2000 boots native floppy; A4000T uses IDE. Separate A2000 controllers and native A4000T SCSI are untested.
- The guest workloads test boot, core Exec/DOS/timer calls, persisted filesystem I/O and the stated CD/SCSI features. They do not establish arbitrary AmigaOS application, game, accelerator or 68060 compatibility.
- The nonzero-LUN backend is an experimental separate FS-UAE patch; stock FS-UAE rejects nonzero hardfile LUNs. Positive coverage remains target 0/LUN 1, target 2/LUN 3 and target 6/LUN 7. Other controllers and save states are not validated.
- CD filesystem coverage is ISO9660 and tested Rock Ridge names; Joliet/HFS/multi-session, malformed discs, audio analogue output, CD+G, MPEG and NVRAM remain untested.
