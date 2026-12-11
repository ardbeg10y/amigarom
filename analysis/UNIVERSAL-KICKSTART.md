# AROS Universal Kickstart compatibility

## r6

On 11 December 2026, the r6 images passed all 788 guest checks across 33
combined-ROM classic emulator runs (including 68010/68020/68030/68040/68060
profiles, A500–A4000T, CD32, and CDTV), 5/5 clean-build regression profiles,
simultaneous 4-volume DOS tests on A4000T NCR and A3000 WD multi-LUN, explicit
peripheral checks (`a1200`, `a600`, `a4000-mmu`, `a500plus`), and 20/20
Exec/Timer/DOS/Intuition/GadTools ABI checks (`a500plus`, `a1200`, `a4000-mmu`,
`a4000-060`).
[r6 ROM and setup](../artifacts/universal-kickstart-r6/README.md) ·
[r6 matrix](emulator/universal-kickstart-r6/compatibility.json) ·
[r6 checksums](../artifacts/universal-kickstart-r6/SHA256SUMS) ·
[r6 license inventory](../artifacts/universal-kickstart-r6/LICENSE-INVENTORY.json).

## r5

On 7 December 2026, the r5 images passed all 656 guest checks across 27
classic emulator runs. On the emulated A4000, Deluxe Paint V drew with
the mouse, saved an ILBM, cleared the canvas and reopened the image.
DPlayer played the bundled animation and returned to the shell.
[r5 ROM and setup](../artifacts/universal-kickstart-r5/README.md) ·
[r5 matrix](emulator/universal-kickstart-r5/compatibility.json) ·
[Application results](APPLICATION-COMPATIBILITY.md).

## r4

On 25 November 2026, the r4 images passed all 656 guest checks in 27
classic emulator runs. With the included AROS disk libraries, Deluxe
Paint V completed a draw, save and reopen test, and DPlayer played the
bundled animation and returned to the shell.
[r4 packages](../artifacts/universal-kickstart-r4/README.md) ·
[r4 matrix](emulator/universal-kickstart-r4-planar/compatibility.json) ·
[Application results](APPLICATION-COMPATIBILITY.md).

## r3

The release provides a 1 MiB combined Kickstart image for A500, A500+, A600,
A1000, A1200, A2000, A3000, A4000, A4000T and CD32. CDTV has a companion
image linked for its extension address. Both use the standard UAE combined
format. r3 corrects native floppy disk-change handling and CD32 audio
completion on eject. Alien Breed 3D still reaches the manual-code prompt
from the original CD32 disc. [ROM files and setup](../artifacts/universal-kickstart-r3/README.md) ·
[Disc operation tests](DISC-OPERATIONS.md) · [Game and demo results](GAMES-AND-DEMOS.md).

### Emulator results

On 24 November 2026, **27 matrix runs passed 656 guest checks**. Four
supplemental runs passed 90 more checks. The validator checked the exact ROM
snapshot, main-bank CRC, runtime extension mapping, CPU and MMU, and memory
configuration. Each profile loaded its image through `kickstart_file`.
[r3 machine-readable results](emulator/universal-kickstart-r3/compatibility.json) ·
[r2 results](emulator/universal-kickstart-r2/compatibility.json) ·
[r1 results](emulator/universal-kickstart-r1/compatibility.json) ·
[Emulator build](emulator/emulator-deadline-build.json).

| System | Verified boot and coverage |
| --- | --- |
| A500 and A500+ | Native floppy with stock and expanded memory. A500 also passed guest-initiated reboot. |
| A1000 | Native floppy with 512 KiB Chip RAM alone and with 8 MiB Fast RAM. Both profiles use direct emulator ROM loading. |
| A2000 | Native floppy with the A2000 chipset profile and 8 MiB Fast RAM. |
| A600 and A1200 | Native Gayle IDE with RDB disks. A600 also passed with 1 MiB Chip RAM and no Fast RAM. |
| A3000 | Native WD SCSI, with four isolated target/LUN combinations and boot from target 6/LUN 7 alone. |
| A4000 | Native IDE with and without the 68040 MMU. |
| A4000T | Native IDE and NCR SCSI. SCSI boot passed with and without the 68040 MMU, and from target 6 alone. Four-target reads and writes preserved isolation. |
| CD32 and CDTV | Native CD boot, ISO9660 and Rock Ridge reads, stereo CD audio, pause silence, and eject/insert with changed disc contents. CDTV passed with and without Fast RAM. |

