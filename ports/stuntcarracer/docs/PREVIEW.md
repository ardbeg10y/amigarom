# Original four-view track preview

`scr_preview.c` translates the original `renderTrackPreview` -> grid -> segment
-> edge queue -> near-scene renderer. It uses the original projection,
visibility, shared line-edge pool, road/barrier drawing and raster routines,
with the real preview background, track-name header, font and palette.
There is no inspection mesh, replacement track model or interpreter at runtime.

## API and ownership

```c
scr_preview *preview=scr_preview_create(game,SCR_DATA_SIZE,track,&status);
status=scr_preview_rotate(preview,1);  /* source left; right is -1 */
const uint8_t *rgb=scr_preview_rgb(preview);
scr_preview_destroy(preview);
```

The context owns a private full game copy, visibility/geometry contexts,
original decoded/header background, planar frame and RGB frame. Construction,
rotation, bridge/track generation and original rendering scratch cannot alter
the caller's career, RNG, race times, input or other game bytes. Allocations
are reused for rotations. A partial construction failure releases every owned
allocation. Preview frames require the application's existing 128 KiB startup
stack because the shared polygon raster keeps bounded local sorting arrays.

The original cameraAngleIndex wraps as a byte and selects one of four views
with `&3`. Rotation is a key-down action; native menu releases/repeats keep it
from advancing continuously on a held rawkey. The original wait/release loop,
window/palette scheduling and confirmation are host application boundaries.
The preview itself has no physics clock or audio IO.

Menu integration appends `SCR_MENU_PREVIEW` after PROMOTION. `show(PREVIEW)`
creates the private context without modifying the supplied master game state.
Raw Amiga left/right (`4f`/`4e`) rotate in source directions, Space/Return emits
CONTINUE and Escape emits the appended CANCEL action. Root session code owns
MATCHUP -> PREVIEW -> DRIVING and practice -> PREVIEW -> DRIVING transitions;
CANCEL returns through the session to the menu.

## Original call composition

Initialization copies player configuration and seed state, prepares original
matrices and segment flags, expands the selected track and grid, initializes
the drawbridge, loads mountain tables and generates original far geometry.
It decodes `imageTrackPreviewBackground`, sets source normal/Super League
track colours and draws the original track header and instruction string.
Graphics/audio/CIA hardware setup and blocking fades are host boundaries.

Each redraw then follows source lines 9424..9447:

1. Set original preview queue minimum60h, preview flag and the selected camera
   position/yaw from the four original tables. Use original height3f0h and
   viewport center0700h.
2. Run translated `prepareFrameRendering`, then copy exactly the original
   preview background region (per-plane140h..167fh).
3. Enable preview projection mode and sweep the original 17x17 grid in its
   original order: positive x8..1, then x-8..0, z16 down to0.
4. For each real segment, apply original coordinate transform, ordering tests,
   rendering flags and endpoint flags. Start the edge queue at minimum+16,
   reset its shared edge storage and enter original drawTrackSegmentWireframe.
5. Traverse the original near-scene queue and execute real track/barrier/edge
   raster calls, then restore original preview flags/minimum.

`scr_visibility_preview_edges` is a narrow new entry into the existing edge
producer. It begins at the original cross-edge continuation for the first row,
skipping the ordinary connecting-edge prefix exactly once. All existing
visibility/process/generate callers use the original path unchanged.
The preview uses its own near-scene adapter, so the gameplay sourceframe
composer is unchanged.

## Validation

[The CPU oracle](../../../analysis/rea/stuntcarracer-preview-cpu-comparison.json)
passes **64 complete frames**: all eight original tracks, four camera views,
normal and Super League contexts. It compares every one of the32,000 planar
bytes, the complete normalized command queue and the complete used edge pool
against original 68000 execution. The only replaced original leaf is the
palette fade/wait; no grid, segment, projection, scene or raster callee is
stubbed. Identical native-prepared expanded track fixtures are supplied to
both calls. Final raster-private game scratch has a native representation;
complete final-game-byte equality is not claimed, and all differing offsets
are explicitly listed in the receipt.

The constructor/header/background and native key/lifetime policy have separate
ASan/UBSan real-data tests. Those cover all 64 views, eight-step clockwise/
counterclockwise round trips, identical return-to-initial planar pixels,
unchanged caller bytes and menu Continue/Cancel behavior. Preview images for
all eight tracks and four normal views remain local under
`private/stuntcarracer-preview/`; the original track0 image was inspected.

Shared-renderer regressions were rerun against the same module build:

- [2,250 visibility comparisons](../../../analysis/rea/stuntcarracer-preview-regression-visibility.json).
- [512 whole-scene comparisons](../../../analysis/rea/stuntcarracer-preview-regression-sourceframe.json),
  including full planar pixels and no called drawing-leaf substitutions.
- [5,200 menu comparisons](../../../analysis/rea/stuntcarracer-preview-regression-menu.json).

The genuine MACPPC GCC10.5 PPC64 compiler accepts preview, menu and visibility
with strict warnings and `-Werror`. Those independent object checks do not
establish application linking, AROS runtime or physical G5 execution; root's
integrated build/runtime receipt owns that evidence.

Current source/object hashes and test limits are in
[preview validation](../../../analysis/rea/stuntcarracer-preview-validation.json).
Only the supplied PAL executable is the original CPU oracle; the native game
retains its separately tested NTSC timing.
