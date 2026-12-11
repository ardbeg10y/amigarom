# Uncapped native 3D rendering — 17 November 2026

Current package and extended AI/render-isolation evidence:
[local racing revision, 18 November](STUNTCARRACER-LOCAL-RACING-PROGRESS.md).
This page preserves the original uncapped practice-revision receipt.

The AROS PPC64 application's active rendering no longer waits for its PAL/NTSC
timer. This is the default; no extra command-line option is needed.

The loop polls window/Exec signals without blocking during play, samples
monotonic EClock each iteration, and advances gameplay only for elapsed
50 Hz PAL / 60 Hz NTSC ticks. A new tick already supplies a rendered frame;
between ticks, `scr_practice_render` runs the complete 3D and collision/cockpit
composition on a private view and presents it immediately. There is no FPS
limiter, sleep or VBlank wait in the active path. Paused/end panels retain
their image and may wait for events. Actual screen scanout remains the
monitor/driver's responsibility.

The original drawing routines write game scratch, collision state, RNG and
flame animation. The private view owns separate game bytes and framebuffers
and refreshes all mutable contexts before each extra frame. It never pumps
audio IO or commits its writes to gameplay. Allocation is reused rather than
performed every frame. The original simulation/render-feedback path remains
in `scr_practice_advance`, preserving authoritative damage and race behavior.
Calling `advance(0)` is deliberately avoided: the original wrapping catch-up
semantics would execute a physics step.

Simulation poses still change at 50/60 Hz; there is no pose interpolation in
this revision. Removing the render cap uses available CPU capacity and does
not guarantee a particular rate on physical hardware.

## Validation

- Real MACPPC GCC 10.5 SDK compile/link passes with strict warnings. All four
  files remain AROS ELF64 big-endian PowerPC64 ELFv1 with no undefined symbols.
- All 17 Linux x86-64 ASan/UBSan suites pass.
- The real-data loop test adds 1,024 extra renders across all eight tracks,
  PAL and NTSC. Each mode compares 16 ticks against a no-extra-render control.
  All later game bytes and authoritative RGB pixels match. Repeated private
  frames are stable; input and the live audio mixer are unchanged. Paused
  presentation returns the retained tick frame. All 6,400 original integration
  ticks also pass.
- Native PPC64 AROS QEMU runs all eight tracks for 800 ticks each. The final
  RGB CRC32 values still match the previous build and host reference. A further
  128 native extra renders preserve live game/audio/retained RGB state.
- Native window runs at 800x600x32 show the original track, cockpit and HUD.
  PAL presents **903 frames during 472 simulation steps**; NTSC presents
  **1,027 frames during 568 steps**. Each scripted run injects its exit key
  after ten seconds, including startup. These are emulator observations,
  not physical G5 benchmarks or exact frame-rate measurements.
- USB Escape (PAL) and F10 (NTSC) return to the shell with zero omitted drawing
  commands and no fatal serial diagnostics. The screenshots were inspected.

The previous 587,794 original-68000 comparisons are historical bounded evidence;
this revision does not claim a new original-CPU comparison run. Physical G5,
audible AHI output and resize/focus stress remain unverified. Opponent AI/network,
original menus/saves and TNT remain unfinished (runtime mask `0x18`).

## Package and reproduction

[Download the uncapped PPC64 package](../ports/stuntcarracer/dist/StuntCarRacer-AROS-PPC64-practice-uncapped-20261117.zip)
(660,628 bytes), SHA256
`aa499a2e73713b17552640c4fd540065eaef5923a6cc13fe7f215dcbdc0fa480`.
It contains the four unstripped executables as tested, usage and SHA256SUMS.
Original game data and OS/SDK libraries are not included. The previous capped
ZIP is retained separately.

Use the existing [SDK build instructions](STUNTCARRACER-MACPPC-SDK.md) with
current source. On AROS PPC64, with the same true-colour screen, CyberGraphX
and C runtime requirements:

```text
scr-practice-aros Disk.1 0 NOSOUND
```

Remove NOSOUND when a configured default AHI unit is available.

Reproduce the host checks (the optional real-data test uses the decoded data):

```sh
cmake --build /home/jsopanen/.cache/amigarom/scr-host64 -j 4
ctest --test-dir /home/jsopanen/.cache/amigarom/scr-host64 --output-on-failure
/home/jsopanen/.cache/amigarom/scr-host64/scr-loop-test private/stuntcarracer-unleashed/game-data-native.bin
```

Evidence:

- [Build/source/binary receipt](rea/stuntcarracer-ppc64-uncapped-build.json).
- [Headless results](rea/stuntcarracer-ppc64-uncapped-qemu-headless.json),
  [serial log](rea/stuntcarracer-ppc64-uncapped-qemu-headless.log) and
  [cases](rea/stuntcarracer-ppc64-uncapped-qemu-headless-cases.json).
- [GUI results](rea/stuntcarracer-ppc64-uncapped-qemu-gui.json),
  [serial log](rea/stuntcarracer-ppc64-uncapped-qemu-gui.log) and
  [cases](rea/stuntcarracer-ppc64-uncapped-qemu-gui-cases.json).
- Screenshots remain local in `private/stuntcarracer-ppc64-validation/`:
  `native-pal-uncapped.png` and `native-ntsc-uncapped.png`.
