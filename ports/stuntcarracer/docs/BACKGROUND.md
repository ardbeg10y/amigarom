# Original background pipeline

`scr_background_horizon` and `scr_background_mountains` translate the mutable
source background leaves, using the shared `scr_visibility` queue/edge pool.
They complement the isolated pixel composition helpers in `scr_scene` and
`scr_mountains`. The pinned source is Vesuri tag 1.1, commit
`290ddb0c71ad47485a5ab678156ec87cf68b2121`: `renderHorizon` at line 17290 and
`renderMountainHorizon` at line 19546.

Both functions accept `(scr_visibility *, uint8_t *planar, size_t capacity)`.
Supply the complete mutable recovered game image and a 32000-byte four-plane
framebuffer. Call `scr_mountains_load` during initialization. The frame caller
must perform the original queue-offset save/restore around background rendering;
these leaves intentionally overwrite queue offset/scratch slots. `edge_used`
and the serialized game edge pointer advance through `scr_visibility_line`,
using checked integer handles with base `0x1000`.

The horizon writes/rotates source coordinate words at `0xd8b4/6` and `0xd9f4/6`,
sets the temporary line mode, emits the original horizon edge and clears that
mode. It preserves source fill-Y, bitplane dispatch and edge scratch effects.
The source then writes a constant-X companion edge at the current allocation
pointer **without advancing it**. Its DBRA loop emits `top-bottom+1` samples,
one more than a normal edge record. This temporary edge is preserved byte for
byte and can be overwritten by the next allocated edge. Sky/ground spans use
the source colors 7 and 13 and source exclusive right endpoints.

Mountains visit silhouette segments in descending order, preserve their source
coordinate arrays and screen-X/Y fields, reset the queue offset for each visible
shape, and emit edges in original order. Polygon dispatch uses the shared exact
triangle/quadrilateral raster. Source counters and mask/fill scratch writes are
retained. At edge-pool exhaustion, the original polygon parser can branch before
consuming the remaining edge-index bytes; this stream behavior is also preserved
with bounds checks. No host pointer is stored in the game image or queue.

The pool has the visibility producer's 10000-byte logical limit plus 272 backing
guard bytes. Original horizon mode bypasses the logical limit; native code still
returns a size error if the line plus temporary edge would exceed actual backing
storage. The original can overwrite adjacent chip memory in that situation.
Normal bounded source frames and the validated horizon cases fit the pool.
Malformed game tables, oversized coordinates or truncated storage return errors.

## Original CPU verification

`tests/compare_68k_background.py` executes the actual supplied recovered HUNK
under machine68k 0.5.1/Musashi. It locates original prologues and derives original
BSS queue/edge addresses from instruction operands. No instruction, renderer or
drawing leaf is stubbed. The only state normalization replaces the original
edge pointer/queue edge addresses with validated native integer handles.

The saved report `analysis/rea/stuntcarracer-background-cpu-comparison.json`
records 2000 passing cases: 1000 horizon and 1000 complete mountain passes.
Every case compares:

- All 408540 game-image bytes, including coordinate/counter/fill/mask scratch.
- All 1648 queue bytes.
- All 10272 edge-storage bytes, including untouched bytes and the unallocated
  horizon companion edge.
- All 32000 framebuffer bytes, including untouched areas outside the viewport.

The run covers varied source roll/yaw/pitch, preview and rendering signs, existing
edge allocations, and mountain pool starts at 0, 1000, 6000, 9500, 10000 and 10002
bytes. It allocated 573998 source edge bytes across the checked cases. The HUNK
SHA-256 is `e422c5c0265e087d249d5443446acac5ca72e72c8d3a47c5ff50e12398faf6d8`.
The same 2000 comparisons also pass with AddressSanitizer and
UndefinedBehaviorSanitizer enabled in the native library. Six separate native
bounds checks cover null buffers, short storage, invalid pool usage and an
uninitialized mountain table.

Example Linux/WSL commands from the repository root:

```sh
gcc -std=c11 -Wall -Wextra -Wpedantic -Wconversion -Werror -shared -fPIC \
  ports/stuntcarracer/src/scr_{background,visibility,mountains,trackdraw,scene,render,data,track,physics}.c \
  -o /tmp/libscr-background.so
python ports/stuntcarracer/tests/compare_68k_background.py \
  private/stuntcarracer-unleashed/embedded-game.hunk \
  private/stuntcarracer-unleashed/game-data-native.bin /tmp/libscr-background.so \
  --cases 1000 --output analysis/rea/stuntcarracer-background-cpu-comparison.json
```

This verifies mutable background leaves, not an entire game frame or execution
on AROS PPC64. Visibility, foreground traversal, cockpit/HUD and presentation
remain separate composition stages.
