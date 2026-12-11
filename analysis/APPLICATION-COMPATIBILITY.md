# Classic Amiga application compatibility

## Universal Kickstart r5

Tested on 7 December 2026 in FS-UAE 3.2.35 on an A4000 with a 68040 MMU,
2 MiB Chip RAM and 8 MiB Fast RAM. The guest used the r5 ROM and its two
companion AROS disk libraries. [ROM and setup](../artifacts/universal-kickstart-r5/README.md).

- **Deluxe Paint V 5.2.** Mouse drawing passed after the bitmap ownership
  fix. The test drew a stroke, saved it through Save Picture, cleared the
  canvas and reopened the same file through Load Picture. A host decoder
  found 97 stroke pixels in the 640×256, eight-plane ILBM. The stroke area
  matched pixel for pixel after reopening. An independent run also saved
  and reopened a mouse-drawn stroke through ARexx. [Mouse stroke](emulator/dpaint-20261207/dpaint-requester-drawn.png) ·
  [Canvas cleared with CLR](emulator/dpaint-20261207/dpaint-requester-cleared.png) ·
  [Reopened through the requester](emulator/dpaint-20261207/dpaint-requester-reopened.png) ·
  [Requester-generated ILBM](emulator/dpaint-20261207/dpaint-requester.iff) ·
  [ARexx command results](emulator/dpaint-20261207/roundtrip.log).
- **Original Kickstart 3.1 requester control.** On 8 December the same
  Deluxe Paint binary and an A4000/040 drew a stroke, saved it through
  Save Picture, cleared the canvas with Shift+K and reopened it through Load
  Picture. A host decoder found 141 stroke pixels in the 640×256, eight-plane
  ILBM. The canvas matched the saved state pixel for pixel after reopening,
  and the cleared canvas matched the blank canvas. Original Kickstart did not
  respond to the scripted relative mouse motion used on r5, so this control
  moved the pointer with the keyboard. A first attempt saved a blank canvas
  and a lowercase `k` did not clear; neither is counted.
  [Drawn](emulator/dpaint-20261208/ks31-requester-drawn.png) ·
  [Save Picture](emulator/dpaint-20261208/ks31-requester-save.png) ·
  [Cleared](emulator/dpaint-20261208/ks31-requester-cleared.png) ·
  [Reopened](emulator/dpaint-20261208/ks31-requester-reopened.png) ·
  [ILBM](emulator/dpaint-20261208/ks31-requester.iff) ·
  [Evidence](emulator/dpaint-20261208/evidence-runs.json).
- **Save Picture activation.** Right Amiga+S with the pointer over the
  canvas hides the toolbar and shows a busy pointer. Original Kickstart 3.1
  and r5 behave the same way, and Escape restores the toolbar on both, so
  this is not an r5 regression. Deluxe Paint sets `WFLG_RMBTRAP` while the
  pointer is over the canvas (`0x53f56`) and clears it over the title bar
  (`0x53f4a`). With `WFLG_RMBTRAP` set, Intuition passes Right Amiga+S as
  `IDCMP_RAWKEY` instead of `IDCMP_MENUPICK`, and DPaint's rawkey table
  (`0x172fc`) falls back (`0x173ac`) to `(0x53, 0)` = Show Page (`0x2e330`),
  which hides the toolbar (`0x2eeae`), sets the pointer (`0x31f02`), and waits
  until click or Escape. Invoking the shortcut from the title area opened the
  requester on both ROMs.
  [r5 over canvas](emulator/dpaint-20261208/r5-over-canvas-shortcut.png) ·
  [Kickstart 3.1 over canvas](emulator/dpaint-20261208/ks31-over-canvas-shortcut.png) ·
  [r5 after Escape](emulator/dpaint-20261208/r5-over-canvas-after-escape.png) ·
  [Kickstart 3.1 after Escape](emulator/dpaint-20261208/ks31-over-canvas-after-escape.png) ·
  [r5 Save Picture](emulator/dpaint-20261207/dpaint-requester-save.png).
