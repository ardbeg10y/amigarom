# Original opponent car shape renderer

`scr_opponentdraw.c` translates `StuntCarRacer.s` tag 1.1. The car uses the source
shape construction and ordered palette polygons rather than a replacement mesh.

| Source | Coverage |
| --- | --- |
| `clampAndSetupCoordinates`, lines 3265–3337 | Signed clamping, four required coordinate projections, original coordinate-array corrections |
| `renderTrackQuadrilateral`, lines 3339–3360 | Four cap edge calls at queue offset `0x660` |
| `calculateStepSizes`, lines 3361–3426 | Word-width signed half/quarter/eighth sizes |
| `setupRenderingCoordinates`, lines 3428–3497 | First body plane and two wheel rectangles |
| `setupQuadrilateralVertices`, lines 3499–3572 | Second body plane, joining edges and two wheel rectangles |
| `negateViewOffset` / `calculateRelativeViewOffset`, lines 3574–3639 | Exact rectangle vertex construction and 16 edge calls |
| `calculateCoordinateDeltas`, lines 3641–3691 | Signed word differences, arithmetic halving, unsigned magnitude clamps and translation |
| `renderOpponentCar`, lines 17471–18006 | Visibility/distance gates, optional cap, ten ordered polygon parts, null/common clipping rejection, colors, queue restoration |

The context exposes native game/queue arrays and three required pipeline leaves:
`project` implements `updateCoordinateTransforms`; `edge` implements
`drawClippedLine`; `quad` implements `renderQuadrilateral`. Edge handles are
32-bit integers whose low 24 bits identify a validated record. They are never
cast to native pointers. A quad receives the original A0–A3 order after the
original null/common-clipping checks. The callback reads the current source
queue offset at `game+0x59a48`; the edge callback must not advance that offset,
because the controller performs the source caller's advance.

Use `scr_opponentdraw_render` for the full shape path. It performs four project
calls, 32 edge calls, then up to ten quad calls. Use
`scr_opponentdraw_render_prepared` only when that frame's source opponent edge
records are already generated. A typical projection adapter delegates to
`scr_visibility_update_coordinate` with a local index word. A quad adapter
copies `game[0xd438]` to `scr_trackdraw.track_rendering_enable` and calls
`scr_trackdraw_quad`. These precise leaf implementations live in the visibility
and track drawing modules. The controller propagates callback errors and
restores the caller's queue offset on failure.

The ordered polygon records, relative to queue offset `0x5e0`, are:

| Part | Edge byte offsets | Color |
| --- | --- | --- |
| Optional cap | `80,84,88,8c` | 5 |
| Wheel rectangle | `60,64,68,6c` | 0 |
| Wheel rectangle | `70,74,78,7c` | 0 |
| Side | `20,38,10,30` | 12 |
| Side | `18,3c,28,34` | 12 |
| Body plane | `10,14,18,1c` | 10 |
| Body panel | `38,24,3c,14` | 15 |
| Body panel | `30,1c,34,2c` | 9 |
| Wheel rectangle | `40,44,48,4c` | 0 |
| Wheel rectangle | `50,54,58,5c` | 0 |

The cap appears only when smoothing is zero and the signed opponent-distance
offset lies in `[28,228]`. The main distance gate retains the source's mixed
unsigned `<10` and signed `>=3200` comparisons, including its behavior for word
values with bit 15 set. No extra gameplay distance policy is introduced.

`tests/compare_68k_opponentdraw.py` passed 2,000 preparation and 2,000
full-controller cases against the supplied recovered PAL executable under
machine68k 0.5.1/Musashi M68000. It compares every one of the 408,540 game bytes,
the complete queue, every projected index/source pair, all 96,000 emitted edge
calls including endpoint coordinates, and 6,036 quad calls including handles,
color, queue state and the original plane masks. The three required leaves are
RAM-only source boundaries in this contract comparison. The edge boundary also
retains the source D1/D2 clear-on-return contract. This test proves shape and
dispatch semantics; it does not by itself prove projection or polygon pixels.
With `--integrated`, an additional 2,000 comparisons execute the actual original
`renderOpponentCar`, all coordinate projection, all edge production, and all
polygon rasterization with no leaf stubs. Native callbacks connect
`scr_visibility_update_coordinate`, `scr_visibility_line` and
`scr_trackdraw_quad`. These cases compare the complete game state with only the
edge-pool pointer relocated to the native virtual-handle range, the complete
queue, every generated edge byte and the whole 32,000-byte planar framebuffer.
Cases include normal/special projection, eight cardinal/diagonal roll matrices,
varied yaw and viewport center, signed input positions, distance-dependent
shape sizes and optional-cap boundaries. The broader test exposed and verified
the shared raster fix for the source's two-transition limit on empty edges.
Combined validation therefore covers 6,000 cases. Hashes and counts are recorded in
`analysis/rea/stuntcarracer-opponentdraw-cpu-comparison.json`.

The standalone C unit test checks all ten palette/shape calls, smoothing and
distance gates, common clipping flags, source state restoration, callback
failures and invalid contexts. Strict GCC C11 warnings and ASan/UBSan pass:

```sh
gcc -std=c11 -Wall -Wextra -Wpedantic -Wconversion -Werror \
  -fsanitize=address,undefined -Iports/stuntcarracer/src \
  ports/stuntcarracer/tests/test_opponentdraw.c \
  ports/stuntcarracer/src/scr_opponentdraw.c -o /tmp/scr-test-opponentdraw
/tmp/scr-test-opponentdraw
```

These original/native CPU comparisons cover a complete
opponent drawing invocation, rather than the complete gameplay visibility pass
or opponent movement. The full game renderer must connect its visibility
producer, source edge pool and shared raster to this controller, as the
integrated oracle does; callbacks are required executable dependencies.
