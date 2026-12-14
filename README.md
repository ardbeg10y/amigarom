# AMIGAROM

Source build and emulator validation toward a universal open-source classic
68k Amiga ROM.

**AROS Universal Kickstart r6** passes all 788 guest checks across 33 combined-ROM
classic emulator runs (68000/68010/68020/68030/68040/68060, A500–A4000T, CD32,
and CDTV), 5/5 clean-build regression profiles, Desert Dream on A500+ 1 MiB Chip
RAM (`MaxLocMem`/`MaxExtMem`), simultaneous 4-volume DOS on A4000T NCR and A3000
WD multi-LUN (plus sparse target/LUN `1:0, 1:2, 3:4, 5:6`), explicit peripheral
checks (including Paula audio capture), and 20/20 Exec/Timer/DOS/Intuition/GadTools
ABI checks. It also includes 17 pre-split physical EPROM/Flash images, a full
linked-component license inventory (`cdvdfs_excluded: true`), and `SHA256SUMS`.
[r6 ROM files, physical images, and setup](artifacts/universal-kickstart-r6/README.md) ·
[Classic emulator compatibility](analysis/UNIVERSAL-KICKSTART.md) ·
[Disc operation tests](analysis/DISC-OPERATIONS.md).
The [application compatibility report](analysis/APPLICATION-COMPATIBILITY.md)
covers Deluxe Paint V and DPlayer, including the AROS library changes and
FS-UAE controls.
The game and demo tests include original Kickstart controls, the longer
Project X boot and Hardwired's native disk swap. [Game and demo results](analysis/GAMES-AND-DEMOS.md) ·
[Hardwired FS-UAE profile](artifacts/hardwired-fsuae/Hardwired.fs-uae) ·
[Demo music and graphics](analysis/DEMO-QUALITY.md).

The **Power Mac G5 PPC64 build** boots native 64-bit AROS in QEMU and includes
SCSIPrefs file validation and recovery. In r4, validation takes 31% less time
and recovery with a valid main file takes 60% less time in the QEMU RAM-disk
benchmark. The FAT suite passed 122 guest checks, including nine interrupted
recoveries. [PPC64 package and boot guide](artifacts/powermac-ppc64-r4/README.md) ·
[Optimization report](analysis/POWERMAC-PPC64-OPTIMIZATION.md).

The current **r24** package fixes SCSIPrefs retry after disk-full and short writes
on **A3000 WD and A4000T NCR SCSI**. A failed write removes its incomplete
destination so the next attempt can recover from the complete source. The suite
passed 570 checks across 64 emulator launches, covering 14 real OFS exhaustion
cases, 18 injected short writes and 32 fresh restarts. ROM banks, SCSIPrefs and
the installation guide are in `artifacts/prefs-r24/`.
[Disk-full and short-write report](analysis/SCSIPREFS-SPACE.md).

Earlier milestones cover native cache-flush failures, interrupted saves, NTSC
timing and MMU reset. [r23 flush-error report](analysis/SCSIPREFS-FAILURES.md),
[r22 recovery report](analysis/SCSIPREFS-RECOVERY.md), and
[r21 timing and reset report](analysis/NTSC-SCSI-PERSISTENCE.md).

See the prioritized [TODO list](TODO.md) for remaining implementation,
compatibility, hardware-delivery and release work.

