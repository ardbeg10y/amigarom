# Recovered gameplay scene composition

`scr_sourceframe` translates `processGameFrame .continueSetup` through the
return of `renderTrackNear` (source 13829–13898, tag1.1). It composes the
original segment geometry, visibility scans, initial barrier posts, three
near-segment edge groups, far-coordinate projection, and far-edge queue.
The draw stage uses the original horizon/mountains, far/near ordering,
track surfaces, barriers, road edges, side panels, and opponent rendering.
It shares the original bounded mutable edge pool across those stages.
It does not use the partial native mesh painter.

The caller initializes an expanded track and original camera/contact state,
loads the mountain tables, and generates `scr_farview` geometry. Source
startup visibility flags and drawbridge profile/record updates belong to
the caller. `scr_visibility_prepare` performs original frame preparation;
`scr_sourceframe_produce` begins at `.continueSetup`.
`scr_sourceframe_draw` saves/restores the queue offset around background
drawing, dispatches real drawing leaves, and synchronizes native handles
with the original game-state fields. `scr_sourceframe_render` combines
the latter two calls.

`compare_68k_sourceframe.py` executes the supplied recovered 68000 binary
from address `0x1cce8`. Traps stop execution at declared end boundaries
`0x1cdfe` (producer) and `0x1ce42` (scene). No called projection,
visibility, drawing, horizon, mountain, or opponent leaf is stubbed.
Fixtures are identical prepared native spawn state supplied to both
implementations; this test does not claim to replay original startup.

The deterministic run passes 512 complete calls: 256 producer comparisons
and 256 complete scene comparisons. The first eight cases cover actual
spawn states for all eight tracks; later cases vary yaw, pitch and roll,
with 83 original opponent-render invocations. Producer assertions compare
every game byte, the full queue, used edge bytes, and render metadata.
Scene assertions compare all 32,000 planar bytes, the full queue, and
used edge bytes/high water. The same 512 calls pass ASan and UBSan.
Reports are `analysis/rea/stuntcarracer-sourceframe-cpu-comparison.json`
and `stuntcarracer-sourceframe-sanitized-comparison.json`.

Final scene game scratch is audited but not asserted byte-for-byte: the
native polygon implementation uses local sort/active-edge storage instead
of original guest scratch pointers and mask temporaries. The report lists
the differing scratch offsets; producer game state is fully asserted.
Networking is explicitly rejected by this API. Opponent AI preparation,
collision, cockpit/UI tail, menus, saves and platform presentation are
outside this scene boundary. These host comparisons do not establish
AROS PPC64 execution or a finished platform port.
