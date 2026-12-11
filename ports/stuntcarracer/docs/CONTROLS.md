# Controller-to-game state and turbo boost

`scr_controls.c` completes the state-calculation continuation after the input
module's `processPlayerInput` translation. Its reference is
`StuntCarRacer.s`, tag `1.1`, commit
`290ddb0c71ad47485a5ab678156ec87cf68b2121`.

## Implemented operations

- `scr_controls_player(game, size, flags, infinite_boost, events)` writes the
  resolved controller flags, binds the exact original bytes to
  `scr_input_process_player`, writes its output bytes back, and executes
  `updateTurboBoostSystem`. The local Z velocity input is the original high
  byte at `gameData+0xd630`, preserving the verified input function's contract.
- `scr_controls_turbo` translates `updateTurboBoostSystem` at source line 9654.
  Race-active/wreck/input/fuel gates, signed byte timer tests, negative-frame-
  throttle behavior and the wrapping `ASL.W gasOutputAccumulatorValue` are
  preserved. That word comprises the accumulator byte followed by intensity;
  shifting the two independently would produce a different result.
- `scr_controls_fuel` translates the arithmetic portion of
  `updateBoostFuelDisplay` at line 9625, including ABCD with cleared extend,
  the unsigned maximum-fuel comparison and the 32-bit infinite-boost gate.
  ABCD decimal adjustment is preserved even for invalid BCD byte patterns.
  Fuel `0x01` becomes zero on the consuming tick, but that same tick still
  activates boost and doubles gas, exactly as the source orders its actions.
- `scr_controls_poll` provides a local game-memory bridge for
  `readControllerInput` at line 9874. It advances the shared original RNG once,
  uses the five original binding bytes at `0x5143a`, copies keyboard/joystick
  samples into their original game-state fields, binds the cipher index at
  `0x52586`, then processes player input and turbo. Keyboard is sourced from
  the native `scr_input` object, while the game byte is authoritative for the
  cipher index. Network mode is explicitly rejected; synchronization is not
  simulated or silently omitted.

The routines require the original writable game-data image and retain no
caller pointers. Serialized state is accessed as bytes or explicit big-endian
words; the infinite-boost flag is a separate native `uint32_t` argument rather
than a native address encoded into an original hook field. Invalid buffers and
binding indices are rejected. Host input acquisition remains the platform
backend's responsibility.

## Explicit HUD boundary

The original `updateBoostFuelDisplay` calls `renderCharacter` with values
`0x1f`, `0x09`, `0x16`, then `renderDigitAndAdvance` for the fuel's two nibbles
with horizontal/Y offsets 4/2. This module emits those exact call arguments in
`scr_controls_events` instead of invoking the 68k font renderer. It restores
the original final horizontal/Y offset bytes to zero.

When `redraw_fuel` is set, the caller must redraw the HUD using `fuel_bcd`,
`hud_controls`, `hud_digits`, and the declared offsets. Those events are an
intentional native graphics integration boundary. They do not reproduce the
font renderer's pixels, temporary scratch fields, cursor changes or other
rendering side effects. The event does not imply that a complete original HUD
renderer has been ported. No audio call is present in these two source routines.

## Validation

`test_controls.c` passed Windows x64 strict GCC and Linux GCC with address and
undefined-behavior sanitizers. It covers decimal fuel arithmetic, wrap/cap and
infinite-boost cases, the final-fuel consuming tick, throttle/timer gating, the
combined gas word, original input-byte binding, keyboard/cipher mirroring,
shared RNG advancement and explicit rejection of network mode.

`compare_68k_controls.py` executes the supplied recovered PAL executable under
machine68k 0.5.1 / Musashi 68000. It replaces the first word of the two font
rendering callees with RTS **only in emulator RAM**, establishing the explicit
HUD boundary above. The original executable files remain unchanged.

**78,824 original-CPU/native comparisons passed:**

| Scope | Cases |
| --- | --- |
| ABCD/fuel arithmetic, all 256 fuel bytes × 256 delta bytes | 65,536 |
| Additional maximum-fuel/infinite-boost cases | 1,000 |
| Turbo gates, timer, fuel and combined gas word | 8,192 |
| Player steering/throttle segment followed by turbo | 4,096 |

All 408,540 game-state bytes match after each call with the two graphics
callees explicitly stubbed. Declared HUD event arguments are also checked.
The player comparison starts immediately after `readControllerInput`; the
local polling/RNG bridge is covered separately by source-semantics tests.

The report at `analysis/rea/stuntcarracer-controls-cpu-comparison.json` records
input/native-library hashes, relocated routine addresses, font stub addresses,
case counts and limitations. It does not claim complete gameplay, font-renderer
equivalence, AROS execution or PPC64 execution.

Reproduction in the existing Ubuntu WSL environment:

```sh
gcc -std=c11 -O2 -fPIC -shared -Wall -Wextra -Wpedantic -Wconversion -Werror \
  -I ports/stuntcarracer/src ports/stuntcarracer/src/scr_controls.c \
  ports/stuntcarracer/src/scr_input.c ports/stuntcarracer/src/scr_physics.c \
  -o /home/jsopanen/.cache/amigarom/libscr-controls-oracle.so
/home/jsopanen/.cache/amigarom/scr-oracle-venv/bin/python \
  ports/stuntcarracer/tests/compare_68k_controls.py \
  private/stuntcarracer-unleashed/embedded-game.hunk \
  private/stuntcarracer-unleashed/game-data-native.bin \
  /home/jsopanen/.cache/amigarom/libscr-controls-oracle.so \
  --output analysis/rea/stuntcarracer-controls-cpu-comparison.json
```
