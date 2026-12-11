# Rendering translation coverage

The practice application now uses [SOURCEFRAME.md](SOURCEFRAME.md), the complete source scene pipeline. This document describes earlier inspection/primitives work and its separate API boundaries.

Baseline: `Vesuri/stuntcarracer` tag `1.1`, commit
`290ddb0c71ad47485a5ab678156ec87cf68b2121`. The source file is
`private/stuntcarracer-source/StuntCarRacer.s` in this workspace.

Implemented source operations in `src/scr_render.c`:

| Native function | Source routine / line | Preserved behavior |
| --- | --- | --- |
| `scr_render_pixel` | `setPixelColor`, 15153; `plotPixel`, 15200 | 16 colors, bit 7 is the first pixel of a planar byte; four planes with 8000-byte stride |
| `scr_render_span` | `drawHorizontalLine`, 15607; `applyBitplaneMask`, 15632; `fillHorizontalSpan`, 15740 | Right edge excluded; mask replaces the selected pixels in every plane |
| `scr_render_masked_object` | `renderMaskedGraphicsObject`, 19900 | Each source cell has a mask and four color words; each destination word becomes `(old & mask) | color` |
| `scr_render_rotate_vertex` | `projectVertexToScreen`, 11685 | Signed word multiplication, 32-bit ASL wrap before SWAP, 16-bit ADD/SUB wrap, arithmetic shifts, screen center at 128/64 |
| `scr_render_angle_magnitude` | `calculateDivision`, 13681; `calculateVectorMagnitude`, 13739 | Reciprocal-table angle approximation and separate magnitude table, original quadrant signs and word wrapping |
| `scr_render_project_track` | `projectTrackXToScreen`, 11628; `transformCoordinate`, 11656 | Original normal/special X/Y projection paths and depth-divisor state |

Despite its label, `calculateDivision` calculates a table-approximated angle;
replacing it with ordinary perspective division would change the game. The two
tables are 4096-byte big-endian arrays at game offsets `0xe546` and `0xf546`.
Pass them from the recovered game-data buffer; the module embeds no game tables.

The special projection's `ADD.B #$31,perspectiveDepthDivisor` updates the high
byte of a big-endian word. This is preserved even on a little-endian host.
The raw input/output words hold signed 68k bit patterns. Arithmetic avoids C
signed overflow, implementation-defined signed narrowing, unaligned loads and
native-pointer aliases into serialized data.

Caller-facing bounds checks are new safety behavior. Out-of-buffer pixels or
rectangles are rejected rather than writing outside the framebuffer. The
original rectangle DBRA counts are exposed as actual nonzero dimensions.
Zero-length spans do nothing. Coordinate `-32768` cannot be absolutized to a
positive signed word by the original angle routine; that input is explicitly
rejected rather than trying to reproduce the original invalid division path.

Validation:

- All 16 pixel colors, including last-pixel boundaries; many spans crossing
  byte and word boundaries; complete framebuffer clearing.
- Independent per-byte reference for masked rectangles and no writes on a
  truncated source.
- 10,000 roll projections compared with a separate signed 64-bit floor-division
  reference, including Q15 extremes and word overflow.
- Angle/magnitude lookup cases for positive, negative, zero and near-limit
  coordinates; quadrant sign handling; invalid table lengths.
- Normal and special track projection cases, including high-byte divisor
  updates on positive and negative depth values.
- Windows x64 strict-warning compile and Linux x86-64 AddressSanitizer plus
  UndefinedBehaviorSanitizer runs passed.

The supplied executable has now also been executed as an isolated CPU oracle
using `machine68k==0.5.1` / Musashi 68000. `tests/compare_68k_render.py` reuses
the physics harness's validated six-HUNK relocation loader, identifies unique
routine signatures in the supplied executable, loads the recovered game tables,
and limits each routine call to 100,000 cycles. It compares raw output words
with a Linux x86-64 native shared build of `scr_render.c`:

| Original binary routines | Passing comparisons |
| --- | --- |
| `projectVertexToScreen` | 5,096: all 4,096 combinations of eight word-edge inputs plus 1,000 deterministic random cases |
| `calculateDivision` + `calculateVectorMagnitude` | 1,081 angle/magnitude pairs across all quadrants, zero/equal coordinates and random cases |
| `projectTrackXToScreen` + `transformCoordinate` | 2,000 coordinate/depth triples, 1,000 normal and 1,000 special-mode cases |

All **8,177** comparisons passed. The report at
`analysis/rea/stuntcarracer-render-cpu-comparison.json` retains hashes of the
supplied HUNK, recovered data and native library, resolved routine addresses,
counts and limitations. This validates the actual supplied machine code's
isolated math operations rather than only a second source translation.
`-32768` angle ABS inputs remain outside the declared native domain; random
full projection inputs were bounded to avoid that invalid original path.

These are bounded rendering routines, not the complete gameplay renderer.
Track geometry preparation, full command queue, edge clipping, filled polygons,
occlusion, sprites at arbitrary sub-word X positions, text controls and native
AROS presentation remain unimplemented. Raster/masked-object tests have not yet
been compared with CPU execution. No source-to-gameplay framebuffer comparison
or actual AROS PPC64 execution has yet occurred. The module performs
no direct custom-register writes, DMA or copper-list operations.