- **r5 68020 and 68030 requester controls.** Using the keyboard-driven pointer,
  the same Save Picture -> `Shift+K` -> Load Picture round trip succeeded on
  Universal Kickstart r5 under both A4000/68030 (`dpaint-r5-68030-keymouse`:
  `5,166`-byte ILBM, 640x256, 8 planes, 136 non-zero pixels, SHA-256
  `1859652e...dfc3`) and A1200/68020 (`dpaint-r5-68020-keymouse3`: `5,266`-byte
  ILBM, 640x256, 8 planes, 161 non-zero pixels, SHA-256 `0d045e36...1f48c`).
  Both `cleared == blank` and `reopened == saved` matched pixel-for-pixel on
  crop `560x400+30+95` with zero guest failure strings.
  [68030 stroke](emulator/dpaint-20261208/r5-68030-stroke.png) ·
  [68030 reopened](emulator/dpaint-20261208/r5-68030-reopened.png) ·
  [68020 stroke](emulator/dpaint-20261208/r5-68020-stroke.png) ·
  [68020 reopened](emulator/dpaint-20261208/r5-68020-reopened.png).
- **DPlayer.** Played distinct frames from `DoggieOutline.anim` and
  returned to the shell after `TIME 15`. The shell echoed the next key.
  [First frame](emulator/dpaint-20261207/dplayer-frame.png) ·
  [Later frame](emulator/dpaint-20261207/dplayer-frame-two.png) ·
  [Shell](emulator/dpaint-20261207/dplayer-shell.png).

r5 verifies a classic planar bitmap’s address against graphics.library’s
allocation list before it reads private bitmap data. This prevents a copy
of the public bitmap header from making `BltBitMap()` read past the copy.
The repeated mouse sequence survived the operation that faulted on r4.
[Bitmap ownership patch](../patches/0030-m68k-planar-bitmap-ownership.patch) ·
[Run, file and comparison evidence](emulator/dpaint-20261207/evidence.json).

## Universal Kickstart r4

Tested on 25 November 2026 in FS-UAE 3.2.35 on an A4000 with a 68040,
2 MiB Chip RAM and 8 MiB Fast RAM. These tests used the r4 ROM and its
companion AROS `asl.library` and `iffparse.library` on the boot volume.
[ROM and libraries](../artifacts/universal-kickstart-r4/README.md) ·
[Evidence and file identities](emulator/dpaint-20261125/evidence.json).

- **Deluxe Paint V 5.2.** Cancel returned to the shell, which echoed the
  next key. With the PAL 640×256, 256-colour canvas open, mouse input changed
  canvas pixels without triggering the former memory alert. The ARexx
  round trip drew a line, saved `roundtrip.iff`, cleared the canvas and
  reopened the same ILBM. A host decoder found all 171 line pixels in the
  file. The line area matched pixel for pixel before saving and after
  reopening. The clear capture retained six display pixels near the last
  endpoint. [Command results](emulator/dpaint-20261125/roundtrip.log) ·
  [Drawn line](emulator/dpaint-20261125/dpaint-drawn.png) ·
  [Cleared canvas](emulator/dpaint-20261125/dpaint-cleared.png) ·
  [Reopened line](emulator/dpaint-20261125/dpaint-reopened.png) ·
  [Generated ILBM](emulator/dpaint-20261125/roundtrip.iff).
  The Save Picture requester saved a blank canvas in a separate run. A
  requester-based save and reopen after mouse drawing remains open.
- **DPlayer.** Played distinct frames of `DoggieOutline.anim`, exited after
  the configured playback time and returned to a responsive shell. Both
  disk libraries came from the AROS build.
  [Playback frame](emulator/dpaint-20261125/dplayer-frame.png) ·
  [Later frame](emulator/dpaint-20261125/dplayer-frame-two.png) ·
  [Shell after exit](emulator/dpaint-20261125/dplayer-shell.png).

