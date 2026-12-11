# Native Stunt Car Racer translation progress

Current status (17 November 2026): the MACPPC SDK now builds native PPC64
applications, and the eight-track diagnostic and gameplay window run under
PPC64 AROS in QEMU. See [the SDK/runtime report](STUNTCARRACER-MACPPC-SDK.md)
and [current practice progress](STUNTCARRACER-PRACTICE-PROGRESS.md).
The remaining contents below preserve the earlier investigation snapshot.

Follow-up: track/contact, complete physics/spawn composition and a functional
native practice prototype have now been added. Read [the current practice
progress report](STUNTCARRACER-PRACTICE-PROGRESS.md). The figures and remaining
work below record the preceding stage.

2026-11-16. Requested target: **AROS PPC64**. The implementation now includes
substantial physics, rendering, audio and input translations plus real AROS
presentation backends. **It is not yet a playable native game, and no PPC64
AROS executable has been built or run.**

The [port directory](../ports/stuntcarracer/README.md) contains the implementation,
CMake integration, tests and per-system coverage notes. Original game files and
fetched source remain under ignored `private/`. No original game binary or
sample data is embedded in the new code or tests.

## Implemented systems

| System | Implemented behavior | Main remaining work |
| --- | --- | --- |
| Physics | Linear/angular velocity integration, position/angle updates and limits, damping, wheel corners, trig/matrices, expected wheel surfaces, orientation, drag, suspension spring forces, shared RNG | Track contact, wheel speed, full steering/suspension/damage/opponent coupling and complete simulation schedule |
| Rendering | Planar pixel/span/masked graphics, Q15 rotation, original lookup-based angle/magnitude and normal/special track projection | Geometry expansion, clipping, full polygons, occlusion and complete gameplay frame construction |
| Input | JOY1DAT/CIAA decode, host direction bits, rawkey/serial events, trainer actions, controller priority, steering/throttle, menu scanning | Original controller/RNG/network coupling, turbo continuation and physical gamepad acquisition |
| Audio | Signed sample conversion, original engine downsample levels, pitch delta/bank/period, bounded four-channel PCM rendering | Full event scheduling, shared RNG call-site wiring and original DMA-boundary timing |
| AROS display/input | Real resizable Intuition window, cybergraphics RGB24 presentation, refresh/resize, rawkey events, focus cleanup | Target startup/game-loop integration and PPC64 runtime validation |
| AROS sound | Real double-buffered ahi.device requests, nonblocking pump, completion/error handling, abort/wait cleanup | PPC64 build and actual audio-device execution |

AROS code uses upstream SDK declarations rather than fabricated host stubs.
The window backend owns its resources and replies Intuition messages; the AHI
backend retains buffers until pending IO has been waited. Its output currently
duplicates the portable mono mix to stereo; this is explicitly different from
cycle-exact Paula playback and original hardware stereo routing.

## Verification against recovered binary instructions

The separate test environment uses machine68k 0.5.1 / Musashi 68000. Harnesses
load the actual embedded executable recovered from the user's Unleashed slave,
parse its six HUNK segments, apply relocation tables and invoke selected
original routines. They compare results with host-native C implementations.
This is additional execution evidence; it is not attributed to REA.

Executable SHA-256:
`e422c5c0265e087d249d5443446acac5ca72e72c8d3a47c5ff50e12398faf6d8`.
Recovered data SHA-256:
`ed68534df10908e947cc92a2a430dc6f0512b812d5a8439116f0f928c2573f36`.

| Domain | Passed comparisons | Saved evidence |
| --- | ---: | --- |
| Ten physics entries, shared RNG and exhaustive sine/cosine inputs | 142,072 | [Physics CPU report](rea/stuntcarracer-physics-cpu-comparison.json) |
| Joystick and steering/throttle segment | 140,889 | [Input CPU report](rea/stuntcarracer-input-cpu-comparison.json) |
| Screen rotation, angle/magnitude and track projection | 8,177 | [Rendering CPU report](rea/stuntcarracer-render-cpu-comparison.json) |
| Engine generation, pitch selection and delta/noise | 10,001 | [Audio CPU report](rea/stuntcarracer-audio-cpu-comparison.json) |
| Total bounded checks | **301,139** | Individual scope and limitations retained in each report |

