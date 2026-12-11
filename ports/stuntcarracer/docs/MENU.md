# Native local menus and presentation

`scr_menu.c` translates the original local menu option controller and drawing
from Vesuri tag1.1 (`290ddb0c71ad47485a5ab678156ec87cf68b2121`). It uses the
actual decoded menu/background images, palette, font, option-string tables,
row positions, cursor panels, division/track mapping, driver portraits and
result images. It is portable C11; no original address is a native pointer.

The caller owns the complete mutable decoded game buffer. The menu context
owns its 32,000-byte planar frame, 192,000-byte RGB frame, key edges and record
tables. This keeps OS input and file IO outside the original hardware polling
and busy-delay loops. Native application/session code owns gameplay, career
advancement, file operations, audio, timers and context lifetime.

## API and flow

`src/scr_menu.h` defines the complete contract:

```c
scr_menu *menu=scr_menu_create(game,SCR_DATA_SIZE,SCR_MENU_GAME_MODE,&status);
scr_menu_action action;
status=scr_menu_rawkey(menu,rawkey,ascii,&action);
/* Present scr_menu_rgb(menu); handle action.kind in the native session. */
```

`show` selects a page and redraws immediately. It clears held keys and native
notice text so a confirmation whose release went to gameplay cannot leave a
stuck menu key. `set_notice` copies at most 40 printable characters, draws a
native host-status line and can be cleared with NULL. That line is explicitly
native status, not a recovered game string.

Pages and actions:

- GAME_MODE: the original Single Player League / Multiplayer / Computer Link
  options. Single Player enters NAME; the other modes emit explicit actions.
- NAME: up to 12 original allowed name characters, no leading space, backspace,
  Enter padding; blank entry becomes Player, following the Unleashed change.
  The resulting name is stored in player11's original 16-byte slot and a
  SINGLE_PLAYER action is emitted. An explicit ASCII argument is accepted;
  zero uses the disk's uppercase rawkey table.
- MAIN: Hall of Fame, Practise, Start the Racing Season, Load/Save/Replay.
  Practise opens DIVISION then TRACK; confirming a track writes the original
  selected-division/track flags and lookup-table trackID and emits PRACTICE.
  Start the Racing Season sets the original selectedTrackInDivision high bit
  and emits START_SEASON. Career initialization/advancement is the session's
  job. MAIN's default remains Practise or Season according to that byte.
- STORAGE emits LOAD, SAVE or REPLAY actions; Cancel returns to MAIN. The
  session chooses the host file format and reports success/failure with a
  notice. These actions do not implement old WHDLoad disk access or replay.
- RECORDS displays the original Hall of Fame image/header, eight original
  track abbreviations and the two full driver/time columns.
- MATCHUP uses the original menu frame/header, race progress text, actual
  local portraits including the human driver's exact alternate-font name,
  original track name and a native fire prompt.
- RESULTS selects and decompresses the original won/lost/wreck image using
  raceOutcomeFlags/postWreckStateFlag, with its embedded palette. PROMOTION
  decodes the original promotion image.
- PREVIEW, appended after PROMOTION, owns a private original four-view track
  preview. Left/right rotates; Return/Space continues; Escape emits CANCEL.
  Its constructor and rendering never modify caller game state. See
  [PREVIEW.md](PREVIEW.md) for complete-frame original CPU checks.
- STANDINGS uses the original results heading and current three drivers'
  race counts, wins, fastest-lap credits and ranking scores. The base row is
  `divisionBaseOffsets[currentDivision]` (09,06,03,00), not division*3.
  This page currently uses a compact text layout rather than the original
  masked-portrait statistics presentation.
- MATCHUP/RESULTS/STANDINGS/PROMOTION return CONTINUE on Fire, Return or Escape
  so the session keeps control of its career stage. Other Escape actions back
  up to the preceding menu or emit EXIT at the top level.

Raw up/down clamp to the original inclusive selection range. Number keys
select without confirming; Fire/Space/Return confirms. Key releases are
accepted, repeated down events are ignored, and a fresh page resets edges.
Host OS repeats should also be rejected by the backend, as before.

## Original record tables

`set_records(menu,lap,256,race,256)` copies the two original record buffers.
Each holds two 128-byte league contexts, each with eight 16-byte records:
12 driver-name bytes, minute, BCD seconds, BCD hundredths, spare. The active
context follows currentPlayerContext. Defaults copy the genuine 16-byte
`defaultRecordTemplate`:12 dashes, minute9 and zero seconds/hundredths, shown
as an unachieved record. Existing times are displayed rather than fabricated.
The session owns record improvements, persistence and save-file validation.

## Validation

`tests/compare_68k_menu.py` executes the supplied original PAL HUNK through
machine68k/Musashi and compares all408,540 game bytes plus the full selected
32,000-byte planar frame:

| Boundary | Passed |
| --- | ---: |
| Local direction-selection tail | 1,000 |
| Track lookup leaf | 1,000 |
| Original cursor-panel copy and text positioning | 1,000 |
| Complete menu frame fill and masks | 1,000 |
| displayMenu through complete option drawing | 200 |
| Local portrait and human alternate-font name | 1,000 |
| Total | 5,200 |

The option cases include MAIN, storage, game mode, add-driver, division and
track menus. Called frame/header/string/font/cursor drawing leaves are not
stubbed. The option controller stops before framebuffer duplication, delays
and input polling; the local direction tail stops at the next poll/redraw.
Portrait mode is local and unmasked; its framebuffer-pointer scratch is
normalized to a native byte offset. These boundaries do not claim a whole
original blocking menu loop, native host key timing or complete career replay.

`tests/test_menu.c` additionally passes strict GCC and ASan/UBSan with actual
game data: all 11 original menu pages, local navigation, name entry, division/track routing,
season/storage actions, all 4 divisions, record updates, key-edge reset,
Escape/Continue and notice restoration. Screenshots of MAIN, MATCHUP and
RECORDS were inspected. A strict real MACPPC GCC10.5 PPC64 object build passes;
root application linking and target execution are separate evidence.

Receipts: [CPU comparison](../../../analysis/rea/stuntcarracer-menu-cpu-comparison.json)
and [validation/source hashes](../../../analysis/rea/stuntcarracer-menu-validation.json).
Local reference pages: `private/stuntcarracer-menu-pages/menu-0.png` (MAIN),
`menu-7.png` (MATCHUP), `menu-5.png` (RECORDS).

Remaining menu-module boundaries: network/multiplayer transport, legacy disk-format IO,
blocking palette fades, and the complete
original masked-portrait statistics layout. They are not silently supplied by
these local menu pages.

Career replay, native save/load and the complete local race/menu transition
sequence are now implemented by the [session](SESSION.md). Track preview is
page 11 in addition to the eleven static pages above; see [PREVIEW.md](PREVIEW.md).

The preview revision also corrects the compact numeric columns beneath the
original RACED/WIN/LAP/PTS headings. A real-data pixel regression changes the
points value from 0 to 12 and verifies all changed pixels stay at x231..244,
y120..127 on the grey panel. The complete menu CPU comparison was rerun after
preview integration: 5,200 comparisons still pass, recorded in
[the preview menu regression](../../../analysis/rea/stuntcarracer-preview-regression-menu.json).
The preceding menu source-hash receipt is historical; current menu/preview
hashes are in [preview validation](../../../analysis/rea/stuntcarracer-preview-validation.json).
