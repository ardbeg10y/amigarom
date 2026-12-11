# Original track contact and camera-coordinate translation

`scr_contact.c` translates source operations from
`Vesuri/stuntcarracer` tag `1.1`, commit
`290ddb0c71ad47485a5ab678156ec87cf68b2121`. Original game: Geoff Crammond /
Microstyle. It uses the recovered game's big-endian state array and the
bounded `scr_track_context`; guest addresses are never native pointers.

## Implemented source behavior

| Native entry | Original routine and source line | Coverage |
| --- | --- | --- |
| `scr_contact_update_heights` | `updateWheelHeightsFromTrack:5735` | All three wheel heights from the expanded real track, per-wheel configuration reset, neighboring-segment transition, four control points, interpolation, lateral bounce and low-speed height averaging |
| `SCR_CONTACT_WHEEL_SPEED` | `updateWheelSpeed:10175` | Signed-word magnitude, airborne decay, both speed curves and wrapping/saturation behavior |
| `SCR_CONTACT_BILINEAR` | `calculateBilinearTrackInterpolation:5964` | Original two-stage fixed-point interpolation, including its negative-product low-byte clearing and large-delta reduction |
| `SCR_CONTACT_SUSPENSION_GRAPHICS` | `updateWheelSuspensionPosition:7694` | Two front-wheel sprite/object position groups, sine lookup, clamps and shared bounce-phase shifts |
| `SCR_CONTACT_LATERAL_BOUNCE` | `checkLateralBoundsAndBounce:6155` | Side-distance clamp/bounce and rendering-order changes |
| `SCR_CONTACT_CAMERA_TRANSFORM` | `calculateCameraTransform:9235`, `convertCameraToGridSpace:9176` | Quadrant selection, rotated camera, grid/subgrid bytes, height baseline and perspective yaw; zero low-word position nudges retained |
| `scr_contact_apply_geometry` | `applyTrackSegmentGeometry:5480` | Straight, diagonal and curved road coordinates, segment target angle, original ratio/magnitude lookup tables, perspective correction and conditional neighboring-segment transition |
| `SCR_CONTACT_ROAD_BOUNDARIES` | `checkRoadBoundaries:9284` | Off-road side, restart/track flags, race-completion reset and 32 debris Y-position initializers |
| `SCR_CONTACT_CAMERA_LATERAL_OFFSET` | `applyCameraLateralOffset:4888` | Original matrix/sign-based world X/Z displacement and scratch/side-copy writes used after player spawn |
| `scr_contact_collision_run` | `handleGroundCollision:9936`, `handleEdgeCollision:9971` | Exact impact periods, shared RNG advances, cooldown, particle validation/integration/respawn and ordered audio/render commands |
| `scr_contact_chain` | `updateChainAnimation:15115` | Lift state, chain parameter rows and original ordered masked-object commands with per-call position snapshots |

Geometry also includes `applyTrackDirectionTransform:5865`,
`transformSegmentToViewSpace:9093`,
`interpolateOpponentTrackPositionFromData:6079` (used here for curve-local
coordinates), `calculatePerspectiveAdjustment:6054`, and the local integer
operations from `calculateDivision:13681` / `calculateVectorMagnitude:13739`.
The table-based curve calculations are not a replacement floating-point model.

The wheel-height path calls the separately translated original track
configuration and point readers. `updateCarWorldPositionCoordinate:6023` is
included: below its speed/pitch thresholds it averages old and new height using
the carry from the original `ADD.L`/`ROXR.L` pair. It does not replace that with
an arithmetic signed shift. Guest high-byte reads remain high-byte reads—for
example `MOVE.B carSpeedMagnitude` and `MOVE.B cameraAngleX`.

All arithmetic explicitly retains source byte/word wrapping. This includes
the unusual signed handling of `abs(0x8000)`, mixed signed/unsigned bounds, and
the original one-boundary transition rule per wheel. Malformed segment counts,
invalid offsets, division-by-zero curve inputs or cyclic malformed geometry
transitions return an error rather than following an unbounded host access.

## Call boundaries

Initialize/expand a `scr_track_context`, build its grid, and set player/camera
state first. A source-derived frame coordinate pipeline is:

1. `SCR_CONTACT_CAMERA_TRANSFORM`.
2. Track grid lookup/subgrid adjustment to identify the current player segment.
3. Store the selected current/player segment and call
   `scr_contact_apply_geometry`.
4. `SCR_CONTACT_ROAD_BOUNDARIES`, followed by original track progression logic.
5. Original transform matrices and wheel corners, then
   `scr_contact_update_heights` as the physics routine order requires.

