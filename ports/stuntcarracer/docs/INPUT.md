# Input translation coverage

The implementation is a portable C translation of these routines from
`private/stuntcarracer-source/StuntCarRacer.s`, tag `1.1`, commit
`290ddb0c71ad47485a5ab678156ec87cf68b2121`:

| Assembly routine | Source line | Native API |
| --- | --- | --- |
| `ciaAInterrupt` keyboard branch | 333 | `scr_input_rawkey`, `scr_input_serial_key`, trainer action helper |
| `readJoystickState` | 673 | `scr_input_decode_joystick`, `scr_input_set_joystick` |
| `scanForInput` | 3146 | `scr_input_scan` |
| `processDirectionalInput` | 3214 | `scr_input_directional` |
| `processPlayerInput` through gas output writes | 6776 | `scr_input_process_player` |
| `readControllerInput` local input branch | 9874 | `scr_input_read_local` |
| `checkKeyPressed` | 10386 | Internal exact `0xb3` keyboard-state comparisons |

The joystick state retains the original active-low format, with bits 0/1/2/3/4
for up/down/left/right/fire and bits 5–7 high. Target drivers can provide
active-high pressed bits through `scr_input_set_joystick`. The raw hardware
sample helper reproduces JOY1DAT XOR quadrature decoding and CIAA bit-7 fire;
it does not read memory-mapped registers.

AROS rawkey events can be passed to `scr_input_rawkey` unchanged when their
codes follow the Amiga rawkey convention. Press stores `0xb3`; release clears
the indexed byte. The source ignores raw codes `0xf0`–`0xff`, which is preserved
even though it leaves hypothetical keys `0x70`–`0x7f` latched on such releases.
F6/Help presses return trainer actions rather than becoming normal key presses.
`scr_input_apply_trainer` preserves the fuel refill, bit-0 toggle of the 32-bit
boost flag and lap-counter write in the original handlers. Its small state
structure must be synchronized with the game's actual state by the caller.

Control bindings retain their original five-element order; the assembly's
nontrivial bit remapping and priority over joystick input are preserved. When
bindings produce no input, the obfuscation index advances with byte wrap,
joystick state is used, and Return acts as fire unless the display-update flag
is negative. All invalid binding indices are rejected before changing state.

`scr_input_process_player` translates the original narrow writes exactly,
including sticky acceleration, simultaneous-direction priority and the speed
gate on byte values `0x78`–`0x7f`. One unusual source behavior is deliberately
retained: a nonzero race-start timer is copied to steering direction when
wheel movement is active, rather than replacing it with neutral steering.
The original `updateTurboBoostSystem` call at the end is not part of this
function and must run after these writes in the caller's gameplay update.
`local_velocity_z` represents the byte at the original big-endian
`carLocalVelocityZ` symbol (`gameData+0xd630`), hence the high byte when binding
it to the native signed 16-bit velocity rather than the low byte of a C cast.

Menu scanning consumes the highest-numbered pressed non-shift rawkey and uses
the caller-provided uppercase/lowercase data tables. Joystick events are not
consumed; they retain the original up/down/left/right/fire priority. The original
busy-wait loops are not carried over; the event loop can call scanning once per
frame without blocking the host UI.

Missing integration: real AROS window/input event acquisition and cleanup,
game-memory/state binding, caller-owned random-generator advancement,
`updateTurboBoostSystem`, network input synchronization and input polling
timing. No target SDK or hardware driver is faked here. Keyboard rawcodes and
event lifetime must still be verified against the actual AROS PPC64 backend.

Tests cover all 32 joystick direction/fire combinations, irrelevant hardware
bits, all rawkey press/release codes and serial inversions, all 32 custom-key
combinations against all 32 joystick combinations, Return and invalid-binding
branches, all 256 velocity bytes, steering/throttle gates and menu priority.
Those synthetic checks cover source semantics. The separate original-CPU
comparison below now validates two additional execution scopes.

## Original 68000 execution comparison

`tests/compare_68k_input.py` reuses the six-segment HUNK loader and relocation
constants from `compare_68k_physics.py`. It runs the recovered supplied binary
under machine68k 0.5.1 / Musashi and calls an unsanitized host shared library
compiled from `scr_input.c` through ctypes. No executable bytes are bundled in
the script.

Completed comparisons:

- **131,072 joystick calls:** all 65,536 JOY1DAT words with CIAA fire pressed
  and released. The native active-low joystick byte matches the original
  `readJoystickState` output every time. The comparison also verifies that the
  original routine clears bit 7 of the emulated CIAA data-direction register.
- **9,817 player-input segment calls:** all 32 controller flag combinations
  against all 256 velocity bytes, 625 edge combinations for wheel movement,
  countdown, wreck and sticky acceleration, and 1,000 deterministic random
  states. All 408,540 game-state bytes match after each translated segment.

The emulator uses 16 MiB of ordinary test RAM, including addresses `0xdff00c`
(JOY1DAT), `0xbfe001` (CIAA port A) and `0xbfe201` (CIAA DDRA). These are not
mapped physical registers and no host input devices are opened. The native
joystick decoder intentionally returns the sample conversion without an actual
hardware data-direction write; the real AROS backend obtains input through OS
events.

The player comparison explicitly starts at the first steering-state load after
the original `readControllerInput` call. A test trap replaces only the first
word of the trailing `updateTurboBoostSystem` JSR **inside emulator RAM**, so
execution stops immediately before that call. The instructions within the
compared segment are unchanged, and the original input files are unchanged.
Controller polling, RNG effects, network synchronization and turbo processing
are excluded from this segment. Rawkey handling and menu scanning remain
covered by synthetic/source-semantics tests, not this CPU comparison.

Reproduction in the existing Ubuntu WSL environment:

```sh
gcc -std=c11 -O2 -fPIC -shared \
  -Wall -Wextra -Wpedantic -Wconversion -Werror \
  -I ports/stuntcarracer/src ports/stuntcarracer/src/scr_input.c \
  -o /home/jsopanen/.cache/amigarom/libscr-input-oracle.so
/home/jsopanen/.cache/amigarom/scr-oracle-venv/bin/python \
  ports/stuntcarracer/tests/compare_68k_input.py \
  private/stuntcarracer-unleashed/embedded-game.hunk \
  private/stuntcarracer-unleashed/game-data-native.bin \
  /home/jsopanen/.cache/amigarom/libscr-input-oracle.so \
  --cases 1000 --output analysis/rea/stuntcarracer-input-cpu-comparison.json
```

The saved report records the input HUNK/game-data/native-library hashes,
relocated routine and stop addresses, RAM-only boundary patch and case counts.
These 140,889 successful comparisons establish the stated isolated 68000
routine behavior. They do not establish complete gameplay, native AROS runtime
behavior, or PPC64 execution.
