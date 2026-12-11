# Original local league and race progression

`scr_league.c` translates the original local pairing, race-result, points,
standings, promotion/relegation and championship data paths from Vesuri's
StuntCarRacer.s tag1.1. It operates on the original big-endian game buffer;
all stored addresses remain offsets. Blocking graphics, native storage,
physical driving and network transport belong to the caller.

The source has four divisions of three drivers. Internal division0 is the
original Division4, with standings base9; division1/base6, division2/base3,
and division3/base0 lead toward the championship. The single local human is
source driver11. Each season has six pairings per division, using original
pairing arrays `4c4c8` and `4c4ce`; each driver participates four times. The
human therefore drives four races per six-round season. Other pairings resolve
from original AI skill/RNG logic. A race win scores2, fastest lap1; original result
flag behavior and byte wrapping are preserved, including aborted-race flags.

## API and integration

All functions return `scr_status`; network state is explicitly rejected.

1. `scr_league_new_career(game,size)` initializes a local identity league, normal
   car context, source human11, saved RNG restoration, and source table reset.
   This is a native coordinator, not a claim to execute original startup hardware.
2. `scr_league_begin_season` resets race statistics/tables/counters, sets six
   pairings and the negative competitive `selectedTrackInDivision` byte. It
   already calls `initialize_tables`; no extra table reset is required.
3. `scr_league_next_pairing(...,&pair)` configures original player1/player2 IDs,
   human11, current division and current track. Track selection follows
   `561c2[division*2+(race&1)]`. `pair.human_race` selects driving versus automatic
   resolution; `pair.opponent` is meaningful only for a human pairing.
4. Drive a human race using its configured game state. The original
   `loadPlayerConfiguration` clears only `d3f8:d6d0`, so retain all league bytes,
   names, IDs, selected track and configured track fuel. The native
   `scr_league_load_player` reproduces the narrow data path; the caller performs
   matrix, palette, audio, render-buffer and segment-flag setup and spawn.
5. `scr_league_resolve_round(game,size,outcome)` consumes original outcome flags:
   bit7 human lost the race, bit6 opponent holds fastest lap: `0` human win
   plus fastest lap, `0x40` human win, `0x80` loss plus human fastest lap,
   `0xc0` opponent wins both / abort. It runs original random skill
   setup and complete result/sorting calculations for all four divisions. Call
   it once for every round, including automatic rounds with no human driver.
6. `scr_league_advance_round(...,&complete)` advances source round/series/total
   counters. For incomplete seasons return to step3. On completion,
   `scr_league_finish_season(...,&result)` copies sorted standings, exchanges
   promoted/relegated drivers between divisions, finds the human's new division,
   and handles championship entry to the second/super car context. Its native
   result supplies previous/next division, winner, relegated and championship
   flags for rendering. Show standings before starting another season.

The pure source jobs are independently callable: `initialize_tables`,
`game_configuration`, `configure_players`, `handicap`, `sort` and
`random_results`. Source display data remains at the original offsets:

| Data | Offset |
| --- | --- |
| Standings driver order | e2c2[12] |
| Current division, hole position, car context | e2ce, e2cf, e2d0 |
| Wins, fastest-lap credits, participation counts | e2de[12], e2ea[12], e2f6[12] |
| Ranking points, sorted driver order | e302[12], e30e[12] |
| Player1, player2, opponent IDs | e327, e328, e329 |
| Current track, race number | e333, e335 |
| Source human/current player ID | 50479 |
| Race outcome flags | d4b4 |

`load_player` executes `clearGameDataSlot(humanID+12)`: that source leaf writes
zero to all three time/stat bytes, even for slots12..15. The separate
`gameStateTransition` loop initializes minute bytes9 for slots below16;
`begin_season` reproduces that different initialization.

The recovered assembly label `playerSecondPlaceFinishes` for e2ea is
misleading: the completion code sets outcome bit6 from the fastest-lap owner,
and the same driver can receive both win and one-point credit. The original
standings text labels this statistic as laps, not second place.

## Native storage boundary

`export_state` and transactional `import_state` copy the original logical
27-byte season range `e2b6:e2d1`. Import validates the complete standings
permutation, division, hole position and normal/super context before writing.
This payload is **not the original obfuscated WHDLoad save-file format**.
The caller must supply its native container framing, version and integrity
checks. Names, lap/race records and runtime/RNG persistence are separate
caller data; this module does not silently claim they fit in those27 bytes.
Original obfuscation and original disk-file compatibility remain unimplemented.

## Validation

[The CPU report](../../../analysis/rea/stuntcarracer-league-cpu-comparison.json)
records8,000 passing original M68000/native comparisons:1,000 each for table
initialization, configuration, pairing, handicapping, sorting, complete random
results, season promotion and player loading. Every comparison checks all
408,540 game bytes. Real original pairing/configuration/RNG/score/sort/swap
callees execute; none of those bodies is substituted.

Season promotion replaces only the named text/cursor UI leaves with RTS in
private emulator RAM. Its graphics and those leaves' scratch writes are not
part of the claim. `load_player` runs the complete original clear-slot and RNG
restore bodies, stubs only matrices/audio, then stops at `loadPaletteColors`
before palette/CIA/segment-flag initialization. The original BSS line buffer is
cleared in private emulator memory; only game-data bytes are compared, not that
BSS storage. All twelve possible human IDs, both car contexts and varied track
fuel values are exercised. Native helper boundaries are explicit, not fake
hardware implementations.

The strict GCC15 ASan/UBSan native test runs four complete winning seasons:
24 rounds,16 human races, four participation counts for each of12 drivers per
season, promotion through all divisions and entry to super-league context11.
It checks load-player career preservation and transactional rejection of
malformed state. [Native test receipt](../../../analysis/rea/stuntcarracer-league-native-tests.json).

Reproduce with the existing WSL oracle environment and a shared library of
`scr_league.c` plus `scr_physics.c`:

```sh
/home/jsopanen/.cache/amigarom/scr-oracle-venv/bin/python \
  ports/stuntcarracer/tests/compare_68k_league.py \
  private/stuntcarracer-unleashed/embedded-game.hunk \
  private/stuntcarracer-unleashed/game-data-native.bin /path/to/libleague.so \
  --cases 1000 --output analysis/rea/stuntcarracer-league-cpu-comparison.json
```

These are bounded source/CPU and native coordinator checks. They are not a
whole original interactive race/menu trace, network validation, original save
compatibility, audible output or physical G5 validation. PPC64 application
integration and runtime checks belong to the root build.