The track lookup APIs live in `scr_track`, not this module. Camera/road helper
operations take the existing `scr_physics` context; the latter needs its PAL
or NTSC frame multiplier to initialize the restart timer. Geometry and wheel
height operations take a track context. They mutate the original game-state
fields and scratch bytes, preserving the interface to the translated physics.

This module does not itself run the complete race, initialize all player/start
state, generate suspension forces/damage/countdown, process opponents or present
native graphics. `SCR_CONTACT_SUSPENSION_GRAPHICS` changes original object
parameters; it does not create OS sprites. The separate dynamics/main-loop
modules must preserve original call order and game events.

## Ground/edge particles and chain command boundaries

Collision calls require a `scr_contact_events` output and reset its count on
each call. A source edge-collision call can issue at most 64 particle draws and
one sample command; the fixed capacity is 65. Physical state, shared RNG,
periods, cooldown, particle validity, velocities and respawn coordinates are
translated. The source renderer/audio leaf submissions are explicit commands:

- `SAMPLE`: original sample index in `value`.
- `SPARK`: viewport-relative `x/y`; three pixels use color 3 and the final
  upper-right pixel color 15. The source keeps the same 16-pixel word address
  for all four draws. Its right-hand position is therefore
  `(x & ~15) | ((x+1) & 15)`, wrapping inside the word at its right edge.
- `GRAPHIC`: original dust-cloud object index and full-frame coordinates.
- `MASKED_OBJECT`: original chain object index and the parameter row's X/Y
  snapshot at the moment of its call. Positions must be captured before the
  source chain loop rewrites the parameter rows for the next segment.

The caller must dispatch these commands. Emitting a dust/chain command is not
presented as a completed sprite draw, and emitting a sample does not play it.
The command model preserves physical state and ordered leaf inputs while the
native presentation pipeline can report which commands it actually supports.

## Validation

The Windows x64 strict C11 build passes the synthetic helper tests and real
contact-height checks on all eight tracks. Linux GCC passes the same checks
with `-Wall -Wextra -Wpedantic -Wconversion -Werror`, AddressSanitizer and
UndefinedBehaviorSanitizer.

`compare_68k_contact.py` relocates the caller-supplied recovered HUNK using the
shared `compare_68k_physics.py` loader and executes the **original 68000
instructions** under machine68k 0.5.1 / Musashi. The completed run compared all
408,540 game-state bytes after each original/native call:

- 1,000 calls each for wheel speed, bilinear interpolation, suspension graphics,
  lateral bounce, camera transform, road boundaries and camera lateral offset.
- 1,000 wheel-height calls: 125 per real track, covering every segment plus
  varying road position, wheel corners, subsegment boundaries, old heights,
  speed and pitch inputs.
- 1,000 track-geometry calls across the eight real tracks, covering original
  geometry types `0, 1, 3, 4, 6, 7, 10` and varied camera quadrants/positions.
- 1,000 calls each for ground collision, edge collision and chain animation,
  comparing all caller game-state bytes plus ordered audio/render leaf inputs.

All **12,000 original-CPU/native comparisons passed**. The input,
shared-library hashes, located routine addresses, seed and counts are recorded
in `analysis/rea/stuntcarracer-contact-cpu-comparison.json`.

The contact comparison seeds identical expanded tables using the native track
module. It does not validate track expansion itself; that module has its own
separate original-CPU comparison. For the last three collision/chain operations,
only `playSample`, `setPixelColor`, `plotPixel`,
`renderGraphicsObjectAtPosition` and `renderMaskedGraphicsObject` are replaced
with RTS in emulator RAM, recording their ordered inputs instead. The original
source files remain unchanged. Those leaf bodies and their internal graphics
state/hardware writes are outside the comparison; particle/RNG/animation logic
still executes as original instructions. The report retains each leaf address
and original/replacement word. These are isolated routine calls, not a complete
racing trace, and do not establish AROS PPC64 execution or graphics behavior.

Reproduction on a Linux host with the oracle Python environment:

```sh
gcc -std=c11 -shared -fPIC -O2 -I ports/stuntcarracer/src \
  ports/stuntcarracer/src/scr_contact.c ports/stuntcarracer/src/scr_track.c \
  ports/stuntcarracer/src/scr_physics.c -o private/libscr_contact.so
python ports/stuntcarracer/tests/compare_68k_contact.py \
  private/stuntcarracer-unleashed/embedded-game.hunk \
  private/stuntcarracer-unleashed/game-data-native.bin private/libscr_contact.so \
  --cases 1000 --output analysis/rea/stuntcarracer-contact-cpu-comparison.json
```

No original executable or game-data bytes are bundled in the test script.
