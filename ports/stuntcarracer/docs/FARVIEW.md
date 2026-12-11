# Original far-track geometry and projection

`scr_farview.c` translates these tag 1.1 `StuntCarRacer.s` functions:

| Source | Native coverage |
| --- | --- |
| `generateTrackSegmentData`, lines 14690–14818 | Every segment, adjacent-segment flags, height preparation, original point suppression/selection and geometry records |
| `initializeTrackSegmentBuffers`, lines 14820–14842 | Default depth 120 and four track-specific override pairs |
| `transformCoordinates`, lines 14844–14996 | Record traversal and wrap, grid transform, perspective, barrier decisions, screen rotation, render-buffer headers and stopping conditions |
| `transformXCoordinateToPerspective`, line 11646 | Original angle lookup, yaw subtraction and vector-magnitude divisor |
| `transformYCoordinateToPerspective`, line 11669 | Original angle lookup, viewport-center subtraction and arithmetic shift |

The generator calls the independently translated `scr_segmentview_setup`, track
configuration/advance functions and `scr_visibility_interpolate`. These execute
the original height profiles and geometry database. The transform calls
`scr_visibility_view_segment` and the unconditional source screen rotation.
Far projection uses the source's height shift by three, which differs from the
near coordinate helper's shift by two.

`scr_farview_generate(visibility,track)` produces native arrays in the shared
`scr_visibility` context:

- `segment_geometry[1200]`: original big-endian records, each 14 bytes: flags
  and segment index, then two `(x,z,height)` word triples.
- `segment_data[80]`: byte offsets into that array; zero is valid.
- `game+0x57a02`: `SCR_FARVIEW_GEOMETRY_BASE` (`0x20000`) plus generated size.
  This is a virtual integer handle, never a native address.
- `game+0x57770`: original per-segment depth table.

The original `segmentDataPointers` declaration has 51 longwords followed
immediately by 29 `drawBridgeSegmentPointer` longwords. Source indexing uses the
contiguous 80-entry region; tracks 5 and 7 each contain 78 segments. Entry 51 is
also the bridge pointer. Using only the first declaration's length truncates
real tracks. The native array preserves the contiguous logical table with
offsets. Unwritten geometry tails retain their previous bytes, as source BSS
does on repeated generation.

Generation retains the original curvature threshold, forced terminal points,
steering flags and the special geometry `0x25`/point `0x18` selection. It does
not insert guessed vertices. Original source geometry sizes are:

| Track | Segments | Records | Bytes |
| --- | --- | --- | --- |
| 0 | 44 | 51 | 714 |
| 1 | 56 | 69 | 966 |
| 2 | 53 | 54 | 756 |
| 3 | 44 | 51 | 714 |
| 4 | 40 | 44 | 616 |
| 5 | 78 | 82 | 1148 |
| 6 | 52 | 59 | 826 |
| 7 | 78 | 78 | 1092 |

`scr_farview_transform(visibility)` consumes these records from the current
segment's offset. Call it after preparing the original camera fields and
previous left/right projected extrema (`0x579fc/0x579fe`). It updates source
coordinate/height tables, barrier points, current segment, `render_buffer[128]`
and the far index at `game+0x579fa`. Geometry traversal wraps at the recorded
write limit exactly as the source does. `scr_farview_initialize_depth` is also
available separately; generation calls it internally.

Native entry points validate array capacity, word alignment, track IDs, segment
count, record headers and record bounds. Invalid data returns an error rather
than emulating a 68000 address error or overflowing original BSS. Inputs to the
direct perspective leaves are original word bit patterns. They share the
existing angle lookup helper's rejection of the unrepresentable positive word
absolute value for `0x8000`.

`tests/compare_68k_farview.py` passed 1,064 recovered-executable comparisons under
machine68k 0.5.1/Musashi M68000: 32 depth initializations, 32 complete generators
(all eight tracks in four original modes), and 1,000 complete far-coordinate
transforms. No source instruction or rendering leaf is stubbed. The oracle
compares every one of the 408,540 game bytes with the geometry pointer relocated
to the native handle range, every byte of the 1,200-byte geometry buffer, all
active segment pointer offsets and the full 128-byte render buffer. Camera
cases vary yaw, pitch, roll, height, off-road state and previous extrema across
all tracks. Evidence and hashes:
`analysis/rea/stuntcarracer-farview-cpu-comparison.json`.

The C unit test covers override initialization, direct projection bounds,
single-record projection, record-ring wrap, barrier flags and malformed state.
Strict C11 GCC warnings and ASan/UBSan pass. Run the CPU oracle with a shared
host library containing farview, segmentview, visibility, track, scene, render,
physics and data:

```sh
python ports/stuntcarracer/tests/compare_68k_farview.py \
  private/stuntcarracer-unleashed/embedded-game.hunk \
  private/stuntcarracer-unleashed/game-data-native.bin \
  /path/to/libscr-farview-oracle.so --cases 1000 \
  --output analysis/rea/stuntcarracer-farview-cpu-comparison.json
```

This validates the original far-track producer and its dependencies. It does
not establish a whole-game frame trace or AROS/PPC64 execution; the full frame
controller must still schedule the producer and consume its queue/edge output.
