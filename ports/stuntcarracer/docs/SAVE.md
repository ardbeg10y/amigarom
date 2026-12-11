# Portable native career saves

Storage writes `StuntCarRacer.sav` in the current directory. Embedders can use
`scr_session_storage_path`. The `scr-whdload` utility bridges the native and
WHDLoad formats.

```text
scr-whdload import Disk.1 StuntCarRacer.save 1 StuntCarRacer.sav StuntCarRacerOrig.times
scr-whdload export Disk.1 StuntCarRacer.sav 1 Converted.save Converted.times
```

Use the same `Disk.1` that you use to run the port. Slot numbers run from 1 to
30. The last argument is optional. Import preserves the specified career's
driver name, division, ranking, damage and Super League flag. Supply the PAL
or NTSC time file that belongs to your track set to carry over lap and race
records. With no time file, import uses the default record table. After import,
open the port's Storage menu and load `StuntCarRacer.sav`.

Export creates a new WHDLoad archive with one populated slot. It uses the
start-of-season checkpoint when the native save has a season in progress.
Export can also create a separate 512-byte times file. Both commands require
new output paths and reject an existing file. Compatibility was checked on the
eight populated careers and original times file from the Unleashed 1.1 installer.
The original 68000 decoder accepted the exported careers. Special legacy
multiplayer slots and full floppy images are outside the converter's format.
TNT track data is unavailable in the port. [WHDLoad installer](https://whdload.de/games/StuntCarRacerUnleashed.html)

## Native format

Version 1 is exactly 984 bytes. A 16-byte header holds magic `SCRPPC64`, version,
active-season flag, reserved zeros and big-endian length. Whitelisted logical
career/season/time/name/flag/RNG ranges occupy 424 bytes, original record tables
512, and the replay checkpoint 27 plus one validity byte. Final four bytes hold
CRC32. No game assets, native pointers or rendering contexts are serialized.

Decode checks exact length, version, reserved bits, CRC, player/standings
permutations, track/division/context/round bounds and checkpoint validity before
writing state. Missing/corrupt files leave the current career intact and display
a notice. Save/export rejects live or already-resolved race states.

Save writes and closes `.new`, moves the existing save to `.bak`, then renames
`.new` into the vacant final name. Only a successful commit removes the backup.
Failure attempts rollback and retains recovery files. Existing `.new`/`.bak`
files block another save until checked. AROS C rename deletes an existing
destination before DOS Rename, so replacement rename is never used on the only
surviving career. This is recoverable, not a power-loss atomicity or filesystem
flush durability claim.

Tests reject every single-byte corruption across all 984 bytes without changing
caller state. Session tests cover save, replacement, backup protection, corrupt
load and valid load on the host and native AROS RAM filesystem.
