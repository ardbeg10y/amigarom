# Pixel-dependent damage feedback and holes

`scr_damage.c` translates the recovered `StuntCarRacer.s` tag 1.1 routines. It
uses the original byte game-state layout, big-endian word fields, four planar
bitplanes, and the shared `scr_physics_random` state. It introduces no native
pointer into an original guest field.

| Original source | Native coverage |
| --- | --- |
| `updateDamageBarHUD`, lines 14998–15091 | Full target/damage loop, random vertical displacement, pixel tests, three pixel writes, force escalation and wreck transition |
| `testPixelAtLocation` / `setPixelColor` / `plotPixel`, lines 15102 / 15153 / 15200 | Equivalent bitplane reads/writes; no executable jump-table mutation |
| `initiateCarWreck`, line 7756 onward | Full state transition and message parameter writes reached by damage feedback |
| `renderExistingHole`, `renderNewHole`, `renderUndamagedSegment`, lines 9683–9720 | Original object choice, alternating sprite alignment, parameter position write and masked pixels through `scr_overlay_draw_masked` |
| `renderAllDamage`, line 9720 onward | Descending ten-slot iteration with original signed comparison |
| `updateDamageAndTimers`, line 7259 onward | Integration checked through `scr_race_damage_rendered`; that module owns the timer and audio request branches |

The bar reads pixels from `first` and draws to both `first` and `mirror`, as the
source does. Each supplied frame needs 32,000 bytes. A host maintaining only one
persistent cockpit frame may pass `NULL` or `first` as `mirror`; a distinct mirror
is required to reproduce the source's two complete buffers. Pixel feedback must
run immediately after force averaging and before later damage branches. Use
`scr_race_damage_rendered` with a callback invoking `scr_damage_update`; applying
a deferred feedback event after the damage job changes source ordering.

`scr_damage_report` exposes iteration, RNG and pixel-write counts, wreck requests
and the original final `plotPixelOffset` control word. That word originally
resides in code/BSS, outside the game-data block, and is represented as data here.
`scr_damage_hole` takes an explicit kind and a slot from 0 through 9;
`scr_damage_all_holes` initializes all ten visible sections. Hole helpers retain
the original graphics-parameter position writes.

Initial recovered `damageBarVerticalOffset` and color bytes at `0x57baa` are
`4,11`. The feedback routine expects valid vertical positions 2 through 7. The
native code rejects an out-of-frame position or insufficient buffer capacity;
it does not emulate a source out-of-bounds write. An invalid state may already
have changed its damage byte before that defensive rejection.

Validation uses the supplied HUNK relocated under machine68k 0.5.1/Musashi
M68000 and the actual recovered graphics decompression/cache initialization.
`tests/compare_68k_damage.py` passed 1,000 cases each for the bar, existing hole,
new hole, undamaged section and all holes, without any leaf stubs. An additional
1,000 complete damage/timer cases passed with the source audio playback leaf
alone replaced by a RAM-only RTS; all ordered sample identifiers were checked.
Every case compares all 408,540 game-data bytes and both complete 32,000-byte
frames. The combined 6,000 cases covered 48,646 shared RNG calls, 119 wreck
requests and 333 ordered sample requests. Zero, set and randomized input pixels,
all hole positions, random seed bytes and timer/force combinations are included.
Evidence and artifact hashes are in
`analysis/rea/stuntcarracer-damage-cpu-comparison.json`.

The standalone C unit test covers known pixel positions/colors, both-buffer
writes, a single-frame host, no-op updates, shared RNG progression, escalation to
wreck, existing blink suppression and argument boundaries. It passes strict
C11 GCC warnings and AddressSanitizer/UndefinedBehaviorSanitizer. Example WSL
commands from the repository root:

```sh
gcc -std=c11 -Wall -Wextra -Wpedantic -Wconversion -Werror \
  -fsanitize=address,undefined -Iports/stuntcarracer/src \
  ports/stuntcarracer/tests/test_damage.c \
  ports/stuntcarracer/src/{scr_damage,scr_physics,scr_overlay,scr_render,scr_data}.c \
  -o /tmp/scr-test-damage
/tmp/scr-test-damage
```

These are native host and recovered PAL 68000 comparisons. They do not establish
AROS/PPC64 execution, an NTSC executable comparison, or full gameplay coverage.
Audio hardware playback is validated by its separate backend work.
