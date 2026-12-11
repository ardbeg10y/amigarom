# Original local opponent AI

Integrated application/runtime evidence and package:
[18 November local racing report](../../../analysis/STUNTCARRACER-LOCAL-RACING-PROGRESS.md).
The 13,000 CPU comparisons were rerun on final sources after preview integration;
see `analysis/rea/stuntcarracer-opponent-final-cpu-comparison.json`.

`scr_opponent.c` translates the complete local opponent controller and its
positioning/geometry path from Vesuri's Unleashed tag `1.1`, commit
`290ddb0c71ad47485a5ab678156ec87cf68b2121`. All mutable values remain in the
original big-endian game byte layout. Native contexts contain native pointers;
original geometry values are validated offsets rather than cast pointers.

Implemented source bodies:

| Native entry | Original routine |
| --- | --- |
| `SCR_OPPONENT_AI` | `processOpponentAI`, source 5413 |
| `SCR_OPPONENT_TARGET_SPEED` | `setAITargetSpeed`, 12587 |
| `SCR_OPPONENT_AVOIDANCE` | `applyOpponentCollisionAvoidance`, 12603 |
| `SCR_OPPONENT_ACCELERATION` | `updateOpponentAcceleration`, 12516 |
| `SCR_OPPONENT_WHEELS` | `calculateOpponentWheelForces`, 12783, including momentum, complete two-pass suspension and footprint |
| `SCR_OPPONENT_COLLISION` | `calculateOpponentCollisionForces`, 12647 |
| `SCR_OPPONENT_POSITIONING` | `handleOpponentPositioning`, 12225, including aggressive/standard/follow/overtake decisions and two-segment lookahead |
| `SCR_OPPONENT_LOGIC` | `processOpponentLogic`, 12419, with complete called wheel/AI/speed/progression bodies |
| `SCR_OPPONENT_DISTANCE` | `calculatePlayerDistance`, 9573 |
| `SCR_OPPONENT_FOOTPRINT` | `convertOpponentWheelsToCarFootprint`, 12969 |
| `scr_opponent_setup` | `setupTrackGeometryForFrame`, 3693, complete track transition, spline/interpolation, wheel bounds, road edges and behind-opponent coordinate |
| `scr_opponent_initialize` | `initializeTrackCoordinates`, 12469 |
| `scr_opponent_visibility` | Local branch of `updateOpponentVisibility`, 2103 |

`multiplyAndRandomize` is an integer multiplication helper: despite its name,
it does not consume the game's RNG. Its product/remainder writes are preserved.
The AI pattern selection, wheelie behavior and initial wheel heights do call
the existing shared `scr_physics_random`, retaining original call order.

Important original aliases are retained. The second call to
`interpolateOpponentTrackPosition` uses D1=2 and therefore reads the byte at
`opponentSegmentOffset1+2`, which aliases `aiActionTimer`; reading the adjacent
`opponentSegmentOffset2` instead changes real geometry. Target speed uses two
byte names whose addresses have counterintuitive high/low ordering; the native
translation preserves those actual writes. Signed tests, narrow writes, carry,
rotate-through-extend behavior and word/byte overflow use explicit arithmetic.

The wheel controller retains the Unleashed framerate constants: PAL multiplier
6/timestep 39 and source-derived NTSC multiplier 7/timestep 34. It handles wheel
contact and momentum, per-wheel force mixing, integration, maximum separation,
velocity averaging/damping and the original trait-controlled wheelie.

## Integration

Add `scr_opponent.c` to the runtime library. It uses existing physics, track,
contact and visibility helpers. It owns no allocation and needs no new context
or platform API. Pass the same game buffer through the physics, track and
visibility contexts.

For an original local race, `networkGameMode` (`0x4953c`) is zero and
`selectedTrackInDivision` (`0xe322`) has its high bit set. The selected opponent
ID is `0xe329`, indexing the 32-byte behavior table at `0x1068a`. Preserve the
source player-context bytes, including AI speed at `0xd3fc/0xd3fd`, and the
track loader's difficulty fields at `0x555e0/0x555e1`.

