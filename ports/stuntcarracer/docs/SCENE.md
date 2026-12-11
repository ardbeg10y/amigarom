# Native scene work and limits

The practice application now uses [SOURCEFRAME.md](SOURCEFRAME.md), the complete source scene pipeline. This document describes earlier inspection/primitives work and its separate API boundaries.

The scene backend reports `SCR_SCENE_PARTIAL_NATIVE_ROAD` through
`scr_scene_backend()`. It renders the original recovered road geometry inside
the original cockpit background. Original clipped-edge generation, horizon
filling and near/far queue control have now been translated too. **The complete
original visibility/edge-list assembly and all drawing leaves are not yet
connected into a full gameplay renderer.**

## Source translations

Baseline: `Vesuri/stuntcarracer` tag `1.1`, commit
`290ddb0c71ad47485a5ab678156ec87cf68b2121`.

`scr_scene_geometry_point` translates the horizontal geometry/profile decoding
from `StuntCarRacer.s`:

- `interpolateOpponentTrackPositionFromData`, line 6079: little-endian X/Z
  pairs and four rotations selected by `trackHeightDifference`.
- `setupTrackGeometryForFrame2`, line 14354: packed/16-bit height profiles,
  raw wrapping 16-bit Bezier base addition, bank pairing and format flags.
- `generateTrackSegmentData`, line 14690: reverse coordinate iteration when
  the segment direction flag is set.

The expanded original track descriptor supplies each segment's grid cell,
geometry definition, primary/alternate curve offsets, raw height bases and
point limit. Every original coordinate pair is retained; a pair of banks at
adjacent samples becomes one native road quad. Grid coordinates add multiples
of 2048 original geometry units. No replacement track layout, centerline or
height curve is invented or embedded.

`scr_scene_camera_from_game` reads native-independent original game fields.
X/Z are original world fixed values divided by 4096. Height follows the
`calculateCameraTransform` eye baseline at line 9235, including 16-bit wrapping,
wheel-velocity adjustment and signed pitch correction. The inspection camera
is a new developer viewing aid placed behind the first recovered strip; it is
not the original race-start camera routine.

The scene uses the previously source/CPU-validated table angle/magnitude and
Q15 roll math in `scr_render.c`. The original cached-coordinate render path's
half-scale horizontal and eighth-scale height conversions are used. Source
`renderHorizon` clipping, sky/ground spans, colors 7 and 13, roll/pitch endpoints, and the
original 320x200 four-plane cockpit image are retained. The logical 256x128
viewport begins at framebuffer pixel (32,16).

`scr_scene_build_source_edge` translates `drawClippedLine` (15962) and
`outputClippedLine` (17169): sorted endpoints, four-plane clipping outcodes,
the original intermediate 16-bit DIVU/MULU clipping quantization, boundary
padding, horizon mode, flags and unsigned-carry Bresenham error arithmetic.
It emits original top/bottom/start/end headers and descending-Y sample records.
The supported non-overflow coordinate domain is explicitly bounded to
[-4096,4095]. Fully clipped edges retain the source boundary records and flags.

`scr_scene_fill_source_polygon` now drives actual road pixels. It keeps the
source left/right edge-chain identities rather than sorting rounded edge
crossings into spurious one-pixel spans. Its four-plane output was compared
with original `renderQuadrilateral`/`scanlinePolygonFill` (15800 onward).
`scr_scene_source_horizon` follows original `renderHorizon` (17290), including
the 8-unit non-preview adjustment, edge-selected sky wedge and colors 7/13.

`scr_scene_source_near` and `scr_scene_source_far` translate original
`renderTrackNear` (19080) and `renderTrackFar` (19167). Their callbacks retain:

- Decreasing 32-byte queue traversal, negative processed-record skip flags,
  original minimum/far offsets and zero termination.
- Central/left/right lateral drawing order for barrier/surface/road-edge or
  side-panel leaves.
- Temporary barrier queue-offset replay while drawing the outside road edge.
- Original ahead/behind/occluded opponent gating and single-draw sentinel.

These controllers do not replace missing leaf implementations with stubs.
The caller must supply drawing callbacks and the proper original queue records.
They are not yet the frame renderer's full visibility pipeline.

## Remaining native frame-assembly design

The mesh scene path still uses:

- A bounded 32-geometry-unit near plane with integer 3D interpolation.
- Descending average-depth painter ordering with stable original quad order
  for ties. This does not reproduce source command-queue visibility ordering.
- Original edge clipping and span generation for projected road quads. Generic
  polygons with more than one active chain per side use a native even-odd
  fallback outside the isolated original-quad equivalence claim.
