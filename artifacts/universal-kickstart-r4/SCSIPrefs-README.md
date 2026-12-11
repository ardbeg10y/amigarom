# SCSIPrefs r24

Copy SCSIPrefs to C: on your writable Amiga boot disk. It requests a 32 KiB stack.
Use one process at a time for all load/save/recover operations on the same file.

```
C:SCSIPrefs show scsi_a3000.device 0
C:SCSIPrefs set scsi_a3000.device 0 4000 700 900
C:SCSIPrefs save S:SCSI.prefs scsi_a3000.device 0
C:SCSIPrefs load S:SCSI.prefs
C:SCSIPrefs recover S:SCSI.prefs
```

For A4000T use scsi_a4000t.device. WD units are target + 10 * LUN; NCR units
0–6 support LUN 0. Values are read/write/flush milliseconds: 20–120000, zero
selects the 2000-ms default. `set` changes runtime policy; `save` records current
effective settings, preserving other records. Add the load command to
S:Startup-Sequence after DOS/assigns become available. Initial ROM discovery
and boot retain defaults. Return codes: 0 success, 20 failure.

New saves use `AMIGAROM-SCSI 2`, one device/unit/three-value record per line,
then `END count checksum`. The checksum is 32-bit FNV-1a over the exact preceding
bytes, including LF line endings. It detects incomplete/changed snapshots;
it is not authentication. At most 16 records and fewer than 4096 file bytes.
Legacy version-1 LF/CRLF main and backup files and the supplied examples remain
readable; the next save upgrades them. Temporary version-1 files cannot establish
that an interrupted snapshot is complete, so they are never promoted.

Load and save automatically recover stale `.tmp`/`.bak` transactions. Explicit
`recover` only repairs files; it does not apply settings. A valid main wins.
If main is missing/invalid, a valid backup wins, otherwise a complete sealed
version-2 temporary file is the last fallback. An invalid main is renamed to
`.bad` and retained. An existing `.bad` blocks replacing another invalid main;
inspect and move that evidence manually. No valid candidate means failure with
all files preserved. Stale temporary/backup files are removed only after a
validated main has been flushed. Recovery may restore the previous save.

Save writes/closes temporary data and flushes the volume, copies the old main
to backup and flushes it before deleting main and copying temporary to main,
then flushes main before removing backup/temporary. Recovery also copies its
candidate and retains it until main is flushed. Preference replacement uses
copies because an interrupted OFS rename can strand a directory entry. Rename
is used only to quarantine an invalid main, followed by a volume flush.
Each barrier uses filesystem ACTION_FLUSH; cleanup is flushed too.
Load validates all records and opens/queries all units before applying policy;
later application/read-back failures attempt rollback and report rollback errors.

Operation-boundary SIGKILL recovery was tested on emulated A3000/A4000T OFS
volumes, including interruption during recovery. This is not a filesystem journal
or proof against torn sectors, host/drive power loss or a lying flush operation.
Concurrent access is unsupported. One-shot SCSI cache-flush failure propagation through OFS ACTION_FLUSH is tested
on both native controllers. Persistent/transport/metadata-write flush failures
remain outside this milestone. The ABI remains private and per command attempt, not a queue/retry
budget. ROM banks are byte-for-byte copies of r21; this milestone changes the
disk utility only. No crash-hook binary is included in this package.

Original utility: MIT; ABI header: APL 1.1. Linked runtime/upstream ROM components
retain their notices; see the included source and ROM notices.

On a failed volume barrier, the utility now reports its phase: save-temp,
save-backup, save-main, save-cleanup, recover-source, recover-quarantine, recover-restored,
recover-main or recover-cleanup. A failure can occur after data was committed;
the nonzero return code does not mean the old values are still selected. Inspect
copies and retry `recover`, then `load` and `show` to inspect the selected policy.
No runtime settings are applied by `save` or `recover`.
Keep error output on the console or a healthy volume during recovery; writing
diagnostics onto the failed volume can itself block.

Recovery retries a source-volume barrier before renaming or creating files from
a fallback. This lets OFS clear its failed-commit state after a native cache-flush
error. If the barrier fails again, candidates are left intact for another retry.

First-save interruption before a complete sealed file is available fails closed
and preserves any incomplete temporary evidence. Inspect/move that file before
retrying: there is no previous saved snapshot to restore. Once a complete sealed
temporary snapshot is durable, recovery can promote it. SIGKILL coverage includes
all eleven save checkpoints from an initially absent preference file.

A failed snapshot write identifies the affected step and includes the DOS error code. Free space before retrying a save or recovery. A failed write removes its new incomplete file and preserves the complete source. If removal fails, inspect that destination before retrying.
