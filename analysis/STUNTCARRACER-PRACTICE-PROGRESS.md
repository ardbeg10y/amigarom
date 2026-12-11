# Native practice port: track/contact, gameplay rendering and main loop

Historical 17 November snapshot. The current
[local racing progress report](STUNTCARRACER-LOCAL-RACING-PROGRESS.md) adds
opponent AI, menus, preview, league progression, replay and native career saves.
The missing-feature descriptions below apply to this older revision.

2026-11-17. The requested target remains **AROS PPC64**. The native application
now uses the original gameplay visibility, edge allocation, road/barrier,
background, opponent-drawing and near/far pipeline. It connects all eight tracks,
full physics/contact, audio/input, cockpit/HUD, damage, lap jobs, moving bridge,
and local restart/end decisions through a working practice main loop.

**The MACPPC SDK now builds native AROS PPC64 executables, and QEMU runs them.**
All eight tracks complete 800 ticks each with RGB CRCs identical to the host.
The real Intuition/cybergraphics window displays gameplay and exits cleanly.
Audio playback and physical G5 hardware are untested. Opponent AI/network and
original menus/saves remain unfinished, so this remains a practice prototype.
Build provenance and runtime evidence: [SDK report](STUNTCARRACER-MACPPC-SDK.md).

The application now renders active 3D frames without an FPS cap. Simulation
still uses monotonic PAL/NTSC ticks; extra rendering uses isolated scratch
state. See [the uncapped-render update](STUNTCARRACER-UNCAPPED-RENDER.md).

## Implemented work

| Area | Result |
| --- | --- |
| Track/contact | Original expansion, difficulty RNG, grid/progression, wheel heights, bilinear contact, transitions, camera/lateral/road geometry for all eight tracks |
| Physics/spawn | Complete original 17-stage composition, steering, suspension/countdown/collision forces and full player spawn |
| Visibility | Original segment profiles, projection, visibility repair, edge-list production, far geometry and coordinate/ring-buffer processing |
| Rendering | Original shared edge pool, clipping/raster, all nine road/barrier/side-panel leaves, opponent shapes, horizon/mountains and near/far ordering |
| Cockpit/HUD | Original masks, dust/chains/sparks, wheels/exhaust/flames, primary font, fuel/lap/distance/speed display, icons and messages |
| Damage/race | Shared pixel/RNG damage feedback, holes/wrecks, BCD fuel/turbo, lap timers/records/completion and local restart/end decisions |
| Platform loop | Real Intuition/cybergraphics/rawkeys, AHI, asynchronous timer.device/EClock scheduling, pause, device cleanup and an AROS application entry |

The application calls `scr_sourceframe_render`; the older inspection-mesh
`scr_scene_render` API remains available and reports its own partial scope.
It is no longer the gameplay backend. The active missing-feature mask is
`0x18`: opponent AI/network and original menu/save flow. Opponent **drawing**
is implemented and independently tested; practice deliberately rejects an
active AI/network physical-frame branch.

Native initialization uses original first-player configuration, track fuel,
saved RNG seeds, segment flags, hole/debris state and generated geometry.
Bridge updates patch the original shared segment pointer 51. The source pointer
table has 80 entries across two adjacent labels; native storage preserves that
alias and supports the 78-segment tracks without pointer truncation.

## Validation

The combined [manifest](rea/stuntcarracer-native-validation.json) records input,
source and native-library hashes and **587,794 passed bounded comparisons**.
Coverage includes physics/trig, input, audio, track/contact, full spawn/physics,
controls, rendering primitives, bridge, race/HUD/damage, source geometry,
visibility, background, track/opponent drawing and complete scene composition.

Selected stronger checks:

- 512 complete scene calls: 256 full producer-state comparisons and 256 complete
  32,000-byte planar frames, with identical queues and used edge pools. All eight
  real tracks and varied cameras are covered, including actual opponent draws.
  No called projection, visibility or drawing leaf is substituted in these tests.
- 13,000 source raster/track-leaf cases compare complete framebuffers and closure
  edges, including clipping, concavity and edge-pool exhaustion.
- 6,000 opponent cases include 2,000 complete rendering calls with no leaf stubs,
  comparing game state, queue, produced edges and planar output.
- 2,000 background calls compare all game bytes after pointer normalization,
  complete queue/edge storage and framebuffer, including pool-exhaustion paths.
- 6,000 damage cases include the complete rendered damage/timer job, checking
  shared RNG and both original framebuffers. Only that combined job's audio
  playback leaf is stubbed, with ordered sample IDs checked.
- Seventeen integrated suites pass under Linux GCC 15.2 with ASan/UBSan and strict
  warnings, and Windows x64 GCC 16.1 with strict warnings.
- The current source-rendering loop passes 800 input/physics/contact/render ticks
  per track: 6,400 total, horizontal movement, unchanged caller data, pause-key
  edge checks, frozen paused positions and **zero omitted draw commands**.
- All 30 runtime/platform/application translation units compile against the real
  existing AROS m68k SDK. The [API manifest](rea/stuntcarracer-aros-api-validation.json)
  records verified ELF32 m68k formats, compiler/flags and source/object hashes.
  These objects are unlinked/unexecuted and are not PPC64 binaries.

Original code executes only in the isolated machine68k 0.5.1/Musashi test
process; the runtime port is native C and contains no 68k interpreter. Input
files are unchanged. Other isolated comparisons have declared RAM-only stubs
or stop boundaries recorded per report. These tests are not REA runtime evidence
or a whole-race trace. Earlier REA findings remain in the investigation reports.

The full-scene comparison stops before collision/cockpit/HUD; those bodies have
separate comparisons. Final raster-private pointer/sort scratch has a native
representation, so complete final-scene guest-state equality is not claimed.
Producer-state and final pixels/queue/used-edge equality are checked explicitly.
RGB wheel sprites use software interpretation, not copper/DMA/beam emulation.

## Main-loop and target limits

The original wrapping catch-up count and call order are retained, followed once
per display by bridge, speedometer, damage/timers, lap/record/completion,
distance and restart/end jobs. HUD pixels persist across source viewport copies.
Pixel-dependent damage feedback runs synchronously before later damage decisions.

VBlank/audio delivery, native P-key pause and restart presentation are documented
host policies, not an exact interrupt replay or original fade/startup sequence.
NTSC constants are source-derived; only the supplied PAL executable is compared.
TNT data, opponent AI/network and original menus/league/save flow are not ported.

The PPC64 toolchain requires a real compiler/sysroot, AROS/PPC64 macros, 8-byte
native/APTR pointers and 4-byte ULONG. Host and m68k checks cannot satisfy those
target guards. Both practice executables and the diagnostic request a 128 KiB
startup stack. Actual PPC64 startup, linking, big-endian gameplay, RGB window
presentation, timer-driven updates and Escape/F10 rawkey exit pass in QEMU.
AHI playback, physical gamepads and physical G5 hardware remain unverified.

Build/run commands and provenance: [README](../ports/stuntcarracer/README.md).
Implementation details: [source frames](../ports/stuntcarracer/docs/SOURCEFRAME.md),
[visibility](../ports/stuntcarracer/docs/VISIBILITY.md),
[far geometry](../ports/stuntcarracer/docs/FARVIEW.md),
[track drawing](../ports/stuntcarracer/docs/TRACKDRAW.md),
[opponent drawing](../ports/stuntcarracer/docs/OPPONENTDRAW.md),
[background](../ports/stuntcarracer/docs/BACKGROUND.md),
[loop](../ports/stuntcarracer/docs/LOOP.md),
[AROS application](../ports/stuntcarracer/docs/AROS-PRACTICE.md).