The earlier [full classic matrix](analysis/CLASSIC-MATRIX.md) preserves its r13
hashes under `artifacts/classic-r13/`. The r21 regression sweep repeats all of
its A500/A500+, A600, A1000, A1200, A2000, A3000, A4000/A4000T and CD32/CDTV
cases. A stock A600 startup regression found during NCR development was fixed
by allocating target state only after controller detection.
The [earlier native A4000T SCSI report](analysis/A4000T-NATIVE-SCSI.md) preserves
r16 boot, read/write and target-isolation evidence in `artifacts/ncr-r16/`.
The [r17 storage recovery report](analysis/STORAGE-RECOVERY.md) preserves its
original 937 checks, cache-flush evidence and banks under `artifacts/storage-r17/`.
The [r18 DMA/cancellation report](analysis/DMA-CANCELLATION.md) preserves its
1,161 checks and original banks under `artifacts/cancel-r18/`.
The [r19 IRQ report](analysis/STORAGE-INTERRUPTS.md) preserves its original
1,309 checks and banks under `artifacts/irq-r19/`.
The [r20 deadline/storm report](analysis/SCSI-DEADLINES.md) preserves its
1,561 checks and banks under `artifacts/deadline-r20/`.

The build uses AROS CDFS / ISO9660 under APL 1.1. A3000 storage passes
independent I/O on LUNs 1, 3 and 7 and boots from target 6/LUN 7 alone using
the separately patched FS-UAE WD backend. The earlier [open CDFS and LUN
milestone](analysis/OPEN-CDFS-AND-LUNS.md) preserves its 200 checks and original
r12 banks under `artifacts/open-cdfs/`.

CDVDFS is excluded from these banks; the replacement filesystem has no
non-commercial restriction. Other upstream components retain their own
license notices. Stock packaged FS-UAE still rejects nonzero hardfile LUNs;
the included emulator patch supplies independent target/LUN backing.

The earlier [audio, media and SCSI milestone](analysis/AUDIO-MEDIA-SCSI.md)
retains its six configurations, 145 checks, original hashes and CDVDFS notice
under `artifacts/current/`. Those are historical results.

The [earlier native storage milestone](analysis/NATIVE-STORAGE.md) retains its
original ROM hashes and 112 checks across five configurations.

The earlier build passes 22 guest checks across 12 emulator configurations,
including A500 native floppy boot and an Exec reboot test. Those results retain
their original build hashes. CDTV has a separate extension-bank layout.

Read [the build and emulator report](analysis/BUILD-AND-EMULATION.md) for the
tested models, configurations, fixes, limits, artifact paths and reproduction.
Generated ROM banks and source manifests are under `artifacts/`.

The initial investigation catalogs the ROM collection at `G:\My Drive\AROSPPC`.
It maps Resident descriptors and AutoInit vectors, deduplicates dumps and
reconstructs split-chip images in memory. No original ROM binaries are included
in the distributable tooling.

Read [the initial analysis report](analysis/REPORT.md) for findings, provenance,
machine differences and the proposed AROS-based implementation path.

```powershell
python .\tools\rom_catalog.py 'G:\My Drive\AROSPPC' --output .\analysis
python .\tools\write_report.py
python -m unittest discover -s tools -v
```

Requires Python 3 and installed 7-Zip. Inputs are read only. Results are JSON
and CSV; raw reference copies and Ghidra analysis live under ignored `private/`.
See [the tool license](LICENSE). The original ROMs are not relicensed.

REA connected, but its Windows provider rejected raw m68k analysis. The report
records that limit explicitly. Seven bounded startup probes were instead run
with the installed Ghidra headless tool. Those are separate static evidence.

`tools/build_aros.sh` fetches the pinned source and submodules, applies the
recorded patch series and builds AROS in Linux/WSL. `tools/install_wsl_dependencies.sh`
lists the tested Ubuntu prerequisites. Test harnesses, guest test source and
CDTV link packaging are included under `tools/`.
The storage fault backend is a separate FS-UAE build. Its volatile cache and
post-DMA faults, IRQ-wire and slow-status/storm tests have independent opt-in
flags and use reserved fixture sectors; normal regression runs disable all four.
Simulated durability is not physical-drive proof.

The ROM packages contain two 512 KiB banks. Physical hardware and stock socket
delivery remain untested. Native storage coverage is limited to the targets
and configurations listed in the report. The A1000
test uses direct ROM loading rather than its original bootstrap/WCS path.
