# Native practice and local-race loop

`scr_loop.c` connects original tracks/grid, full spawn and 17-stage physics,
input/turbo, contact, shared RNG/audio, moving bridge, source gameplay rendering,
collision/cockpit/HUD, pixel-dependent damage, race jobs and local restart/end
conditions. It owns mutable game data, caches, visibility/geometry, mixer and
framebuffers. Caller data remains unchanged; runtime contains no 68k interpreter.

The application now uses `scr_sourceframe_render`, including original visibility,
projection/edge allocation, road/barrier/side panels, opponent shapes,
horizon/mountains and near/far ordering. The older partial inspection-mesh
renderer remains a separate API. Local opponent AI and original menus/league
are now integrated through `scr_session`. Missing-feature mask `0x18` now names
network processing and legacy WHDLoad save-format compatibility; old enum names
remain aliases for source compatibility. Native career save/load is implemented.
All emitted drawing commands are dispatched in real-track integration checks.

## Scheduling and presentation

The source catch-up sequence is input -> full physics -> engine pitch/shared
RNG -> physical frame preparation. Rendering/collision tail occurs on the
source last-render iteration. Wrapping byte values 1..129 run that many steps;
0 and 130..255 run one because of signed BPL termination.

Once per display the loop runs original bridge animation, speedometer,
damage/timers, throttle/lap/record/completion, distance and restart/end jobs.
Damage pixel/RNG feedback executes synchronously before later damage decisions.
Bridge vertices patch the generated geometry at source table entry 51.

The selected frame preserves HUD pixels. Source viewport/lower-edge copy regions
transfer the scene scratch frame, followed by collision and cockpit/HUD work.
Dust/chains/sparks, wheel bitmaps, exhaust/flames, original font and hole drawing
are connected. Hardware wheel sprites have a separate software RGB compositor.
Copper/DMA and audio reload timing are not emulated.

PAL uses 50 Hz, multiplier 6, timestep 39. NTSC uses source-derived 60 Hz,
multiplier 7, timestep 34; a matching NTSC executable is not validated.
VBlank/audio delivery before a batch is a deterministic host policy.
The AROS application uses monotonic EClock deltas for simulation and an
asynchronous timer.device request for idle wakeups. Active 3D rendering is
uncapped: a tick reuses its authoritative frame, while extra frames call
`scr_practice_render` on a private snapshot. This copy isolates all original
drawing side effects, including RNG and collision/cockpit scratch. Extra
renders do not change live game bytes, input, audio or the next simulation
result. Paused/end panels retain their image and can wait for events. There is
no pose interpolation; unique simulation poses still update at PAL/NTSC rates.
P pauses on a key-down edge, stops audio and freezes simulation. Restart uses
original decisions/spawn with native initial-frame presentation. The end panel
waits for a released and newly pressed Space/Return before the session presents
results or returns from practice. Escape aborts to the session; F10 exits.
These policies do not reproduce original interrupt/fade/startup interleaving.

## Validation and use

The combined runner passes 587,794 bounded original-CPU/native checks. Complete
source-scene comparisons check producer state, full planar pixels and shared
queue/edge storage without substituting called leaves. Collision/cockpit/HUD,
RGB sprites and audio have separate boundaries, so a whole-race trace is not
claimed. See [SOURCEFRAME.md](SOURCEFRAME.md) and the combined manifest.

The previous seventeen-suite Windows x64 result is historical. The current
24 suites pass on Linux ASan/UBSan. Real-data loop
checks run 800 held-input ticks on every track, with changed horizontal positions,
unchanged caller data, pause behavior and zero omitted draw commands.

```sh
cmake -S ports/stuntcarracer -B private/scr-host64 -DCMAKE_BUILD_TYPE=Debug
cmake --build private/scr-host64
ctest --test-dir private/scr-host64 --output-on-failure
private/scr-host64/scr-practice path/to/Disk.1 private/frame.ppm 0 800
```

The headless diagnostic holds accelerator/fire. The AROS entry and current
PPC64 SDK/runtime validation are in [AROS-PRACTICE.md](AROS-PRACTICE.md).
The real-data loop test compares practice and competitive loops at two render
rates across every track in PAL and NTSC/Super League: 2,048 extra renders with
identical subsequent game bytes and authoritative pixels, stable repeated view
pixels, unchanged input/audio and preserved pause frames. Competitive runs
continue through the original countdown and settling until AI has moved for
100 ticks; they do not force an early AI-enable flag.

Physical frame preparation runs original opponent logic once, followed by
distance/positioning on-grid and geometry setup. Off-grid logic/setup precede
restoration of the previous view fields, retaining source order. Extra view
renders run setup only and never advance opponent logic. Competitive construction
preserves career with the source narrow state clear and uses immutable original
assets for caches across successive races. See [SESSION.md](SESSION.md).
