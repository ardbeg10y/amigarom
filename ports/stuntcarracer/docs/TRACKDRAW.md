# Original track drawing leaves

`scr_trackdraw.c` translates the pinned 1.1 `StuntCarRacer.s` drawing routines
at source lines 15800 (`renderQuadrilateral`/`scanlinePolygonFill`), 18008
(`clipLineAndMakeEdge` and perimeter clipping), 18305 (`findActiveEdgesForScanline`
and `initializeEdgeSortBuffers`), 18656–19349 (road, barriers, outlines and side
panels), 19353 (`rasterizeVerticalEdge`), and 19522 (`sortTriangleVertices`).
The source commit is `290ddb0c71ad47485a5ab678156ec87cf68b2121`.

These leaves consume original clipped edge samples. They preserve chain identity,
exclusive right spans, the shared two-transition quadrilateral/one-transition
triangle budget, negative track-rendering flag early exit, circular active-edge
selection, non-convex split/restore, and original boundary closure traversal.
The wrap interval in active-edge selection has a strict first endpoint. Sorting
intersections into a generic even/odd polygon would change pixels near rounded
vertices. Outlines preserve the original endpoint-cap and zero/256 boundary
handling rather than reconstructing a line from endpoints.

## Caller contract

An edge is big-endian `topY,bottomY,startX,endX,samples...,0x8000`. The sample count
is `topY-bottomY`, with the first sample at `topY-1`. Queue records are 32 bytes;
the first seven longwords combine a flag byte and a low-24-bit edge handle.
Handles are integer offsets into the supplied pool, typically `0x1000+offset`,
matching `scr_visibility`. Handles are validated before resolving a native
address. Geometry and sample words must be in the source viewport ranges
`0..256` and `0..128`.

Initialize `scr_trackdraw` to zero and supply `edges`, `edges_size`, `edge_used`,
`edge_base`, `planar` and `planar_size`. The framebuffer is the original four
320×200 bitplanes; the logical track viewport is 256×128 at screen `(32,16)`.
`scr_trackdraw_quad` and `scr_trackdraw_triangle` accept three/four source edge
handles in the original argument order. Set `track_rendering_enable` explicitly.
The optional `game`/`game_size` receives the source `polygonFillStartY` and
transition-budget scratch writes. `pixels` counts writes, including overdraw.

`scr_trackdraw_polygon` takes a circular edge list, the initial edge's index
(`pivot`, corresponding to original `edgeSortBuffer`), and that edge's queue
flag byte. It supports at most 128 edges with bounded split state. Private sort
records, pointers, color dispatch, clipping state and stack frames live in native
variables; their guest scratch addresses are not emulated in the game image.

`scr_trackdraw_queue` is a `scr_scene_source_near`/`far` drawing callback. It
requires the complete mutable game image, reads original track colors/flags,
writes the surface property/active bytes at `0xd461`/`0xd4d2`, and updates the
semantic queue's `barrier_offset`. `queue_offset`, `current_offset` and
`barrier_offset` are held by `scr_scene_source_queue`, not mirrored to game
pointer/sort scratch. A caller dispatching opponent rendering must supply that
module with the current queue offset in the original game field as required by
its API. `SCR_SCENE_OPPONENT` returns `SCR_BAD_ARGUMENT`; route it explicitly to
the opponent module.

Boundary closure appends exact constant-X records to the mutable edge pool.
Copy the visibility producer's `edge_used` into the draw context, then copy the
updated value back after drawing. Keep capacity for the original final-record
guard: `10000+272` bytes. The original clipping helper permits an append starting
at byte 10000, then refuses further starts above that limit. This refusal omits
the affected polygon just as the source does; backing-storage truncation is
returned as an error. Existing records are unchanged. Input pointers must not
alias framebuffer storage.

## Validation

`tests/compare_68k_trackdraw.py` loads and relocates the supplied recovered HUNK,
locates the actual instruction prologues, and executes the original routines
under machine68k 0.5.1/Musashi. It compares the complete 32000-byte framebuffer;
no rendering leaf is stubbed. Source-validated native clipped edge generation
supplies identical edge records to both sides, so this report tests raster and
queue leaves rather than the visibility producer. The original binary SHA-256
is `e422c5c0265e087d249d5443446acac5ca72e72c8d3a47c5ff50e12398faf6d8`.

The saved report `analysis/rea/stuntcarracer-trackdraw-cpu-comparison.json` records
13000 passing cases: 1000 each for quadrilaterals, triangles, outlines, concave
polygons, two barriers, four road/barrier outline walks, road surface and two
side panels. Cases cover clipped/missing records, rotated list pivots, both
render-enable signs, zero-height transitions, 0/256 outline caps, closure
direction, alternating colors, surface properties and edge-pool exhaustion.
Queue tests also compare semantic barrier offsets, surface flags and all appended
edge bytes. Quad/triangle tests compare original fill-Y/budget scratch. The run
performed 69619420 pixel writes and compared 443540 appended closure bytes.
Private native sort/pointer scratch is deliberately outside guest-state equality.

Example commands from the repository root on Linux/WSL:

```sh
gcc -std=c11 -Wall -Wextra -Wpedantic -Wconversion -Werror \
  -shared -fPIC ports/stuntcarracer/src/scr_{trackdraw,scene,render,data,track,physics}.c \
  -o /tmp/libscr-trackdraw.so
python ports/stuntcarracer/tests/compare_68k_trackdraw.py \
  private/stuntcarracer-unleashed/embedded-game.hunk \
  private/stuntcarracer-unleashed/game-data-native.bin /tmp/libscr-trackdraw.so \
  --cases 1000 --output analysis/rea/stuntcarracer-trackdraw-cpu-comparison.json
gcc -std=c11 -Wall -Wextra -Wpedantic -Wconversion -Werror \
  -fsanitize=address,undefined -g -Iports/stuntcarracer/src \
  ports/stuntcarracer/tests/test_trackdraw.c \
  ports/stuntcarracer/src/scr_{trackdraw,scene,render,data,track,physics}.c \
  -o /tmp/test-trackdraw
/tmp/test-trackdraw
```

Strict host units and AddressSanitizer/UndefinedBehaviorSanitizer pass. These
checks establish original drawing-leaf behavior with supplied edge records,
not a complete original game-frame oracle or validated PPC64 runtime. Queue
production, opponent geometry, mountains, cockpit and presentation belong to
their separate modules.