For the ten physics entries, every case compares all 408,540 game-state bytes,
including scratch fields and preserved bytes. The RNG test makes consecutive
calls on shared state. Sine and cosine each cover every 16-bit angle.

Input comparisons cover all 65,536 JOY1DAT words with fire pressed/released,
and 9,817 steering/throttle cases. The player-input segment starts after
controller polling and stops before turbo processing via an emulator-RAM-only
test trap. The original input file is unchanged. These boundaries are recorded
with original instruction bytes and addresses in the report.

Audio generation compares every byte of the 3,200-byte downsample buffer,
eight descriptors and engine pointer/size results. The VBlank pitch section and
delta/noise routine each have 5,000 cases. Original shared RNG side effects are
excluded from the audio comparison; a separately validated shared RNG function
is available for game-loop integration.

Original hardware-register accesses used by isolated input/audio routines are
captured as reads/writes in emulator RAM. No physical devices, Paula DMA,
interrupt scheduling or complete gameplay trace are claimed. All CPU calls
have execution limits and require the declared return/stop boundary.

The comparisons exposed and fixed a matrix alias error: the source label
`transformMatrix44` actually names offset `0x42` in the matrix, not `0x44`.
The code also preserves big-endian high-byte accesses, word/longword wrap,
multiply/ASL/SWAP truncation and high-word-only altitude clamping.

## Native and SDK checks

- Five integrated CTest suites pass on Linux x86-64 with strict warnings,
  AddressSanitizer and UndefinedBehaviorSanitizer.
- All five suites also pass when built separately with Windows x64 MinGW and
  `-Wall -Wextra -Wpedantic -Wconversion -Werror`.
- The sanitizer audio test consumes all eight actual recovered game samples.
- All eight core/backend translation units compile against the existing real
  AROS m68k SDK. The SDK's generated inline headers require GNU C mode and a
  narrowly scoped volatile-register diagnostic suppression. The output is
  explicitly ELF32 m68k: this verifies API/header compatibility only.
- The AROS CMake path also compiles a target-ABI guard requiring real AROS and
  PPC64 macros, 8-byte pointers/APTR and 4-byte ULONG. The available m68k SDK
  cannot satisfy that guard as a target build.

The SDK/compiler check is reproducible with
`ports/stuntcarracer/tests/check_aros_m68k_api.sh`. It does not link or execute
the backend, and is not a substitute for PPC64 verification. The actual PPC64
SDK, library ABI, endianness and runtime are still absent from this workspace.

## Reproduction and next integration boundary

Build and run the portable suites:

```sh
cmake -S ports/stuntcarracer -B private/scr-host64 \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
cmake --build private/scr-host64
ctest --test-dir private/scr-host64 --output-on-failure
```

Each system's documentation in `ports/stuntcarracer/docs/` records its binary
comparison script and source references. The tests take explicit caller-supplied
HUNK and recovered-data paths, and a host shared library compiled from the
corresponding translated module. The optional machine68k dependency is isolated
under `/home/jsopanen/.cache/amigarom/scr-oracle-venv` in WSL.

Run all four binary comparisons with that Python environment:

```sh
python ports/stuntcarracer/tests/run_68k_comparisons.py \
  private/stuntcarracer-unleashed/embedded-game.hunk \
  private/stuntcarracer-unleashed/game-data-native.bin \
  --build-dir private/scr-cpu-check --output-dir analysis/rea
```

The combined [validation manifest](rea/stuntcarracer-native-validation.json)
records compiler identity, input identities, source hashes and result counts.

The next complete-game boundary is track geometry/contact plus the remaining
simulation and render command paths, followed by one shared fixed-step loop
that connects input, shared RNG, simulation, rendering and audio events. Merely
calling the implemented physics subset would not produce faithful racing.
Target delivery additionally requires a real AROS PPC64 SDK and runtime to
compile/link the platform path and test window/input/audio behavior.