- Source palette colors 1/2 selected by segment parity for road shading. This
  is a new shading rule; it does not implement the source's full surface flags.

The separate legacy `scr_scene_fill_polygon` Q16 pixel-center raster remains
available for bounded generic drawing and tests; road rendering no longer uses
it. The source near/far traversal is available but original visibility/edge-list
generation must still be connected before it can replace mesh painter order.
Crossing surfaces, overpasses,
holes, road sides and barriers may render differently. Mountain silhouette,
opponent car, damage, menus, text and complete HUD drawing are not implemented
here. Race logic and visibility flags do not yet control all rendered surfaces.

## API and ownership

- Initialize `scr_scene_mesh` to zero, call `scr_scene_build` with an already
  expanded `scr_track_context`, then release it with `scr_scene_free`.
- `scr_scene_geometry_point` can read one original world vertex without
  allocation. It does not modify expanded track data.
- `scr_scene_camera_from_game` reads current camera fields;
  `scr_scene_inspection_camera` selects a developer view of the mesh.
- `scr_scene_render` recovers the background, clears sky/ground, then draws
  road quads into caller-owned planar memory and reports frame statistics.
- `scr_scene_fill_polygon` exposes the bounded new raster primitive for tests.
  Out-of-bounds input vertices and malformed mesh indices are rejected.
- Source edge/polygon/horizon functions expose the translated raster work.
- Source queue controller callbacks receive explicit native state and operation
  enums; record offsets are integers, with no guest pointer dereferencing.

No guest address is cast to a native pointer. The mesh uses native allocations,
integer data offsets and widened coordinates. Camera/mesh bounds limit
interpolation arithmetic before it reaches fixed-point clipping operations.

## Validation

`tests/test_scene.c` checks viewport clipping, exact rectangular coverage,
triangle center-sampling, zero-area/outside results and preservation of pixels
outside the viewport. It optionally accepts recovered game-data and an output
prefix to expand/render every original track:

```sh
scr-scene-test private/stuntcarracer-unleashed/game-data-native.bin \
  private/stuntcarracer-unleashed/native-scene
```

Linux x86-64 strict warnings plus ASan/UBSan passed. All eight generated frames
had visible road quads and nonzero road pixel writes. Track 0 and 7 PNG versions
were visually opened. These are native rendered proof frames, not screenshots
of complete gameplay or of AROS PPC64 execution.

| Track | Original vertices | Native road quads | Drawn quads in inspection view |
| --- | --- | --- | --- |
| Little Ramp | 884 | 398 | 93 |
| Stepping Stones | 1024 | 456 | 94 |
| Hump Back | 990 | 442 | 93 |
| Big Ramp | 884 | 398 | 70 |
| Ski Jump | 838 | 379 | 118 |
| Draw Bridge | 1436 | 640 | 151 |
| High Jump | 980 | 438 | 90 |
| Roller Coaster | 1436 | 640 | 22 |

`tests/compare_68k_scene.py` executes the recovered supplied HUNK under
machine68k 0.5.1 / Musashi 68000 with bounded isolated calls. Across all eight
tracks, every X/Z vertex and full-resolution bank height matches original CPU
results: **8472 horizontal + 8472 height comparisons**. Another **1000** random
camera eye-baseline cases match `calculateCameraTransform`, for **17,944**
mesh/camera comparisons. Additional validation now includes:

- **20,480** complete original clipped edge records and flags, with boundary,
  degenerate and deterministic random cases in both normal and horizon modes.
- **1,000** complete four-plane quadrilateral framebuffers versus original
  `renderQuadrilateral`, including clipped vertices and all 16 colors.
- **1,000** complete horizon framebuffers across original pitch/roll values
  and both preview modes.
- **2,000** near/far dispatcher callback traces and final queue states under
  controlled drawing-leaf effects. For these tests only, in-memory leaf entries
  are replaced by RTS instructions and an instruction hook records calls;
  dispatcher and opponent-gate instructions remain original. This is isolated
  control-flow validation, not a test of complete original drawing leaves.
  The caller-supplied executable file is not modified.

There are **42,424** passing comparisons in this report, with the last 2,000
explicitly using controlled leaf stubs. The report in
`analysis/rea/stuntcarracer-scene-cpu-comparison.json` records hashes, addresses,
counts and limitations.

This establishes source mesh decoding, selected camera math, clipped-edge
records, isolated polygon/horizon framebuffers and queue traversal. It does
not establish equality of complete original/native gameplay frames. The full
source visibility pipeline and missing drawing leaves remain outstanding, and
no target SDK build or AROS PPC64 execution has occurred.
