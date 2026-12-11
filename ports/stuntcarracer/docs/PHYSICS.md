# Fixed-point physics translation

Baseline: `Vesuri/stuntcarracer` tag `1.1`, commit
`290ddb0c71ad47485a5ab678156ec87cf68b2121`. Source remains under ignored
`private/stuntcarracer-source`. The supplied PAL Unleashed executable, extracted
from the user's archive, is the independent execution reference.

`scr_physics` holds a native pointer to caller-owned game data. State fields
retain the original big-endian byte layout. Integer offsets into that buffer
are never cast into native pointers. Call `scr_physics_init` with the recovered
408,540-byte data buffer; PAL selects multiplier 6 / timestep 39, NTSC selects
7 / 34 according to the source's integer constants.

| Native entry | Original routine / source line |
| --- | --- |
| `SCR_PHYSICS_VELOCITY` | `applyVelocityIntegration`, 10979 |
| `SCR_PHYSICS_ANGULAR_VELOCITY` | `integrateVelocityComponents`, 11003 |
| `SCR_PHYSICS_WORLD_POSITION` | `updateWorldPosition`, 10866 |
| `SCR_PHYSICS_DAMPING` | `updateVelocityDamping`, 11401 |
| `SCR_PHYSICS_WHEEL_CORNERS` | `calculateWheelCornerPositions`, 10835 |
| `SCR_PHYSICS_MATRICES` | `calculateTransformMatrices`, 10452 |
| `SCR_PHYSICS_EXPECTED_HEIGHTS` | `calculateExpectedTrackSurfaceHeights`, 11027 |
| `SCR_PHYSICS_ORIENTATION` | `updateCarOrientation`, 11369, including `calculateRollAngleTransition` and `getSteeringMultiplier` |
| `SCR_PHYSICS_COLLISION_DRAG` | `updateCollisionState`, 11470 |
| `SCR_PHYSICS_SPRING_FORCES` | `calculateSuspensionSpringForces`, 11542, including attenuation and byte-product operations |
| `SCR_PHYSICS_WORLD_TO_LOCAL` | `transformWorldCoordinates`, 10604 |
| `SCR_PHYSICS_VIEW_ANGLES` | `calculateViewAngles`, 10629 |
| `SCR_PHYSICS_SECONDARY_COORDINATES` | `calculateSecondaryCoordinates`, 10641 |
| `SCR_PHYSICS_TERTIARY_COORDINATES` | `calculateTertiaryCoordinates`, 10666 |
| `scr_physics_trig` | `calculateSine` / `calculateCosine`, 13642 / 13646 |
| `scr_physics_random` | `generateRandomNumber`, 11715 |

Line references identify source labels; byte layouts are verified against the
source aliases and recovered executable. Several legacy matrix label suffixes
do not equal their offsets. For example, `transformMatrix44` is at matrix
offset `0x42`, and `transformMatrix48` is at `0x46`.

The implementation preserves word/longword wrapping, signed comparisons,
arithmetic right shifts, multiply/ASL/SWAP truncation, and memory byte accesses
to the high byte of big-endian word fields. In particular, the altitude clamp
updates only the high word of the position longword, leaving its fractional
low word intact. Signed overflow and signed left shifts are avoided in C.

The original RNG is five overlapping state bytes at game offsets `0x53ea2`
through `0x53ea6`. Audio and input must advance this shared state at their
original call sites. A separate subsystem RNG changes future game behavior.

## Execution verification

`tests/compare_68k_physics.py` parses the supplied embedded six-segment HUNK,
applies its original relocation tables into an isolated Musashi 68000 address
space, finds each routine by a unique relocated instruction signature, and
calls it directly. It does not boot the full game or initialize Amiga hardware.
Each call has a cycle limit and must return through the designated end trap.

The script compares native results against **execution of recovered binary
instructions**, not a second copy of the C formulas. It embeds no game code.
The optional test dependency, `machine68k==0.5.1`, was installed into a separate
WSL virtual environment at `/home/jsopanen/.cache/amigarom/scr-oracle-venv`.

Passed checks:

- 1,000 cases for each of fourteen physics operations. After each call all 408,540
  state bytes are compared, including scratch state and preserved bytes.
- 1,000 consecutive original/native shared RNG calls, including returned words
  and all state bytes.
- Every 16-bit sine input and every 16-bit cosine input: 131,072 comparisons.
- Total: **146,072** original-CPU/native comparisons.
- Separate native tests cover 20,000 fixed-point integration vectors using a
  signed 64-bit floor-division reference, word wrap, high-word-only clamp,
  damping branches, synthetic trig boundaries and the overlapping RNG seed.
- Native tests run under strict warnings, AddressSanitizer and UBSan.

Full provenance, native-library hash and relocated routine addresses are in
`analysis/rea/stuntcarracer-physics-cpu-comparison.json`.

Reproduce from the repository root in Linux/WSL:

```sh
gcc -std=c11 -O2 -fPIC -shared -Wall -Wextra -Wpedantic -Wconversion -Werror \
  ports/stuntcarracer/src/scr_physics.c -o private/scr-physics-native.so
python ports/stuntcarracer/tests/compare_68k_physics.py \
  private/stuntcarracer-unleashed/embedded-game.hunk \
  private/stuntcarracer-unleashed/game-data-native.bin \
  private/scr-physics-native.so --cases 1000 --trig \
  --output analysis/rea/stuntcarracer-physics-cpu-comparison.json
```

The binary is PAL, so original-CPU checks validate timestep 39. Native tests
also exercise timestep 34; no supplied NTSC binary has been executed for that
mode. Isolated original calls start with general registers zero, matching the
translated entry contracts for otherwise implicit register state. No claim is
made about arbitrary uninitialized register entry or an entire gameplay trace.

## Remaining simulation work

These individual entries are now composed with translated track/contact and
dynamics in `scr_simulation_physics`, covering complete `updateGamePhysics`.
Read `SIMULATION.md` for full-call CPU comparisons and `LOOP.md` for the practice
prototype's remaining race/menu limitations. The separate
[SDK report](../../../analysis/STUNTCARRACER-MACPPC-SDK.md) records subsequent
PPC64 AROS execution of all eight tracks.
