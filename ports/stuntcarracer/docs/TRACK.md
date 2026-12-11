# Original track expansion and geometry

`src/scr_track.c` translates the original track-loading and geometry helpers
from Vesuri's tag `1.1` (`290ddb0c71ad47485a5ab678156ec87cf68b2121`). It expands
all eight original tracks into the original game-state byte layout. Geometry
comes from the supplied game data, not from reconstructed or invented road
shapes.

## API and state ownership

`scr_track_context` owns no buffers. The caller supplies the same writable
408,540-byte game-data image used by physics. The context stores the native
pointer and size, plus data-relative geometry/table offsets. No native address
is encoded in an original 32-bit hook or table field. Keep the default offsets
from `scr_track_init`; external/TNT table overrides are not validated here.

- `scr_track_expand(context, index)` translates `processTrackDataBuffer`,
  including repeated properties/directional coordinates, special geometry
  substitutions, primary and alternate curve indices, accumulated segment
  positions, height bases, lap/metadata/obstacle/feature records, difficulty
  selection and visibility. It calls the shared `scr_physics_random` 258 times
  when the original difficulty gate allows it. Multiplayer subsequent races
  preserve the original skip behavior.
- Set the game byte `currentTrackID` (`0xe333`) before expansion. As in the
  original, the expansion's track-number argument does not itself replace this
  separate difficulty-state byte.
- `scr_track_load_segment(context, segment)` loads all original configuration
  fields: primary/alternate encoded curve words, Bezier height bases, slope and
  direction flags, geometry type/format, steering/length/limit values and
  orientations. It does not change `currentSegmentIndex` (`0xd485`).
- `scr_track_read_interpolation(context, index, alternate, out)` returns the
  source high-height component and writes `tempByte4` with the low component.
  With `alternate!=0` it also copies the alternate encoded curve word into the
  primary word, exactly as the original helper does.
- `scr_track_get_point(context, interleaved_index, height)` translates
  `getTrackDataPoint`. Even indices use primary geometry and odd indices use
  alternate geometry; the returned wrapping word includes the relevant Bezier
  base and arithmetic shift by five. It does not mutate game state. Load the
  segment configuration before sampling a different segment or after another
  routine has deliberately changed the current primary curve word.
- `scr_track_advance(context, previous, out)` writes `currentSegmentIndex` and
  returns the next segment with wrapping; `previous!=0` means retreat.
- `scr_track_get_segment(context, segment, out)` reads expanded properties,
  grid coordinate, curve indices, accumulated world position and **raw** height
  bases, plus data-relative offsets for the planar geometry definition and both
  height curves. It does not load configuration or mutate game state. These
  descriptor height words are not pre-shifted `getTrackDataPoint` results.
- `scr_track_build_grid(context)` translates `initializeLookupTables`, filling
  the original 16x16 `trackSegmentGrid` at `0xdb80` with `0xff` and then writing
  each segment at its packed grid coordinate. Call this after expansion; the
  original expansion routine does not populate that lookup grid. A later
  segment wins when two coordinates coincide, matching the source.
- `scr_track_lookup_grid(context, coordinate, segment, outside)` translates
  `getSegmentAtGridCoordinate`, using `trackViewOffsetX/Y` and `gridLookupX/Y`
  from game state. It preserves byte wrapping before the bounds check and the
  original `tempByte4` scratch write. On an outside result, the coordinate
  output is unchanged and the segment output contains the original D0 sum;
  callers should branch on `outside` before using either output as a segment.
- `scr_track_adjust_grid` translates `findSegmentBySubGridAdjustment`. It
  returns the source neighbor coordinate and its segment, or segment `0xff`
  at an outer edge, preserving the two temporary byte writes.
- `scr_track_position` translates `calculateTrackPosition`, including the
  progression word, high-byte-only end marker, rendering-loop index and depth/
  visibility fields. It preserves signed comparison of wrapping words.

All serialized words are read/written explicitly in big-endian order. The
encoded curve/table offsets themselves use the original byte-swapped legacy
`0xb100` address convention. Arithmetic shifts, byte wraps, rotation-through-
extend flag effects and 16-bit accumulation are preserved explicitly. Primary
format bit 7 selects full two-byte height samples; compact samples pack the
height nibble and low component into one byte.

