# Original bitmap overlays and wheel sprites

`scr_overlay.c` translates the bitmap asset loader and software drawing routines
from `Vesuri/stuntcarracer` tag `1.1`, commit
`290ddb0c71ad47485a5ab678156ec87cf68b2121`. Original game: Geoff Crammond /
Microstyle. No executable, image or sprite data is embedded in the module.

## Native API

Allocate a `scr_overlay` context on the heap (about 33 KiB) and call
`scr_overlay_init` once with the recovered game data **before the original
sprite sheet at gameData+0x5beb6 is overwritten by another loader**. The native
initializer does not modify the game data. It creates:

- The complete 31,400-byte original bitmap cache: forty bitmap objects, with
  per-object data-relative offsets and lengths, no guest pointer casts.
- Twelve 72-byte hardware-sprite blocks: original control words, sixteen
  two-plane data rows and terminating control pair, totaling 864 bytes.

Objects `0..9`, `15..36` and `49..51` come from the recovered word-interleaved
sprite sheet. Objects `10..14` come from the decoded cockpit background, as in
`initializeGraphicsData:19695`. `loadBitmapData:19763` treats exactly color 1
as transparent: the cache stores a mask followed by four plane words for each
16-pixel cell, with transparent source bits cleared.

`scr_overlay_draw_masked` is the `renderMaskedGraphicsObject:19900` software
operation. Destination X is in **16-pixel word units**, Y in pixels. Both use
the source's low-byte interpretation. Dimensions come from the live game
parameter table, allowing the source suspension-height changes to shorten the
wheel image. The native call rejects out-of-frame or out-of-cache dimensions
instead of copying beyond owned buffers.

`scr_overlay_draw_position` translates `renderGraphicsObjectAtPosition:20050`
and `renderObjectColumn:19965`. It accepts signed word pixel positions, applies
the original rotated two-word masks and clips to the logical viewport
`x=32..287`, `y=16..143`. Source scratch words for current X/Y are retained.
It also preserves the source quirk that clipped top rows do **not** advance
the source-data cursor; the first visible row consumes the first cached row.

`scr_overlay_draw_event` draws contact commands:

- `SPARK`: source word-local right-pixel wrapping and colors 3/15.
- `GRAPHIC`: shifted/clipped dust-object drawing at original pixel coordinates.
- `MASKED_OBJECT`: chain/object drawing using its snapshotted word-unit X and
  pixel-unit Y. Deferred commands do not reuse the final chain parameter row.
- `SAMPLE`: rejected here; the caller must send it to audio.

The four-plane drawing APIs reject hardware sprite object indices `37..48`;
they are not reinterpreted as bitmap cells.

## Cockpit and wheel animation

`scr_overlay_draw_gameplay_cockpit` draws the original bitmap-tail order:
top bars `13/14`, the selected right/left wheel bitmap, engine/exhaust `10..12`,
then boost flames. It updates `flameAnimationFrame` exactly and selects special
flame objects `49/50` for frame 2. The caller must already have performed the
original suspension-graphics update. Message/HUD rendering is a separate call.

`scr_overlay_update_wheels` translates `updateWheelGraphics:13983`: add the
high byte of `wheelSpeed` into the byte accumulator; on carry, advance or
retreat the three-frame wheel cycle using local Z velocity's sign. It returns
the two original hardware sprite IDs, including the six-index alternate
graphics choice below wheel height 126. The caller supplies the original
VBlank `displayUpdateFlag` / `disableWheelUpdateFlag` gate.

`scr_overlay_draw_wheel_sprites_rgb` is an explicit software interpretation of
those original two-plane sprite blocks. It uses current game parameter
positions, raw 12-bit sprite palette colors, transparent color 0 and sprite0
priority over sprite1. The source writes `VSTOP=VSTART+15` while storing sixteen
data rows, so fifteen rows are displayed. This agrees with the original
[Commodore sprite-control documentation](https://amigadev.elowar.com/read/ADCD_2.1/Hardware_Manual_guide/node00BB.html),
which defines VSTOP as the row after the final displayed row; sprite pair 0/1
uses colors 17–19, documented in the
[Commodore sprite API reference](https://amigadev.elowar.com/read/ADCD_2.1/Libraries_Manual_guide/node0379.html).
This compositor is not copper/DMA/beam-timing emulation.

## Validation

The original recovered 68000 code was executed under machine68k 0.5.1:

- `initializeGraphicsData`: all 31,400 bitmap-cache bytes, all 864 sprite block
  bytes and all forty bitmap pointer offsets match the native cache.
- 1,000 masked writes compare all 32,000 planar-buffer bytes and all 408,540
  game-state bytes, covering every bitmap object and shortened live heights.
- 1,000 positioned writes compare complete planar/game buffers across shifted
  cells, viewport edges and clipped top/bottom rows for the dust objects.
- 1,000 wheel updates compare complete game state and both selected sprite IDs.
- 1,000 cockpit tails compare complete planar/game buffers and flame state.

That is 4,000 routine cases plus one full graphics initialization. The report
is `analysis/rea/stuntcarracer-overlay-cpu-comparison.json`; it records located
original routine/buffer addresses, input/library hashes and explicit bounds.
The script never starts hardware or substitutes its own emulation of the
original drawing instructions.

The isolated drawing comparisons deliberately alias the source fast and chip
destinations to one framebuffer. They validate the bitmap operation after
destination selection, **not the complete original fast/chip copy policy**.
For the cockpit-tail comparison, the caller-prepared suspension call is an
explicit RTS boundary and execution stops at the following message-HUD entry.
Those separate systems are not represented as part of the cockpit function.

Native strict C11 tests pass under Linux ASan/UBSan. Independent pixel tests
cover color-1 masks, shifted clipping, spark word wrapping, hardware palette
conversion, transparency, sprite priority, fifteen displayed rows, accumulator
carry and wheel direction. Real recovered data initializes all assets and
draws all three cockpit/flame frames. The RGB sprite interpretation is tested
against these source data/spec rules, not original chipset execution.

## Presentation limits

These APIs make the original dust, chain, wheel/cockpit bitmap and wheel-sprite
assets available to the native loop. They do not implement the original full
gameplay polygon painter, copper changes, blitter timing or frame scheduling.
The native application must explicitly decide how it composites these layers
with its current scene backend. A source-validated bitmap operation does not
make the application's complete displayed frame byte-identical to the original.
No AROS PPC64 compilation or runtime validation is implied.

Oracle reproduction:

```sh
gcc -std=c11 -shared -fPIC -O2 -I ports/stuntcarracer/src \
  ports/stuntcarracer/src/scr_overlay.c ports/stuntcarracer/src/scr_data.c \
  ports/stuntcarracer/src/scr_render.c -o private/libscr_overlay.so
python ports/stuntcarracer/tests/compare_68k_overlay.py \
  private/stuntcarracer-unleashed/embedded-game.hunk \
  private/stuntcarracer-unleashed/game-data-native.bin private/libscr_overlay.so \
  --cases 1000 --output analysis/rea/stuntcarracer-overlay-cpu-comparison.json
```
