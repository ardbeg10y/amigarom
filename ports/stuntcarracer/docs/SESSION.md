# Native local race and menu session

`scr_session` composes translated menu, league, opponent, race and record modules.
The host supplies rawkey edges, elapsed simulation ticks and presentation. No
original blocking menu/input loop or platform interrupt is executed.

The local path is game mode → name → main menu → season → matchup → rotating
track preview → racing → finish confirmation → results → standings. Nonhuman
pairings are resolved by original league logic. Season end applies original
promotion/relegation and Super League rules. Promotion artwork is gated by source
flag `0x4acf6`. Replay restores the original 27-byte preseason career checkpoint
before clearing season tables. Escape from matchup/preview returns to main with
the unresolved season available to resume.

Practice also enters preview. It uses isolated state; returning preserves career
and saved records, matching the source bypass of `transferLapRecords`. An explicit
CLI track is a direct-practice shortcut. Preview owns a private copy, so rotating
it cannot consume career RNG or alter the race.

Competitive construction preserves career with the source narrow state clear,
expands the track before loading fuel metadata and initializes opponent coordinates
before player spawn. Original assets have a separate immutable copy: gameplay
suspension changes graphics dimensions, which must not become next-race cache
sizes. Race completion commits state/RNG/records before league scoring. Aborting
uses the original loss/opponent-fastest-lap outcome `0xc0`.

Keys/timer calls queue transitions. The AROS host closes AHI before
`scr_session_commit` can destroy the mixer-owning gameplay loop. It clears held
input and rebases EClock to exclude loading/menu time. AHI opens only on driving.

Save/export is allowed only for unresolved menu/matchup state without a live
loop or pending transition, preventing duplicate scoring after load. Import
validates the complete container before changing state. See [SAVE.md](SAVE.md).

Tests cover a full season with multiple races, real AI movement after the original
countdown, results/standings/replay, transactional import and file replacement.
The separate natural-race test supplies no driving input, trainer, forced finish
or modified bytes: AI completes the race and normal Space confirms results.
Source lap counter 1 marks the starting line; 1→4 represents three race-lap
intervals. This is integrated native behavior, not a whole-race original CPU trace.