Invalid context/buffer/segment inputs are rejected. Expansion bounds the source
stream, limits segments to the original 100-entry tables, limits obstacle and
feature records to their 32-byte tables, and bounds repetition parsing to avoid
an endless malformed stream. Errors may leave partial expansion writes;
reload/reset the game image before retrying a malformed input. These bounds
are defensive additions, not claims that the original code rejected bad files.

## Source boundaries

| Original routine | Assembly line | Native operation |
| --- | --- | --- |
| `readTrackDataByte` / `applyDirectionalOffset` | 4415 / 4421 | Expansion stream and repeated coordinates |
| `processTrackDataBuffer` | 4443 | Full expansion, metadata and visibility |
| `switchToAlternateGeometryAndReadSegmentInterpolationValue` | 4719 | Alternate interpolation |
| `readSegmentInterpolationValue` | 4721 | Compact/full sample decoding |
| `getTrackDataPoint` | 5639 | Interleaved primary/alternate height samples |
| `advanceToNextSegment` / `retreatToPreviousSegment` | 5944 / 5954 | Segment index wrapping |
| `loadTrackSegmentConfiguration` | 9019 | Current geometry/configuration fields |
| `getSegmentAtGridCoordinate` | 8996 | View-relative 16x16 grid lookup |
| `findSegmentBySubGridAdjustment` | 9131 | Neighbor selection from subgrid bytes |
| `calculateTrackPosition` | 5689 | Progression/depth/render-loop fields |
| `initializeLookupTables` | 13058 | Expanded coordinate lookup grid |
| `initializeTrackDifficultyParameters` | 12485 | Shared RNG and difficulty fields |

This module does not itself render the track, calculate wheel contact, run race
rules or initialize every car state. Contact and scene modules consume these
tables. TNT replacement data, bridge animation and complete gameplay traces
remain outside this module's validated scope.

## Verification

`tests/test_track.c` uses a synthetic two-segment track with a repeated property
record. It verifies stream decoding, raw/shifted height conventions, segment
configuration, interpolation side effects, descriptor offsets, advance/retreat
wrapping and invalid buffers/counts. It passed Windows x64 strict GCC and Linux
GCC with AddressSanitizer and UndefinedBehaviorSanitizer.

`tests/compare_68k_track.py` loads and relocates the supplied recovered HUNK with
the shared `compare_68k_physics.py` loader, then executes its actual routines
under machine68k 0.5.1 / Musashi 68000. The original extended hook words in
emulator RAM point to the original offset table and geometry database; the
native side resolves the same data through its context rather than a guest
pointer cast.

**77,324 original-CPU/native comparisons passed:**

| Operation | Cases |
| --- | --- |
| Complete original track expansion | 32 (all eight tracks in four difficulty/state modes) |
| Segment configuration | 1,780 |
| Interleaved geometry height points | 33,888 |
| Primary interpolation | 3,560 |
| Alternate interpolation | 3,560 |
| Advance | 1,780 |
| Retreat | 1,780 |
| Grid initialization | 8 |
| Grid lookup | 8,192 |
| Subgrid adjustment | 18,432 |
| Track position/progression | 4,312 |

Every helper comparison includes all 408,540 game-state bytes; point and
interpolation calls also compare returned values. The report records input
and native-library hashes, relocated addresses and each track's expanded-state
hash: `analysis/rea/stuntcarracer-track-cpu-comparison.json`.

Reproduction from the workspace root in Ubuntu WSL:

```sh
gcc -std=c11 -O2 -fPIC -shared -Wall -Wextra -Wpedantic -Wconversion -Werror \
  -I ports/stuntcarracer/src ports/stuntcarracer/src/scr_track.c \
  ports/stuntcarracer/src/scr_physics.c \
  -o /home/jsopanen/.cache/amigarom/libscr-track-oracle.so
/home/jsopanen/.cache/amigarom/scr-oracle-venv/bin/python \
  ports/stuntcarracer/tests/compare_68k_track.py \
  private/stuntcarracer-unleashed/embedded-game.hunk \
  private/stuntcarracer-unleashed/game-data-native.bin \
  /home/jsopanen/.cache/amigarom/libscr-track-oracle.so \
  --output analysis/rea/stuntcarracer-track-cpu-comparison.json
```

These comparisons validate the stated original PAL track helpers. They do not
establish AROS/PPC64 execution, complete gameplay or TNT behavior.