The original startup sets opponent segment to `playerSpawnSegment`, the high
byte of `opponentSubSegmentProgress` (`0xd40c`) to 4 (word `0x0400` after cleared
initialization), and opponent lateral position (`0xd4ed`) to `0x4c`. Then call
`scr_opponent_initialize(physics, track, visibility)`. Its geometry uses the
current source camera/grid state; callers must provide coherent camera state
just as the original startup/preview flow does. It computes track bounds and
consumes one shared random word to initialize all four original wheel words.

The source `processGameFrame` call order after player camera/track preparation:

```c
/* Local race; player segment found and player geometry/progression prepared. */
scr_opponent_run(physics, track, SCR_OPPONENT_LOGIC);
scr_opponent_run(physics, track, SCR_OPPONENT_DISTANCE);
scr_opponent_run(physics, track, SCR_OPPONENT_POSITIONING);
scr_opponent_setup(track, visibility);
/* Continue the existing source frame producer/draw path. */
```

If the player is off-grid, call LOGIC then SETUP only. These jobs run once per
original physical frame preparation, including catch-up substeps. Extra
uncapped presentation frames must use their isolated view and must not advance
the authoritative opponent controller or shared RNG.

`processOpponentLogic` itself waits for `raceStartComplete` (`0xd4c4`) and for
`crashRecoveryTimer` (`0xd474`) to clear. Do not bypass those gates. Its wheel
forces use the previous setup's track bounds. The controller then loads its
segment, applies wheel/suspension, AI behavior, target speed, avoidance,
acceleration and original fixed-point segment progression.

POSITIONING generates player/opponent collision forces. The existing
`scr_dynamics.c` suspension job already calls its complete original
`applyOpponentCollisionForces` translation, applying those forces and emitting
collision audio on the next physics step. Do not apply it twice.

Local `updateOpponentVisibility` only clears `opponentRelativePosition` and
returns. Its subsequent lane/queue adjustment belongs to network mode. Local
opponent drawing instead uses the race flag, queue offset and existing source
opponent renderer. Network mode is explicitly rejected by these new APIs.

## Validation

The [CPU comparison report](../../../analysis/rea/stuntcarracer-opponent-cpu-comparison.json)
records **13,000 passed original 68000/native comparisons**: 1,000 per entry in
the table. Each executes the complete original body with **no called leaf
stubbed or patched**, then compares every one of the 408,540 game-state bytes.
Fixtures span all eight expanded tracks, AI traits/patterns, speed/fractional
progress, contact/airborne cases, drafting/lateral choices, collision damage,
geometry/spline transitions and shared RNG changes. General registers are
zeroed for isolated routine entry; complete LOGIC/WHEELS/SETUP comparisons also
exercise their original internal register/call contracts.

The fixtures use the separately validated native track expansion, supplied
identically to original and native calls. They are not original track-loading
or whole-race traces. The supplied executable is PAL; the NTSC constants are
not compared with a matching original executable.

Strict GCC 15.2 compilation and ASan/UBSan pass. The native C test runs 600 full
local LOGIC/DISTANCE/POSITIONING/SETUP iterations on each track in PAL and NTSC:
**9,600 controller iterations**, with valid segment/lateral bounds and changed
opponent progression. It additionally checks invalid pointers/sizes/IDs,
local-only behavior, target-speed byte order, collision-damage saturation and
footprint coordinates.

Reproduce the original CPU comparison using a shared host library containing
this module plus existing physics/track/contact/visibility/render/scene/data:

```sh
/home/jsopanen/.cache/amigarom/scr-oracle-venv/bin/python \
  ports/stuntcarracer/tests/compare_68k_opponent.py \
  private/stuntcarracer-unleashed/embedded-game.hunk \
  private/stuntcarracer-unleashed/game-data-native.bin \
  /home/jsopanen/.cache/amigarom/scr-opponent-agent/libscr-opponent.so \
  --cases 1000 --output analysis/rea/stuntcarracer-opponent-cpu-comparison.json
```

The same report retains exact compiler commands and source/library hashes.
The module also compiles without diagnostics using the real MACPPC PPC64 SDK
and the same strict warning set; the resulting object is ELF64 big-endian
PowerPC64. That isolated object check is not a loadable application/runtime test.
Platform-loop integration and PPC64 execution are separate root-agent checks;
these bounded comparisons alone do not establish complete race/menu/network
flow or hardware behavior.
