# AROS Universal Kickstart game and demo tests

The r3 follow-up reached gameplay in Project X, Apidya, Alien Breed 3D
and Stunt Car Racer. It also tested the Archon games with direct floppy
boot and WHDLoad. [Hard game and audio/graphics results](HARD-GAMES.md).
Deluxe Paint V and DPlayer have a separate
[application compatibility report](APPLICATION-COMPATIBILITY.md).

## Hardwired and additional demos on r3

Hardwired now plays from native floppy images. Insert disk 2 in DF0 and
press the right mouse button to make the demo start reading it. Cold boots
reproduced the result on AROS r3 and original Kickstart 1.3. The expanded
suite covers Copper Master, Enigma, Nexus 7, Desert Dream and Eon.
[Hardwired profile and results](HARD-DEMOS.md).

## Follow-up with Universal Kickstart r2

**Alien Breed 3D now displays the manual-code screen on a stock CD32 profile
with the original disc and 2 MiB of Chip RAM.** The game was still running
behind the black screen on r1. FS-UAE showed that the graphics driver had
cleared the bitplane DMA enable bit when blanking the system view. The
driver also rewrote the second Copper-list pointer each frame with no system
view displayed. Patch 0022 preserves the incoming DMA state and publishes
the blank Copper list only when taking down the system display.
[r2 screen](emulator/game-demo-fixes-20261124/alienbreed3d-r2/062.0-screen.png) ·
[Original ROM screen](emulator/game-demo-fixes-20261124/alienbreed3d-ks31-hwregs/057.0-screen.png) ·
[r1 register capture](emulator/game-demo-fixes-20261124/alienbreed3d-aros-hwregs/emulator.log) ·
[Hardware reference](https://amigadev.elowar.com/read/ADCD_2.1/Hardware_Manual_guide/node0170.html) ·
[Source patch](../patches/0022-amiga-display-handoff.patch).

The focused guest test detected both faults on r1 on A500 and CD32. r2
preserved both raster DMA states across `LoadView(NULL)`, let a guest
Copper list continue raising interrupts on subsequent frames and restored
the original system view. The Copper-only test build passed its focused
test while Alien Breed 3D still showed a black screen.
[Guest test source](../tools/guest_copper_handoff.c) ·
[CD32 r1 serial results](emulator/game-demo-fixes-20261124/cd32-display-r1/guest-serial.log) ·
[CD32 r2 serial results](emulator/game-demo-fixes-20261124/cd32-display-r2/guest-serial.log) ·
[A500 r2 serial results](emulator/game-demo-fixes-20261124/a500-stock-display-r2/guest-serial.log).

The emulated CD32 directional pad changed the on-screen digit on r2 and
the original ROM. The test stopped at code entry.
[Before input](emulator/game-demo-fixes-20261124/alienbreed3d-pad-r2/043.0-before-pad.png) ·
[After Up](emulator/game-demo-fixes-20261124/alienbreed3d-pad-r2/049.0-after-up.png) ·
[FS-UAE gamepad mapping](https://fs-uae.net/docs/keyboard-joystick-emulation/).

**Project X Special Edition '93 needs a longer startup capture.** The same
A500 PAL profile and preservation IPFs reached the opening on both ROMs.
In the longer r1 and Kickstart 1.3 runs, the two screens matched exactly
at the 192-second opening and the 291-second game menu. The AROS run showed
`ACCESSING DISK` at 147 seconds, compared with 95 seconds on Kickstart 1.3.
[r1 menu](emulator/game-demo-fixes-20261124/projectx-long-aros/291.0-screen.png) ·
[r2 menu](emulator/game-demo-fixes-20261124/projectx-long-r2/291.0-screen.png) ·
[Kickstart 1.3 menu](emulator/game-demo-fixes-20261124/projectx-long-ks13/291.0-screen.png) ·
[Repeat configuration](emulator/game-demo-fixes-20261124/plan-extended.json).

**Hardwired plays through WHDLoad.** On an A1200 PAL profile with 2 MiB Chip
and 4 MiB Fast RAM, both AROS and Kickstart 3.1 played later demo scenes
through the 224-second capture with the published Hardwired install and
WHDLoad 20.1. The original ADFs still stayed on the disk 2 prompt on both r1
and Kickstart 1.3 after the emulated DF0 disk change, including on an A500+
profile with 1 MiB Chip RAM.
[WHDLoad package](https://www.whdload.de/demos/CrionicsSilents_Hardwired.html) ·
[r2 late frame](emulator/game-demo-fixes-20261124/hardwired-whd-r2/224.0-screen.png) ·
[Kickstart 3.1 late frame](emulator/game-demo-fixes-20261124/hardwired-whd-ks31/224.0-screen.png) ·
[Direct-floppy control](emulator/game-demo-fixes-20261124/hardwired-ecs-ks13/run.json).

The disk images from the WHDLoad author's ready-to-install archive also
stayed at the prompt when booted directly. This retest started with disk 2
in DF1 and inserted the same image in DF0 after the prompt on both r2 and
Kickstart 1.3.
[r2 disk swap](emulator/game-demo-fixes-20261124/hardwired-install-raw-r2/run.json) ·
[Kickstart 1.3 disk swap](emulator/game-demo-fixes-20261124/hardwired-install-raw-ks13/run.json).

The disc-operation follow-up repeated the Hardwired test with separate
eject and insert actions and an empty interval. Both ROMs reached the
request for disk 2 and neither reached later playback.
[Disc operation report](DISC-OPERATIONS.md).

Six additional r2 retests reproduced the earlier working checkpoints.
Apidya reached level one. Archon and Archon II reached their boards under
WHDLoad with the genuine nested Kickstart 1.3. 9 Fingers, State of the Art
and Roots 2.0 reached later demo scenes.
[Follow-up captures and hashes](emulator/game-demo-fixes-20261124/evidence.json) ·
[Classic emulator matrix](UNIVERSAL-KICKSTART.md).

## Original r1 test suite

Tested on 24 November 2026 with Universal Kickstart r1 and FS-UAE 3.2.35.
The 43 emulator launches cover nine titles, paired controls and follow-up runs.
Each paired test used the same media and hardware settings with AROS and the
appropriate original Kickstart. The evidence records the ROM actually mapped
by FS-UAE, emulator and media hashes, frame checkpoints and captured audio.
[Run evidence](emulator/game-demo-20261124/evidence.json) ·
[Kickstart package](../artifacts/universal-kickstart-r1/README.md).

| Title and path | AROS r1 | Original Kickstart control |
| --- | --- | --- |
| 9 Fingers, A500 PAL, both floppies | Played successive animation and audio scenes through the 190-second capture. | Kickstart 1.3 played the corresponding later sections. [AROS frame](emulator/game-demo-20261124/9fingers-aros/190.0-screen.png) · [Control frame](emulator/game-demo-20261124/9fingers-ks13/190.0-screen.png). |
| State of the Art, A500 PAL | Stalled on a solid color with 512 KiB Chip and 512 KiB slow RAM. | Kickstart 1.3 also stalled in that configuration. [AROS frame](emulator/game-demo-20261124/sota-aros/165.0-screen.png) · [Control frame](emulator/game-demo-20261124/sota-ks13/165.0-screen.png). |
| State of the Art, A500+ PAL with 1 MiB Chip RAM | Played the title sequence and multiple main animation and audio scenes through 180 seconds. | Kickstart 1.3 played the same sections on this profile. The profile changes the chipset and memory layout together. [AROS frame](emulator/game-demo-20261124/sota-ecs-aros/180.0-screen.png) · [Control frame](emulator/game-demo-20261124/sota-ecs-ks13/180.0-screen.png). |
| Roots 2.0, A1200 AGA | Played the AGA effects and later scenes through 165 seconds. | Kickstart 3.1 r40.68 also reached the later scenes. [AROS frame](emulator/game-demo-20261124/roots2-aros/165.0-screen.png) · [Control frame](emulator/game-demo-20261124/roots2-ks31/165.0-screen.png). |
| Hardwired, A500 PAL | Reached the second-disk prompt. FS-UAE confirmed inserting disk 2 in DF0, and the repeat capture stayed at the prompt. | Kickstart 1.3 also stayed at the prompt in the repeat with the same swap and mouse input. Playback beyond the swap remains open. [AROS run](emulator/game-demo-20261124/hardwired-df0-aros/run.json) · [Control run](emulator/game-demo-20261124/hardwired-df0-ks13/run.json). |
| Archon, raw NTSC floppy from the supplied WHDLoad archive | Showed the Electronic Arts logo, then raised an illegal-instruction error. | Kickstart 1.3 also raised an illegal-instruction Guru after the logo. [AROS frame](emulator/game-demo-20261124/archon-aros/038.0-screen.png) · [Control frame](emulator/game-demo-20261124/archon-ks13/038.0-screen.png). |
| Archon II, raw NTSC floppy from the supplied WHDLoad archive | Showed the stereo notice, then raised an illegal-address error on both attempts. | Kickstart 1.3 stayed at the stereo notice through the attempted mouse and joystick input. [AROS frame](emulator/game-demo-20261124/archon2-input-aros/048.0-screen.png) · [Control frame](emulator/game-demo-20261124/archon2-input-ks13/048.0-screen.png). |
| Archon and Archon II, WHDLoad on A1200 | Both reached the board with the exact Kickstart 1.3 file inside WHDLoad and native NTSC timing. | Kickstart 3.1 r40.68 reached the boards using the same WHDLoad setup. [Archon board](emulator/game-demo-20261124/whd-archonntsc-native-aros/071.0-screen.png) · [Archon II board](emulator/game-demo-20261124/whd-archon2ntsc-native-aros/071.0-screen.png). |
| Apidya, A500 PAL, preservation IPFs | Started the first level with scrolling backgrounds and sprites after scripted input. | Kickstart 1.3 also entered the first level. An earlier modified ADF stayed on its added intro on both ROMs. [AROS gameplay](emulator/game-demo-20261124/apidya-ipf-aros/127.0-screen.png) · [Control gameplay](emulator/game-demo-20261124/apidya-ipf-ks13/127.0-screen.png). |
| Project X Special Edition '93, A500 PAL, preservation IPFs | The screen was still black at 127 seconds, and the audio capture had a signal in the final second. | Kickstart 1.3 had reached the opening planet scene. The cause of the display difference remains open. The modified ADF comparison reached the added intro on both. [AROS frame](emulator/game-demo-20261124/project-x-ipf-aros/127.0-screen.png) · [Control frame](emulator/game-demo-20261124/project-x-ipf-ks13/127.0-screen.png). |
| Alien Breed 3D, CD32 | Showed the title art, then went black on both the packaged FS-UAE and the workspace build. | Original CD32 main and extension r40.60 showed the manual-code screen. Gameplay remains untested for this title. [AROS frame](emulator/game-demo-20261124/alienbreed3d-aros/062.0-screen.png) · [Workspace emulator retest](emulator/game-demo-20261124/alienbreed3d-aros-patched/082.0-screen.png) · [Control frame](emulator/game-demo-20261124/alienbreed3d-ks31/062.0-screen.png). |

## What the ROM tests established

The WHDLoad Archon install names `kick34005.A500` and the matching RTB file.
Keeping the host Kickstart 3.1 and RTB fixed, substituting the AROS main bank
under that filename produced WHDLoad's `Invalid kickstart image` requester.
Using the genuine Kickstart 1.3 file on an AROS host reached both boards.
The initial forced NTSC switch on a PAL guest produced a display requester on
both hosts. Native NTSC timing let both continue.
[WHDLoad Archon instructions](https://www.whdload.de/games/Archon.html) ·
[Substitute ROM rejection](emulator/game-demo-20261124/whd-archonntsc-ks31-substitute/015.0-screen.png).

The local file labelled `kick12.rom` contained two identical copies of
Kickstart 1.3 r34.5. The captured run using it is an additional 1.3 run.
The original Archon floppy's behavior with genuine 1.2 remains open. WHDLoad's
installer author describes early-ROM and disk-protection issues with the
standalone release. [Author's Archon notes](https://www.whdload.de/games/Archon.html).

The visual results establish the checkpoints shown. They cover boot, selected
game boards and demo playback. Full playthroughs, audio fidelity and behavior
on real hardware remain open.

## Reproduction

The `plan-*.json` files beside the evidence record the media paths, hardware
and timed input. The runner hashes the ROMs and media and stages
writable WHDLoad drives in a temporary directory. Original ROMs and media are
kept in the local private fixture locations. The IPF runs use FS-UAE's official
CAPSImg 5.1.3 plugin. The first capture batch wrote ROM maps to FS-UAE's
internal log, which the evidence audit uses for those runs.
[Test runner](../tools/run_guest_titles.py) ·
[FS-UAE floppy settings](https://fs-uae.net/docs/floppy-disk-images/) ·
[CAPSImg download](https://fs-uae.net/plugins/) ·
[Spaceballs releases](https://spaceballs.untergrund.net/releases.html) ·
[Hardwired scene archive](https://files.scene.org/view/parties/1991/theparty91/amiga/demo/crionics-silents_hardwired.zip) ·
[Roots 2.0 release archive](https://files.scene.org/view/mirrors/amigascne/Groups/S/Sanity/SANITY-RootsV2.0.dms) ·
[Dream17 game downloads](https://dream17.abime.net/downloads.php?cat=2).

To build and run the small CD32 display test from the workspace root in WSL,
use the AROS build tools and a fresh output directory.

~~~sh
sdk="$HOME/.cache/amigarom/aros-build/bin/linux-x86_64/tools"
probe=$(mktemp -d)
mkdir -p "$probe/disc/C" "$probe/disc/S"
"$sdk/crosstools/m68k-aros-gcc" -Os -m68000 -msoft-float -static \
  tools/guest_copper_handoff.c -o "$probe/probe.elf"
"$sdk/elf2hunk" "$probe/probe.elf" "$probe/disc/C/CopperProbe"
printf 'Stack 32768\nC:CopperProbe\n' > "$probe/disc/S/Startup-Sequence"
genisoimage -quiet -R -iso-level 2 -V DISPLAY_PROBE -o "$probe/probe.iso" "$probe/disc"
sudo bash tools/run_emulator_wsl.sh cd32 --cd "$probe/probe.iso" \
  --emulator /usr/bin/fs-uae \
  --rom "$PWD/artifacts/universal-kickstart-r2/aros-universal-kickstart.rom" \
  --output "$PWD/analysis/emulator/display-handoff-retest" --seconds 22
~~~

The A500 counterpart uses the same `disc` directory with
`a500-stock --disk "$probe/disc" --serial-results`.
