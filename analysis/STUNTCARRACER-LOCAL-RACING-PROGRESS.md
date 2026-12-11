# Original opponent and local career flow — 18 November 2026

The AROS PPC64 port now plays local races against the translated original AI,
with an integrated original menu/season path. The native application builds
with the ready MACPPC SDK and runs under PPC64 AROS in QEMU. Active 3D rendering
remains uncapped while physics and AI retain PAL/NTSC timing.

Package: [StuntCarRacer-AROS-PPC64-local-racing-20261118.zip](../ports/stuntcarracer/dist/StuntCarRacer-AROS-PPC64-local-racing-20261118.zip)
— 959,494 bytes, SHA256
`0fe4dcb55107c16ca9382bea47cfc70882af95b4ed9a1874329cb65e3b8392ed`.
It contains the exact tested binaries, instructions and SHA256SUMS. Original
game data, SDK and OS libraries are not included.

```text
scr-game-aros Disk.1 NOSOUND
```

Omit NOSOUND for configured AHI. Omitting a track opens game-mode/name entry;
an explicit track 0..7 starts practice directly. Arrows navigate/drive, Return
confirms, left/right rotate preview, Space is fire/boost and confirms finish,
Escape returns/aborts and F10 exits. Save from a writable current directory.

## Implemented in this revision

- Original local AI controller: target speeds, avoidance, acceleration, wheel
  and collision forces, overtaking/following decisions, track lookahead,
  progression, geometry setup, distance and initialization. Physical preparation
  preserves source call order, including the off-grid path. Extra view renders
  do not advance opponent logic.
- Original league configuration, local pairings, computer-only results,
  standings and points: two for a win and one for fastest lap. Complete season
  progression includes promotion/relegation, Super League and preseason replay.
- Event-driven game-mode/name/main/practice/storage/records/matchup pages,
  original portraits and result/promotion artwork, finish confirmation and
  compact standings using original fonts/panels.
- Original rotating track preview between matchup/practice selection and
  driving. All eight tracks, four views and normal/Super League contexts use
  the original segment/projection/edge/raster path. Preview state is private.
- Original lap/race record transfer and a versioned native career save/load
  container. Failed/corrupt loads leave the career intact. Recoverable save
  replacement respects AROS rename behavior. It is not a WHDLoad save disk.
- A menu-capable `scr-game-aros` executable and retained `scr-practice-aros`
  alias. AHI closes before transitions destroy its mixer owner. Immutable
  original assets are separate from mutable gameplay dimensions, allowing
  successive races without invalid overlay-cache sizes.

Implementation notes: [opponent](../ports/stuntcarracer/docs/OPPONENT.md),
[league](../ports/stuntcarracer/docs/LEAGUE.md),
[menu](../ports/stuntcarracer/docs/MENU.md),
[preview](../ports/stuntcarracer/docs/PREVIEW.md),
[session](../ports/stuntcarracer/docs/SESSION.md),
[records](../ports/stuntcarracer/docs/RECORDS.md),
[save](../ports/stuntcarracer/docs/SAVE.md).

## Verification

The complete [source/binary/runtime receipt](rea/stuntcarracer-local-racing-validation.json)
records hashes, toolchain, tests, package contents and limitations. Current
target programs are AROS ELF64 big-endian PowerPC64 ELFv1 with 8-byte pointers,
4-byte ULONG and no unresolved symbols. The compiler is genuine MACPPC GCC
10.5.0; the real matching AHI header is selected without modifying the SDK.

All 24 host suites pass strict warnings and ASan/UBSan. Real-data workloads
exercise every track, normal/Super League previews, complete season/replay,
multiple races and native filesystem save/overwrite/backup protection/load.

New bounded original PAL 68000/native comparisons total **28,264**:

