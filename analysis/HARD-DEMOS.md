# Hardwired and timing-sensitive Amiga demos

Tested on 24 November 2026 with AROS Universal Kickstart r3 and stock FS-UAE
3.2.35. Each paired run used the same media, emulator, and machine profile.
The controls used Kickstart 1.3 r34.5 on A500 and A500+ and Kickstart 3.1
r40.68 on A1200. [Run evidence](emulator/hard-demos-20261124/evidence.json) ·
[ROM package](../artifacts/universal-kickstart-r3/README.md).

## Run Hardwired from floppy

1. Open the profile in FS-UAE. It uses the A500 OCS model with 512 KiB Chip
   and 512 KiB slow RAM, and boots Hardwired disk 1 from DF0.
2. At **Insert Hardwired Disk 2**, use **F12** to eject disk 1 and insert
   disk 2 in **DF0**, then return to the demo.
3. Press the **right mouse button** in the emulator window. The profile
   assigns the mouse to the Amiga's first controller port.

[Hardwired FS-UAE profile](../artifacts/hardwired-fsuae/Hardwired.fs-uae) ·
[FS-UAE disk swapping](https://fs-uae.net/docs/floppy-disk-images/).

Cold boots on r3 and Kickstart 1.3 both advanced into disk 2 after the
scripted right-click at 170 seconds. The prompt was still on screen just
before the click. Both showed the face and crescent scene at 182 seconds.
The r3 capture continued through the credits and the 3D spline sequence
at 315 seconds.
[r3 prompt](emulator/hard-demos-20261124/hardwired-native-r3/169.0-screen.png) ·
[r3 disk 2 frame](emulator/hard-demos-20261124/hardwired-native-r3/182.0-screen.png) ·
[Kickstart 1.3 disk 2 frame](emulator/hard-demos-20261124/hardwired-native-ks13/182.0-screen.png) ·
[r3 late disk 2 frame](emulator/hard-demos-20261124/hardwired-native-r3/315.0-screen.png).

The debugger found the running demo polling the mouse pin in `POTGOR`
with DF0 motor off. It only entered the disk loader after the button
state changed. From the same saved state with disk 2 already in DF0, a
right-click advanced the demo on both ROMs and a left-click left the
prompt up. The separate cold runs verified the input without a saved
state. The archived fixed disk 2 decompresses to the same bytes used in
the earlier tests. [Debugger log](emulator/hard-demos-20261124/hardwired-ocs-trace-r3/emulator.log) ·
[Right-click replay](emulator/hard-demos-20261124/hardwired-resume-r3-right/023.0-later.png) ·
[Left-click control](emulator/hard-demos-20261124/hardwired-resume-r3-left/023.0-later.png) ·
[Amiga controller register reference](https://amigadev.elowar.com/read/ADCD_2.1/Hardware_Manual_guide/node018B.html) ·
[Aminet disk 2 archive](https://ftp.fau.de/aminet/demo/mega/hardwired_d2.readme).

The profile points at local copies of the two disk images in
`private/hardwired-media`. It uses FS-UAE's `$CONFIG` path prefix so the
profile resolves the ROM and disk images on either Windows or WSL.
WHDLoad is also available and played later parts on r3.
[Profile path rules](https://fs-uae.net/docs/paths-and-directories/) ·
[WHDLoad replay](emulator/hard-demos-20261124/hardwired-whd-r3/310.0-screen.png).

## Other demos

| Demo | Result on Universal Kickstart r3 |
| --- | --- |
| **Copper Master** | The original Amiga executable ran on A500 OCS and reached the animated Copper effects on r3 and Kickstart 1.3. [r3 frame](emulator/hard-demos-20261124/copper-master-r3/166.0-screen.png) · [Original archive](https://demozoo.org/productions/123/). |
| **Enigma** | Native A500 floppy boot played through the windmill and subsequent scenes on both ROMs. [r3 frame](emulator/hard-demos-20261124/enigma-r3/195.0-screen.png) · [Scene archive entry](https://demozoo.org/productions/143/). |
| **Nexus 7** | The Amiga executable ran on A1200 with 2 MiB Chip and 4 MiB Fast RAM. Both ROMs reached the animated 3D scene at 260 seconds. [r3 frame](emulator/hard-demos-20261124/nexus7-r3/260.0-screen.png) · [Original archive](https://files.scene.org/view/parties/1994/theparty94/amiga/demo/nexus7.lha). |
| **Desert Dream** | r3 showed the memory requirement message on A500 with 512 KiB Chip and 512 KiB slow RAM. On A500+ with 1 MiB Chip RAM and both disks attached, r3 (`Exception 3 (3973 ef2) at ef2 -> fe52fc`) and r5 (`Exception 3 (3973 ef2) at ef2 -> fe5498`) hit the same address error and restarted before the 307-second capture. Universal Kickstart r6 (`0031-m68k-chip-maxlocmem-maxextmem.patch`) fixed the bug and reached the post-pyramid scroller at 307 seconds with zero exceptions, matching Kickstart 1.3. [r3 expanded frame](emulator/hard-demos-20261124/desert-dream-one-mib-chip-r3/250.0-screen.png) · [r3 restart log](emulator/hard-demos-20261124/desert-dream-one-mib-chip-r3/emulator.log) · [Kickstart 1.3 later frame](emulator/hard-demos-20261124/desert-dream-one-mib-chip-ks13/307.0-screen.png) · [Scene archive entry](https://demozoo.org/productions/142/). |
| **Eon, party version** | r3 displayed `FASTMEM REQUIRED` on the A500 slow RAM profile. The A500 with 1 MiB additional Fast RAM and the A500+ with 1 MiB Chip RAM stalled before later playback on both r3 and r5. Kickstart 1.3 reached disk 2 scenes on both expanded profiles using the same swap input. [r3 stock frame](emulator/hard-demos-20261124/eon-pilot-r3/055.0-screen.png) · [Kickstart 1.3 disk 2 frame](emulator/hard-demos-20261124/eon-one-mib-chip-ks13/312.0-screen.png) · [Release notes](https://files.scene.org/view/parties/2019/revision19/amiga-demo/tbl_eon_party_version.zip). |

An independent bootblock probe measured the largest available Fast
allocation on the same 512 KiB Chip and 512 KiB slow RAM profile. r3 had
380,440 contiguous bytes available at boot. Kickstart 1.3 had 498,992.
Eon's bootblock asks for a contiguous 400 KiB allocation after allocating
400 KiB of Chip RAM. The probe reproduced that allocation failure on r3.

On the expanded profiles (A500+ 1 MiB Chip and A500 512 KiB Chip + 512 KiB
Slow + 1 MiB Fast), `eon-bootblock.bin` copies `0x3a0` bytes (`0x060..0x400`)
into Chip RAM, sets `A4 = ChipMem + 0x3a0 + 0x80`, and sets `A7 = A4`
(`0x064`: `MOVEA.L A4,A7`), leaving only `128` bytes (`0x80`) of stack above
the relocated bootblock. Kickstart 1.3's `DoIO()` and `AllocMem()` stay within
those 128 bytes, whereas AROS's `DoIO()`/`AllocMem()` call stack grows 240–280
bytes downward into the bootblock's relocated constants (`0x3f0..0x3ff`) and
`A5` struct (`0x368`). That overwrites the `0x3f4` size (`0x00006384`) with
stack data (`0x0BA80000` on 1 MiB Fast, `0x8F500000` on 1 MiB Chip), causing
the bootblock's LZ4 decruncher (`0x1bc`) to overrun memory and stall/fault
(`0x0000405A` / `0x000250AA`).

On the A500+ 1 MiB Chip RAM profile, Desert Dream's startup routine
(`0x0007C854..0x0007C878`) reads `ExecBase->MaxLocMem` (`+0x3e`) and
`ExecBase->MaxExtMem` (`+0x4e`), subtracts `0x00080000` (512 KiB), and stores
the results at `$00000104` and `$00000100` before clearing `$4`. On Kickstart
1.3, `$00000100` and `$00000104` both hold `0x00080000` at `t=20`. On r5
(`ExecBase` at `0x00000978`), both `+0x3e` (`0x09B6`) and `+0x4e` (`0x09C6`)
are `0x00000000`, so both `$00000104` and `$00000100` become `0xFFF80000`.
When the demo transitions past the pyramid scene, `0x0004001A` (`MOVEA.L
$00000100,A0`) copies `0x8b00` longs from `0xFFF80000` (24-bit Kickstart ROM
`0x00F80000`) into `0x00001532`, overwriting the Protracker module area
(`0x19C0..0x39B0`) with ROM code (`0x00F8048E..`). On the next Level 6 CIA-B
interrupt (`0x00000CD0`), the Protracker replay routine reads a byte from
`0x000019D4` that decodes to sample `0x22`, indexes past the 31-entry table at
`0x00000E7C` into its own code at `0x00000EC0` (`D2 = 0x0001`), and faults at
`0x00000EF0` (`MOVE.W (A3,D2.W),(A4,$0008)`, `A3 = 0x0000152A`) reading odd
address `0x0000152B` (`Exception 3 (3973 ef2) at ef2 -> fe5498`).
[r3 probe](emulator/hard-demos-20261124/boot-memory-r3/emulator.log) ·
[Kickstart 1.3 probe](emulator/hard-demos-20261124/boot-memory-ks13/emulator.log).

The [music and graphics comparison](DEMO-QUALITY.md) measures stereo audio
and compares matching scenes with the original Kickstart captures.
