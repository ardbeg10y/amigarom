# Audio translation coverage

Source baseline: `Vesuri/stuntcarracer` tag `1.1`, commit
`290ddb0c71ad47485a5ab678156ec87cf68b2121`. Original game: Geoff Crammond /
Microstyle. Source remains under the workspace's ignored `private/` directory.

Implemented source operations in `src/scr_audio.c`:

| Operation | Source reference | Behavior retained |
| --- | --- | --- |
| Sample relocation/copy | `StuntCarRacer.s:139`, `begin` | Original addresses are read as offsets from `0xe700`; 46,482 bytes are copied from the first sample address |
| Signed conversion | `:225`, `eorSamplesLoop` | XOR every copied byte with `0x80` |
| Engine levels | `:639`, `generateEngineSamples` | Copy every second byte seven times; round each destination endpoint down to an even address while preserving the original count progression |
| Sample parameters | `:600`, `playSample` | Eight 16-byte descriptors, word DMA lengths, period, volume and channel selection |
| Engine pitch delta | `:4919`, `updateEngineAudioPitch` | Word wrapping, high/low byte writes, contact/noncontact negative slew floors and noise reset |
| Engine period/bank | `:10715`, `verticalBlank` | Signed accumulator handling, quotient, period clamps, noise byte OR and level selection |

The eight generated levels have lengths in words:
`1586, 793, 396, 198, 99, 49, 24, 12`. Their byte lengths deliberately differ
from rounding every intermediate copy count: odd tails are overwritten by the
next level just as in the original. The VBlank selector uses levels 0–6;
level 7 is generated because the source generates it.

`scr_audio_update_engine_delta` translates the delta/noise outputs only. The
original routine also advances the shared game RNG before discarding its value
and clearing the noise flag. The caller must preserve that RNG advance in a
complete gameplay translation. It is not silently simulated by a private RNG.

The PCM presentation layer is new host code. It mixes four channels using
integer Q32 source positions, a caller-selected audio clock, hardware-style
period and 0–64 volume inputs, nearest-neighbor sampling, gain 4 and signed
16-bit clipping. Its output is mono. Engine data/period changes are applied
immediately when the host calls `scr_audio_select_engine`; the source updates
Paula reload registers and adopts them on a later DMA boundary. The mixer does
not claim cycle-exact DMA/interrupt timing, analog filtering, stereo hard-pan,
anti-aliasing or sound-event scheduling equivalence.

`scr_audio_play` starts effects as one-shot transfers and sample 7 as a looping
engine. The game still has to call play/stop when its translated events occur.
The caller may change the sample descriptor's period/volume before playback,
matching dynamic grind/impact parameters. `scr_audio_select_engine` changes an
existing channel 0; it does not start a stopped channel by itself.

Validation completed:

- Windows x64 MinGW and Linux x86-64 GCC with strict warnings treated as errors.
- Linux AddressSanitizer and UndefinedBehaviorSanitizer pass.
- Exact signed conversion and every effective engine-level byte checked with
  synthetic samples, including odd count/alignment behavior.
- Engine pitch selector checked across all 65,536 accumulator words, plus
  wrapping delta, exit-stop and noise cases.
- Directed engine delta cases cover positive limiting, both negative slew
  floors, preserved residual byte and absolute local velocity.
- PCM tests cover signed byte endpoints, one-shot end, looping, simultaneous
  clipping, stop, malformed periods and invalid descriptors.
- The recovered real game data parses all eight descriptors and renders 1,024
  PCM frames from every sample under the sanitizer build. That proves bounded
  native sample consumption, not original-game auditory equivalence.

Standalone build command:

```sh
gcc -std=c11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
  -Wall -Wextra -Wpedantic -Wconversion -Werror -I ports/stuntcarracer/src \
  ports/stuntcarracer/src/scr_audio.c ports/stuntcarracer/tests/test_audio.c \
  -o private/scr-audio-test
private/scr-audio-test private/stuntcarracer-unleashed/game-data-native.bin
```

The optional argument reads a caller-supplied recovered game-data file.
Without an argument, tests use only synthetic data. No original samples are
embedded in the implementation or test sources.

## Comparison with the supplied 68000 binary

`tests/compare_68k_audio.py` reuses the verified six-HUNK relocation loader in
`compare_68k_physics.py` and executes the **supplied recovered executable's
instructions** using machine68k 0.5.1 / Musashi 68000. It discovers the actual
relocated source, output and parameter-table operands in the routine prologue;
it does not assume native host addresses for guest sample storage.

The completed run used 5,000 deterministic cases per pitch operation:

- `generateEngineSamples`: every one of the 3,200 destination bytes matches
  the native buffer, including tail/alignment writes; all eight generated
  pointer/length descriptors and the engine descriptor's pointer/byte length
  match. The copied signed-sample bank is seeded as the routine's precondition;
  the original XOR loop itself is not executed by this comparison.
- The VBlank pitch section: 5,000 accumulator/delta/noise/exit cases match the
  native accumulator, stop decision, selected sample bank/length and period.
  This includes 1,933 stop cases. The other VBlank tasks are not executed.
- `updateEngineAudioPitch`: another 5,000 cases match the native delta and noise
  outputs, including narrow-byte write behavior. The original shared-RNG state
  changes are outside that output comparison and remain the caller's duty.

This is 10,001 isolated original-CPU routine invocations. The core comparison
is stronger than a source-derived arithmetic reference, but it is not a whole
game trace. The CPU harness maps custom-register addresses as ordinary memory
to capture writes; it does not emulate Paula DMA, interrupts, filtering or
device playback. It does not validate the new PCM renderer or AHI backend.

The full result and input/library hashes are saved in
`analysis/rea/stuntcarracer-audio-cpu-comparison.json`. Reproduction:

```sh
gcc -std=c11 -shared -fPIC -O2 -I ports/stuntcarracer/src \
  ports/stuntcarracer/src/scr_audio.c -o private/libscr_audio.so
python ports/stuntcarracer/tests/compare_68k_audio.py \
  private/stuntcarracer-unleashed/embedded-game.hunk \
  private/stuntcarracer-unleashed/game-data-native.bin \
  private/libscr_audio.so --cases 5000 \
  --output analysis/rea/stuntcarracer-audio-cpu-comparison.json
```

Run this with the Linux Python environment containing machine68k. All executable
and sample inputs are caller supplied and remain outside the distributable
source. No AROS/PPC64 execution is implied by this host CPU comparison.