The supplemental runs cover direct-ROM A1000 with 512 KiB Chip RAM and native
A500 floppy, CD32 CD and CDTV CD boot on unpatched FS-UAE 3.2.35. Nonzero SCSI
LUN coverage uses the workspace's patched FS-UAE. [A1000 run](emulator/universal-kickstart-probes-r3/a1000-stock/run.json) ·
[NCR multi-target run](emulator/universal-kickstart-r3/a4000t-ncr-multi/run.json) ·
[CD32 PCM analysis](emulator/universal-kickstart-r3/cd32-audio/audio-analysis.json) ·
[CDTV PCM analysis](emulator/universal-kickstart-r3/cdtv-stock-audio/audio-analysis.json).

Two r2 display tests on A500 and CD32 each passed four guest
checks. The same tests on r1 reproduced the DMA and Copper-list failures.
[A500 display test](emulator/game-demo-fixes-20261124/a500-stock-display-r2/guest-serial.log) ·
[CD32 display test](emulator/game-demo-fixes-20261124/cd32-display-r2/guest-serial.log).

Both images place the extension in the first 512 KiB and the reset bank in the
second. The packager verifies the source bank hashes, Kickstart checksums and
resident addresses. FS-UAE maps the shared image's extension at `$E00000` and
the CDTV image's extension at `$F00000`. The reset bank executes at `$F80000`.
[Image manifest](../artifacts/universal-kickstart-r3/manifest.json) ·
[FS-UAE ROM settings](https://fs-uae.net/docs/kickstart-roms/).

In an r1 control run, the shared image failed during CDTV's Exec bootstrap when
FS-UAE mapped its extension at `$F00000`. The companion image booted and
passed the CD workload with the same machine settings.
[Shared-image control](emulator/universal-kickstart-probes-r1/cdtv-shared-rom-control/guest-serial.log) ·
[CDTV companion run](emulator/universal-kickstart-r3/cdtv-stock/run.json).

Physical ROM adapters and sockets, original A1000 Kickstart disk loading, and
broad AmigaOS application compatibility remain open. Power Mac G5 uses its own
PPC64 boot image because these Kickstart banks execute Motorola 68k code.
[Native PPC64 build](../artifacts/powermac-ppc64-r4/README.md).

### Reproduce

Run from WSL at the workspace root. Use fresh output directories. The matrix
runs as WSL root so each emulator can start in its own mount namespace under
the regular workspace account. The first command uses the staged r3
source-built banks and utilities. You can also run the matrix directly on
the existing r3 package by using it as the value of `--artifacts`.

~~~sh
python3 tools/package_kickstart.py \
  --source "$HOME/.cache/amigarom/universal-kickstart-r3-banks" \
  --output "$PWD/artifacts/kickstart-fresh"
sudo python3 tools/run_classic_matrix.py --combined-roms \
  --artifacts "$PWD/artifacts/kickstart-fresh" \
  --output "$PWD/analysis/emulator/kickstart-fresh" \
  --emulator /home/jsopanen/.cache/amigarom/fs-uae-deadline-source/fs-uae \
  --jobs 6
python3 tools/write_kickstart_report.py "$PWD/analysis/emulator/kickstart-fresh"
~~~

For AROS source builds and the CDTV link recipe, see the
[classic build report](BUILD-AND-EMULATION.md) ·
[r3 AROS inputs](../artifacts/universal-kickstart-r3/aros-build-manifest.json) ·
[r3 CDTV inputs](../artifacts/universal-kickstart-r3/cdtv-build-manifest.json).
