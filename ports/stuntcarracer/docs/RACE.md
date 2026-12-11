# Once-per-display race state

`scr_race.c` translates the original PAL/NTSC timer configuration and race-state
jobs from Vesuri's tag `1.1`, commit
`290ddb0c71ad47485a5ab678156ec87cf68b2121`. It uses the original writable byte
layout and explicit BCD/byte/word operations. No original code or data is bundled.

## Integration

Initialize `scr_race` against the same game-data buffer as physics and controls.
Call `scr_race_damage_rendered` then `scr_race_frame` **once per displayed frame**, after
the original catch-up simulation steps, matching the source `mainGameLoop`.
These jobs are not called once per physics substep. Set the original
`framesSinceCopperlistUpdate` byte at `0xd4a9` before calling them.

Each operation resets its supplied `scr_race_events` buffer. Consume or copy
the damage events before reusing that buffer for the frame job. Events preserve
call order and expose semantic D0/D1/D2 call arguments. They snapshot horizontal
and Y offsets, cursor column/row, transparency, rendering index and text-control
state at emission, so consumers do not read the job's final temporary fields.
Replay ordered text commands as a stream: snapshots do not pretend that prior
queued font commands already executed inside this state-calculation module.

Implemented public operations:

| API | Original scope |
| --- | --- |
| `scr_race_frame` | Full `updateFrameThrottlingAndTimers` call sequence |
| `scr_race_update_lap` | `updateLapTimer`, including elapsed-frame BCD loop |
| `scr_race_increment_timer` | `incrementLapTimeBCD` |
| `scr_race_check_lap` | `checkLapCompletion`, records and lap-slot reset |
| `scr_race_check_completion` | `checkRaceCompletion` and message parameters |
| `scr_race_blink` | `updateBlinkCountdownTimer` |
| `scr_race_damage` | Event-only damage job, with an explicit pixel-feedback boundary |
| `scr_race_damage_rendered` | Damage job with a synchronous pixel/RNG callback before subsequent decisions |

`scr_race_frame` includes throttle accumulator/carry, global frame count,
lap-display expiry, opponent/player timer gates, saving the current lap buffer,
lap crossing detection, record comparisons/copies, accumulated BCD lap times,
menu-name record copies, race completion, message state and the source's
conditional **double** blink-timer update. Network-state bytes are interpreted
as supplied; this job does not implement transport or network synchronization.

Throttle timing is `238/6 = 39` for PAL and `238/7 = 34` for NTSC. The lap-timer
delta loop preserves ABCD's extend carry between repeated additions, then
clears extend before adding to the stored lap timer. For example, nine elapsed
frames produce delta `0x27`, rather than simplifying the original instruction
sequence to decimal multiplication. Minutes retain the source saturation/wrap
behavior and HUD-refresh gates.

Record helpers preserve the original 24-slot minute/second/subsecond arrays,
strictly-better comparison semantics, best-holder bytes, player cumulative
times and menu-name updates. Current/opponent player identifiers used in record
updates must be in `0..11`; unsafe identifiers are rejected instead of indexing
outside the original record slots. Errors can leave partial state writes;
initialize/reload a valid game state before retrying malformed input.

## Graphics, audio and damage boundaries

Ordered commands report raw character/digit arguments, lap-time display calls,
car-icon object/position values, message mode/index, hole index and sample
number. The module performs source state calculations but does not itself draw
font, car or hole pixels or submit audio-device requests. Sample 4 volume is
written at `0xd015` (the low byte of the source volume word at `0xd014`); the
audio consumer should bind that updated value before playing the sample.

`SCR_RACE_GAP_FONT_PIXELS` marks font/icon drawing events. The separate native
HUD/rendering layer must consume them. Font scratch changes are outside this
module's CPU-comparison boundary until that renderer is integrated.

**`updateDamageBarHUD` is not merely presentation.** It queries pixels, advances
the shared RNG, adjusts accumulated damage and may initiate a wreck. This
feedback algorithm is now translated in [DAMAGE.md](DAMAGE.md). The practice
loop uses `scr_race_damage_rendered`, invoking that implementation synchronously
before subsequent cooldown/hole/audio decisions. The combined rendered job
passes its own complete-state/both-frame comparison. The earlier event-only
`scr_race_damage` API deliberately still emits `SCR_RACE_DAMAGE_FEEDBACK` and
marks `SCR_RACE_GAP_DAMAGE_PIXEL_FEEDBACK` when no renderer callback is supplied;
those callers must not treat a deferred command as completed logic.

The creaking cooldown is decremented by the original vertical-blank handler,
not by this once-per-display job. The host timing layer must deliver that
counter update at VBlank cadence separately. The complete original interrupt
handler, swap/pause/restart/exit flow, bridge animation and speedometer drawing
are outside this module.

## Source references

- `mainGameLoop`: 6526; job ordering after the catch-up loop.
- `updateFrameThrottlingAndTimers`: 6938.
- `compareAndCopyPlayerStats`: 7010; `handleLapCompletionTiming`: 7038.
- `checkLapCompletion`: 7050; `checkRaceCompletion`: 7129.
- `updateLapTimer`: 7210; `incrementLapTimeBCD`: 7221.
- `updateDamageAndTimers`: 7259; `setMessageParameters`: 7593.
- `addLapTimesBCD`: 8016; `updateRaceRecords`: 8252.
- `updateOpponentLapTime`: 10793.
- `updateDamageBarHUD`: 14998; the explicitly unresolved pixel/RNG feedback.

## Validation

`test_race.c` passed strict Windows x64 GCC and Linux GCC with address and
undefined-behavior sanitizers. It checks throttle carry, lap display countdown,
BCD second/minute rollover and saturation, carry-sensitive elapsed deltas,
crossing/reset behavior, race outcome/message fields, blink gates, impact/hole
timers, ordered sample events, snapshots and damage-gap reporting.

**14,000 recovered-original-68000/native comparisons passed**, 2,000 cases each
for frame, lap timer, BCD increment, damage/timer job, blink, lap crossing and
race completion. Every case compares all 408,540 game-state bytes.

`compare_68k_race.py` loads the supplied executable under machine68k 0.5.1 /
Musashi and substitutes RTS only at eight explicit emulator-RAM boundaries:
lap-time display, car-icon draw, digit advance, existing/new hole draw, the
pixel-feedback damage HUD, character renderer and sample playback. The original
input files are unchanged. The report records those addresses and hashes at
`analysis/rea/stuntcarracer-race-cpu-comparison.json`.

This comparison validates state calculations with those declared boundaries.
It does not establish pixel-dependent damage, font scratch/pixels, actual sample
playback, complete gameplay, NTSC binary execution or native AROS/PPC64 behavior.

```sh
gcc -std=c11 -O2 -fPIC -shared -Wall -Wextra -Wpedantic -Wconversion -Werror \
  -I ports/stuntcarracer/src ports/stuntcarracer/src/scr_race.c \
  -o /home/jsopanen/.cache/amigarom/libscr-race-oracle.so
/home/jsopanen/.cache/amigarom/scr-oracle-venv/bin/python \
  ports/stuntcarracer/tests/compare_68k_race.py \
  private/stuntcarracer-unleashed/embedded-game.hunk \
  private/stuntcarracer-unleashed/game-data-native.bin \
  /home/jsopanen/.cache/amigarom/libscr-race-oracle.so \
  --cases 2000 --output analysis/rea/stuntcarracer-race-cpu-comparison.json
```