| Boundary | Passed | Relevant limit |
| --- | ---: | --- |
| Local opponent jobs | 13,000 | All game bytes; no called leaf stubs; rerun on final current sources |
| League/configuration | 8,000 | Promotion UI and player-load platform leaves bounded separately |
| Original menu jobs | 5,200 | Complete drawing leaves; blocking input/delay loop excluded |
| Record transfers | 2,000 | All game bytes and both record tables; optional callback null |
| Complete preview frames | 64 | All planar bytes/normalized queue/used edges; palette wait substituted |

The preview change also reran 2,250 visibility, 512 complete source-scene and
5,200 menu comparisons. The source-scene tests substitute no drawing leaves.
These are bounded evidence, not a complete original whole-race trace. Earlier
587,794 practice/physics/render comparisons remain historical evidence for
their recorded sources.

Native PPC64 AROS under QEMU passes all 24 suites, the eight-track 6,400-tick
CRC probe, and real-data AI/menu/preview/session tests. Diagnostic assertions
remain active in Release builds. The paired-render test checks 2,048 extra
renders across practice and competitive PAL/NTSC loops: subsequent game bytes,
authoritative pixels, input and audio are identical. Competitive loops wait
through the actual countdown and wheel settling, then 100 moving AI ticks.

The separate natural-race test passes on both the sanitized host and native
PPC64 AROS: no driving input, trainer, forced finish or altered game bytes.
Opponent lap counter crosses 1 at tick 735, 2 at 3,309, 3 at 5,857 and 4 at
8,373. Counter 1 marks the starting line; these are three race-lap intervals.
The finish panel appears at **8,660 ticks/steps**, outcome `0xc0`, and normal
Space confirmation opens results.

The actual Intuition window passes USB-keyboard navigation through name entry,
matchup, preview rotation, racing, abort/results/standings, next matchup,
storage save/load and F10 cleanup. Screenshots were inspected. It presents
**2,077 active frames for 996 simulation steps**, confirming uncapped
presentation remains independent of simulation. This is a workload observation,
not a performance benchmark. Screenshots remain under
`private/stuntcarracer-ppc64-validation/local-racing/`.

Raw evidence: [native headless checks](rea/stuntcarracer-local-racing-qemu-headless.json),
[headless serial](rea/stuntcarracer-local-racing-qemu-headless.log),
[GUI checks](rea/stuntcarracer-local-racing-qemu-gui.json),
[GUI serial](rea/stuntcarracer-local-racing-qemu-gui.log),
[host real-data checks](rea/stuntcarracer-local-racing-host-real-data.log).
The QEMU kernel was linked in an isolated cache with a private bootfiles object;
all 62 reused SDK/OS link inputs retain their prior hashes. One externally
changed original bootfiles object is unused by this isolated kernel and is
explicitly recorded. No SDK, compiler or OS source was changed by this work.

REA bound the supplied relocated original code. Its Windows Ghidra adapter
does not accept raw 68000 here; that limitation is recorded in
[the REA boundary](rea/stuntcarracer-ai-menu-rea-boundary.json). Source-guided
translation and original CPU execution supply the comparison evidence; the
runtime itself contains no original CPU interpreter.

## Remaining boundaries

This is a local-racing development port, not a completed original-game release.
Network/multiplayer transport, legacy WHDLoad save compatibility, TNT content,
original blocking fades and the complete masked-portrait statistics layout
remain unfinished. The unchanged numerical missing-feature mask `0x18` now
names network and legacy save compatibility; old enum names remain aliases.

Native event/timer/file handling replaces original interrupt/polling timing.
The supplied PAL executable is the binary oracle; NTSC constants are
source-derived and natively tested. Rendering has no pose interpolation.
Minimal QEMU uses NOSOUND; physical G5 behavior and audible AHI playback are
still untested. The earlier [SDK bring-up](STUNTCARRACER-MACPPC-SDK.md) and
[uncapped practice](STUNTCARRACER-UNCAPPED-RENDER.md) reports are preserved as
historical revisions.