The ROM synchronously removes the lowlevel input handler before freeing
its state. For small classic tasks that own an unprimed stack, Exec
provides extra stack space. AROS planar bitmaps keep the classic padding
word zero so Deluxe Paint uses `FreeBitMap()` for buffers it got from
`AllocBitMap()`. The disk libraries preserve the caller's A4 for legacy
IFF hooks and provide writable ASL filename and drawer buffers.
[Source and build manifest](../artifacts/universal-kickstart-r4/aros-build-manifest.json).

To repeat the ARexx test, compile [`guest_dpaint_roundtrip.c`](../tools/guest_dpaint_roundtrip.c)
with `m68k-aros-gcc -Os -m68000 -msoft-float -static` and link with
`-lrexxsyslib`. Start it asynchronously before launching Deluxe Paint on a
writable test drive with a `SYS:Output` directory. After the canvas opens,
create the `draw`, `save`, `clear` and `reopen` files in `SYS:Output` one
at a time. `roundtrip.log` records command completion and `roundtrip.iff`
contains the saved image. Pass `MOUSE` and draw with the mouse before
creating the `save` trigger to test a mouse-drawn stroke.

## Universal Kickstart r3 baseline

Tested on 24 November 2026 in FS-UAE 3.2.35 on an emulated A4000 with a
68040, 2 MiB Chip RAM and 8 MiB Fast RAM. The original control used
Kickstart 3.1 r40.70 and Workbench 3.1 disk libraries. The r3 control used
the matching AROS disk libraries. The Deluxe Paint 5.2 executable and
DPlayer animation were identical across the corresponding ROM runs.
[Run and file hashes](emulator/dpaint-20261124/evidence.json).

### Deluxe Paint V 5.2

- **Startup and drawing.** Both ROMs reached the PAL 640×256, 256-colour
  format dialog. Original Kickstart opened the canvas and drew a stroke
  from scripted pointer input. r3 rendered the full canvas in one clean
  start. In the timed drawing run it showed the screen title while the
  toolbar and drawing response remained absent. [Original stroke](emulator/dpaint-20261124/ks31-stroke.png) ·
  [r3 full canvas](emulator/dpaint-20261124/r3-canvas.png) ·
  [r3 drawing checkpoint](emulator/dpaint-20261124/r3-drawing-checkpoint.png).
- **Cancel and return to the shell.** Cancelled the screen-format dialog
  and pressed `b` at the shell. Original Kickstart echoed the key.
  r3 produced an `input.device` bus fault at `$00E52202`, the same
  address observed on a separate run. That address resolves to
  `LowLevelInputHandler` in the ELF whose extension bank matches r3.
  [r3 fault](emulator/dpaint-20261124/r3-input-fault.png) ·
  [Original shell](emulator/dpaint-20261124/ks31-cancel-and-key.png).
- **Save.** The Picture Save shortcut reached a busy pointer on the
  Kickstart 3.1 control, including a run with the full Workbench startup
  sequence. No ILBM output was captured. End-to-end save remains open.
  [Save checkpoint](emulator/dpaint-20261124/ks31-save-busy.png).

### DPlayer

Loaded the bundled `DoggieOutline.anim`. Original Kickstart played the
animation. r3 with AROS libraries raised a bus fault at DPlayer code
segment offset `$AAC4`. In a two-way library test with the r3 ROM held
fixed, the original Workbench `iffparse.library` enabled playback with
otherwise AROS libraries. The AROS `iffparse.library` reproduced the
fault with otherwise Workbench libraries. Swapping only
`asl.library` or `rexxsyslib.library` left the fault reproducible.
[Original playback](emulator/dpaint-20261124/ks31-dplayer.png) ·
[r3 fault](emulator/dpaint-20261124/r3-dplayer-fault.png) ·
[One-library swap playback](emulator/dpaint-20261124/r3-dplayer-wb-iffparse.png) ·
[Reverse swap fault](emulator/dpaint-20261124/r3-dplayer-aros-iffparse.png).
