# Original lap and race record transfer

`scr_records` owns original BSS tables: 256 lap-record bytes and 256 race-record
bytes. Each has sixteen 16-byte rows (eight normal/eight Super League). A row is
twelve name bytes, three time bytes and one spare. Initialization repeats the
original template at game offset `0x4e830`.

`scr_records_transfer` translates `transferLapRecords`, using source map `0x561c2`
and the upper bank for nonzero player context. Original lap/total time fields and
names are copied in source order. TEMP4 is `0x80` on load, zero on store. It does
no file IO. Competitive completion commits records; practice preserves the tables.

`compare_68k_records.py` passes 2,000 original PAL/native calls, comparing all
408,540 game bytes and both complete tables. No leaf is substituted; the optional
WHDLoad callback is null. Native tests cover every track/bank, template, both
transfer directions and invalid arguments. Receipt:
`analysis/rea/stuntcarracer-records-cpu-comparison.json`.
