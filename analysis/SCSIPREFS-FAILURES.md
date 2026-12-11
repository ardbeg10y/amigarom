# SCSIPrefs first-save and flush-error compatibility

Validated **21 November 2026, r23**: **182 new emulator launches / 2,114 passing assertions**. These comprise 160 completed workloads / 1,960 checks and 22 deliberate SIGKILL runs / 154 pre-crash checks. Every accepted run passes its required assertions and exact-image audit.

The current [package](../artifacts/prefs-r23/), [utility guide](../artifacts/prefs-r23/SCSIPrefs-README.md), [frozen source](../artifacts/prefs-r23/sources/scsi_prefs.c), [manifest](../artifacts/prefs-r23/SCSIPrefs-manifest.json), [fixture identities](prefs-failure-media.json), [execution records](emulator/prefs-r23-accepted-final/execution.json), [machine-readable compatibility](emulator/prefs-failures.json) and [TODO](../TODO.md) preserve reproducible evidence. ROM banks and emulator are unchanged from r21/r22; this milestone updates the disk utility and its tests.

The 50 ROM/classic/storage/timing baseline runs / 1,813 checks retain their exact ROM and engine identities. They are revalidated evidence, not newly executed here. Adding the 160 new completed workloads gives **210 completed runs / 3,773 checks**, with 22 deliberate cuts / 154 assertions counted separately. The older r22 utility workload/cut inventory remains in the [historical recovery report](SCSIPREFS-RECOVERY.md), excluded from current totals. The nine historical expected-negative controls remain excluded.

## First save with no backup

Both emulated A3000 68030/MMU NTSC and A4000T 68040/MMU NTSC start without main, temporary or backup preferences. A first save stores one record (4000/900/1100 ms); peer target 2 retains defaults. The test binary blocks at an exact checkpoint, the host requires its serial marker and SIGKILL exit -9, and an exact hash-linked disk copy boots in a new process using the production utility. Each recovery is followed by a production save/load and another fresh-process verification.

| Save boundary | A3000 | A4000T | Required first-save recovery |
|---|---|---|---|
| `before-temp` | pass | pass | fail closed, preserve incomplete evidence |
| `partial-temp` | pass | pass | fail closed, preserve incomplete evidence |
| `temp-closed` | pass | pass | complete snapshot or fail closed |
| `temp-flushed` | pass | pass | restore complete sealed snapshot |
| `backup-copied` | pass | pass | restore complete sealed snapshot |
| `backup-flushed` | pass | pass | restore complete sealed snapshot |
| `main-removed` | pass | pass | restore complete sealed snapshot |
| `main-copied` | pass | pass | restore complete sealed snapshot |
| `main-flushed` | pass | pass | restore complete sealed snapshot |
| `backup-removed` | pass | pass | restore complete sealed snapshot |
| `done` | pass | pass | restore complete sealed snapshot |

When no complete candidate exists, the release utility returns 20 without changing runtime settings or deleting incomplete evidence. The test explicitly models inspection/removal of that evidence before retrying; it does not imply automatic deletion of incomplete first saves. A flushed sealed temporary snapshot is sufficient for recovery without a previous main/backup. Host extraction requires exact final one-record bytes and no staging entries; peer disk bytes must remain unchanged.

## Flush failures, retry and commit ambiguity

Every save/recovery volume barrier is tested on both controllers in three separate fresh-image cases: a simulated false return before the real flush; a simulated false return after a successful real flush; and an actual one-shot SCSI cache-flush failure. The first two are utility-boundary error models. They do not impersonate a real filesystem handler failure.

The drive case uses the already validated opt-in emulator storage fixture: the instrumented utility writes reserved LBA 56 immediately before the selected ACTION_FLUSH. SYNCHRONIZE CACHE(10) then returns a medium-error sense response. The native WD/NCR driver returns failure, OFS ACTION_FLUSH reports ERROR_UNKNOWN (100), and SCSIPrefs returns 20. Logs must show exactly one LBA-56 medium-error injection on the primary image and the named failed phase. No emulator rebuild or new fault behavior is introduced. Preference filesystem data is outside the reserved trigger region.

| Volume barrier | Before-call model | After-success model | Native drive failure |
|---|---|---|---|
| `save-temp` | both pass | both pass | both pass |
| `save-backup` | both pass | both pass | both pass |
| `save-main` | both pass | both pass | both pass |
| `save-cleanup` | both pass | both pass | both pass |
| `recover-source` | both pass | both pass | both pass |
| `recover-quarantine` | both pass | both pass | both pass |
| `recover-restored` | both pass | both pass | both pass |
| `recover-main` | both pass | both pass | both pass |
| `recover-cleanup` | both pass | both pass | both pass |

The 54 failure cases verify return code 20, unchanged runtime policy, a surviving exact old/new snapshot, production recovery/load, staging cleanup and a subsequent successful production save/load. Quarantine cases retain damaged-main evidence. Drive cases restore and read back the reserved sector and successfully retry native cache synchronization. Every failure case then boots its exact saved image in a second emulator process and restores both records. Host validation checks peer-image identity, unchanged RDB/reserved prefix, file bytes, embedded binary identities and screenshots.

The initial drive test at recover-quarantine exposed a real recovery bug: OFS sets writefailed when native CMD_UPDATE fails. The backup remains readable, but creating the restored main is refused while that flag remains set. SCSIPrefs now retries an explicit recover-source ACTION_FLUSH before renaming or creating files from a fallback candidate. A successful commit clears the filesystem state; another failure returns immediately with the candidates intact. The new source barrier is also tested in all three failure modes on both controllers. [Original failing run](emulator/prefs-r23-verified/wd-recover-recover-quarantine-drive-failure/run.json), [original source](build/scsi-prefs-before-source-fix.c) and [fixture identities](prefs-failure-media-before-source-fix.json) remain diagnostic evidence outside accepted totals.

The utility previously reported only a generic unavailable/invalid-file error. It now names the failed volume phase and directs the user to inspect/recover saved copies. A failed barrier can occur after new preferences reached storage; failure does not promise rollback to old values. Tests require old policy after save-temp/save-backup failure, new policy after save-main/save-cleanup failure, and old policy after the prepared recovery failures. `recover` and `save` never apply runtime policy themselves.

An initial test attempt redirected diagnostics onto the same volume whose native cache flush had failed. That output write blocked before the utility could return, so it was an incomplete test, not an accepted failure/recovery result. Final drive cases keep diagnostics on the console and use the serial failure trace; before/after models also verify the captured diagnostic text. [Initial diagnostic output test](emulator/prefs-r23-final/), [original fixture identity](prefs-failure-media-output-diagnostic.json), and [original test source](build/guest-prefs-failures-output-diagnostic.c) remain preserved outside totals. Output redirection onto a failed volume remains a caller limitation.

A later sweep exhausted the host Windows drive while extracting an image and is excluded as incomplete [host infrastructure evidence](build/prefs-r23-source-fixed.log). Generated emulator evidence was losslessly compressed in place; the final runner compresses closed HDF/partition images with NTFS compression and checks their original byte hashes. No historical image or log was deleted. This storage change affects host evidence allocation, not guest filesystem or emulator fault behavior.

Eight additional regression launches use the production utility on A3000 target 0/LUN 0 and LUN 1, and A4000T MMU/non-MMU. They pass 204 merge/validation/save/reset/restart checks, retaining version-1 CRLF input, exact version-2 output and MMU reset coverage. The production package excludes the instrumented binary and exposes no fault-injection commands.

## Scope and reproduction

This milestone tests one-shot drive cache-flush errors through OFS, not disk-full writes, short writes, persistent flush failures, transport failures, arbitrary instruction crashes or physical power loss. Repeated interruptions with existing quarantine evidence, concurrent access and other filesystems remain open. The existing native device/ROM/protocol limits remain unchanged.

In WSL, use the pinned AROS SDK with `tools/prepare_prefs_failure_media.py`, then run `tools/run_prefs_failures.py` as root. Build the release package with `tools/package_prefs_failures.py` and validate with `tools/write_prefs_failure_report.py --revalidate-baseline`. Media, run and package destinations must be fresh; use explicit output options and update the accepted validator path when producing a new evidence set. [Emulator manifest](emulator/emulator-deadline-build.json).

## Accepted evidence

| Run | Checks | Outcome |
|---|---:|---|
| [ncr-first-backup-copied-new-cold](emulator/prefs-r23-accepted-final/ncr-first-backup-copied-new-cold/run.json) | 7 | completed pass |
| [ncr-first-backup-copied-new-cut](emulator/prefs-r23-accepted-final/ncr-first-backup-copied-new-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [ncr-first-backup-copied-new-restore](emulator/prefs-r23-accepted-final/ncr-first-backup-copied-new-restore/run.json) | 12 | completed pass |
| [ncr-first-backup-flushed-new-cold](emulator/prefs-r23-accepted-final/ncr-first-backup-flushed-new-cold/run.json) | 7 | completed pass |
| [ncr-first-backup-flushed-new-cut](emulator/prefs-r23-accepted-final/ncr-first-backup-flushed-new-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [ncr-first-backup-flushed-new-restore](emulator/prefs-r23-accepted-final/ncr-first-backup-flushed-new-restore/run.json) | 12 | completed pass |
| [ncr-first-backup-removed-new-cold](emulator/prefs-r23-accepted-final/ncr-first-backup-removed-new-cold/run.json) | 7 | completed pass |
| [ncr-first-backup-removed-new-cut](emulator/prefs-r23-accepted-final/ncr-first-backup-removed-new-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [ncr-first-backup-removed-new-restore](emulator/prefs-r23-accepted-final/ncr-first-backup-removed-new-restore/run.json) | 12 | completed pass |
| [ncr-first-before-temp-none-cold](emulator/prefs-r23-accepted-final/ncr-first-before-temp-none-cold/run.json) | 7 | completed pass |
| [ncr-first-before-temp-none-cut](emulator/prefs-r23-accepted-final/ncr-first-before-temp-none-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [ncr-first-before-temp-none-restore](emulator/prefs-r23-accepted-final/ncr-first-before-temp-none-restore/run.json) | 12 | completed pass |
| [ncr-first-done-new-cold](emulator/prefs-r23-accepted-final/ncr-first-done-new-cold/run.json) | 7 | completed pass |
| [ncr-first-done-new-cut](emulator/prefs-r23-accepted-final/ncr-first-done-new-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [ncr-first-done-new-restore](emulator/prefs-r23-accepted-final/ncr-first-done-new-restore/run.json) | 12 | completed pass |
| [ncr-first-main-copied-new-cold](emulator/prefs-r23-accepted-final/ncr-first-main-copied-new-cold/run.json) | 7 | completed pass |
| [ncr-first-main-copied-new-cut](emulator/prefs-r23-accepted-final/ncr-first-main-copied-new-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [ncr-first-main-copied-new-restore](emulator/prefs-r23-accepted-final/ncr-first-main-copied-new-restore/run.json) | 12 | completed pass |
| [ncr-first-main-flushed-new-cold](emulator/prefs-r23-accepted-final/ncr-first-main-flushed-new-cold/run.json) | 7 | completed pass |
| [ncr-first-main-flushed-new-cut](emulator/prefs-r23-accepted-final/ncr-first-main-flushed-new-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [ncr-first-main-flushed-new-restore](emulator/prefs-r23-accepted-final/ncr-first-main-flushed-new-restore/run.json) | 12 | completed pass |
| [ncr-first-main-removed-new-cold](emulator/prefs-r23-accepted-final/ncr-first-main-removed-new-cold/run.json) | 7 | completed pass |
| [ncr-first-main-removed-new-cut](emulator/prefs-r23-accepted-final/ncr-first-main-removed-new-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [ncr-first-main-removed-new-restore](emulator/prefs-r23-accepted-final/ncr-first-main-removed-new-restore/run.json) | 12 | completed pass |
| [ncr-first-partial-temp-none-cold](emulator/prefs-r23-accepted-final/ncr-first-partial-temp-none-cold/run.json) | 7 | completed pass |
| [ncr-first-partial-temp-none-cut](emulator/prefs-r23-accepted-final/ncr-first-partial-temp-none-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [ncr-first-partial-temp-none-restore](emulator/prefs-r23-accepted-final/ncr-first-partial-temp-none-restore/run.json) | 12 | completed pass |
| [ncr-first-temp-closed-either-cold](emulator/prefs-r23-accepted-final/ncr-first-temp-closed-either-cold/run.json) | 7 | completed pass |
| [ncr-first-temp-closed-either-cut](emulator/prefs-r23-accepted-final/ncr-first-temp-closed-either-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [ncr-first-temp-closed-either-restore](emulator/prefs-r23-accepted-final/ncr-first-temp-closed-either-restore/run.json) | 12 | completed pass |
| [ncr-first-temp-flushed-new-cold](emulator/prefs-r23-accepted-final/ncr-first-temp-flushed-new-cold/run.json) | 7 | completed pass |
| [ncr-first-temp-flushed-new-cut](emulator/prefs-r23-accepted-final/ncr-first-temp-flushed-new-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [ncr-first-temp-flushed-new-restore](emulator/prefs-r23-accepted-final/ncr-first-temp-flushed-new-restore/run.json) | 12 | completed pass |
| [ncr-nommu-persist-cold](emulator/prefs-r23-accepted-final/ncr-nommu-persist-cold/run.json) | 10 | completed pass |
| [ncr-nommu-persist-warm](emulator/prefs-r23-accepted-final/ncr-nommu-persist-warm/run.json) | 41 | completed pass |
| [ncr-persist-cold](emulator/prefs-r23-accepted-final/ncr-persist-cold/run.json) | 10 | completed pass |
| [ncr-persist-warm](emulator/prefs-r23-accepted-final/ncr-persist-warm/run.json) | 41 | completed pass |
| [ncr-recover-recover-cleanup-after-cold](emulator/prefs-r23-accepted-final/ncr-recover-recover-cleanup-after-cold/run.json) | 7 | completed pass |
| [ncr-recover-recover-cleanup-after-failure](emulator/prefs-r23-accepted-final/ncr-recover-recover-cleanup-after-failure/run.json) | 17 | completed pass |
| [ncr-recover-recover-cleanup-before-cold](emulator/prefs-r23-accepted-final/ncr-recover-recover-cleanup-before-cold/run.json) | 7 | completed pass |
| [ncr-recover-recover-cleanup-before-failure](emulator/prefs-r23-accepted-final/ncr-recover-recover-cleanup-before-failure/run.json) | 17 | completed pass |
| [ncr-recover-recover-cleanup-drive-cold](emulator/prefs-r23-accepted-final/ncr-recover-recover-cleanup-drive-cold/run.json) | 7 | completed pass |
| [ncr-recover-recover-cleanup-drive-failure](emulator/prefs-r23-accepted-final/ncr-recover-recover-cleanup-drive-failure/run.json) | 19 | completed pass |
| [ncr-recover-recover-main-after-cold](emulator/prefs-r23-accepted-final/ncr-recover-recover-main-after-cold/run.json) | 7 | completed pass |
| [ncr-recover-recover-main-after-failure](emulator/prefs-r23-accepted-final/ncr-recover-recover-main-after-failure/run.json) | 17 | completed pass |
| [ncr-recover-recover-main-before-cold](emulator/prefs-r23-accepted-final/ncr-recover-recover-main-before-cold/run.json) | 7 | completed pass |
| [ncr-recover-recover-main-before-failure](emulator/prefs-r23-accepted-final/ncr-recover-recover-main-before-failure/run.json) | 17 | completed pass |
| [ncr-recover-recover-main-drive-cold](emulator/prefs-r23-accepted-final/ncr-recover-recover-main-drive-cold/run.json) | 7 | completed pass |
| [ncr-recover-recover-main-drive-failure](emulator/prefs-r23-accepted-final/ncr-recover-recover-main-drive-failure/run.json) | 19 | completed pass |
| [ncr-recover-recover-quarantine-after-cold](emulator/prefs-r23-accepted-final/ncr-recover-recover-quarantine-after-cold/run.json) | 7 | completed pass |
| [ncr-recover-recover-quarantine-after-failure](emulator/prefs-r23-accepted-final/ncr-recover-recover-quarantine-after-failure/run.json) | 18 | completed pass |
| [ncr-recover-recover-quarantine-before-cold](emulator/prefs-r23-accepted-final/ncr-recover-recover-quarantine-before-cold/run.json) | 7 | completed pass |
| [ncr-recover-recover-quarantine-before-failure](emulator/prefs-r23-accepted-final/ncr-recover-recover-quarantine-before-failure/run.json) | 18 | completed pass |
| [ncr-recover-recover-quarantine-drive-cold](emulator/prefs-r23-accepted-final/ncr-recover-recover-quarantine-drive-cold/run.json) | 7 | completed pass |
| [ncr-recover-recover-quarantine-drive-failure](emulator/prefs-r23-accepted-final/ncr-recover-recover-quarantine-drive-failure/run.json) | 20 | completed pass |
| [ncr-recover-recover-restored-after-cold](emulator/prefs-r23-accepted-final/ncr-recover-recover-restored-after-cold/run.json) | 7 | completed pass |
| [ncr-recover-recover-restored-after-failure](emulator/prefs-r23-accepted-final/ncr-recover-recover-restored-after-failure/run.json) | 17 | completed pass |
| [ncr-recover-recover-restored-before-cold](emulator/prefs-r23-accepted-final/ncr-recover-recover-restored-before-cold/run.json) | 7 | completed pass |
| [ncr-recover-recover-restored-before-failure](emulator/prefs-r23-accepted-final/ncr-recover-recover-restored-before-failure/run.json) | 17 | completed pass |
| [ncr-recover-recover-restored-drive-cold](emulator/prefs-r23-accepted-final/ncr-recover-recover-restored-drive-cold/run.json) | 7 | completed pass |
| [ncr-recover-recover-restored-drive-failure](emulator/prefs-r23-accepted-final/ncr-recover-recover-restored-drive-failure/run.json) | 19 | completed pass |
| [ncr-recover-recover-source-after-cold](emulator/prefs-r23-accepted-final/ncr-recover-recover-source-after-cold/run.json) | 7 | completed pass |
| [ncr-recover-recover-source-after-failure](emulator/prefs-r23-accepted-final/ncr-recover-recover-source-after-failure/run.json) | 17 | completed pass |
| [ncr-recover-recover-source-before-cold](emulator/prefs-r23-accepted-final/ncr-recover-recover-source-before-cold/run.json) | 7 | completed pass |
| [ncr-recover-recover-source-before-failure](emulator/prefs-r23-accepted-final/ncr-recover-recover-source-before-failure/run.json) | 17 | completed pass |
| [ncr-recover-recover-source-drive-cold](emulator/prefs-r23-accepted-final/ncr-recover-recover-source-drive-cold/run.json) | 7 | completed pass |
| [ncr-recover-recover-source-drive-failure](emulator/prefs-r23-accepted-final/ncr-recover-recover-source-drive-failure/run.json) | 19 | completed pass |
| [ncr-save-save-backup-after-cold](emulator/prefs-r23-accepted-final/ncr-save-save-backup-after-cold/run.json) | 7 | completed pass |
| [ncr-save-save-backup-after-failure](emulator/prefs-r23-accepted-final/ncr-save-save-backup-after-failure/run.json) | 17 | completed pass |
| [ncr-save-save-backup-before-cold](emulator/prefs-r23-accepted-final/ncr-save-save-backup-before-cold/run.json) | 7 | completed pass |
| [ncr-save-save-backup-before-failure](emulator/prefs-r23-accepted-final/ncr-save-save-backup-before-failure/run.json) | 17 | completed pass |
| [ncr-save-save-backup-drive-cold](emulator/prefs-r23-accepted-final/ncr-save-save-backup-drive-cold/run.json) | 7 | completed pass |
| [ncr-save-save-backup-drive-failure](emulator/prefs-r23-accepted-final/ncr-save-save-backup-drive-failure/run.json) | 19 | completed pass |
| [ncr-save-save-cleanup-after-cold](emulator/prefs-r23-accepted-final/ncr-save-save-cleanup-after-cold/run.json) | 7 | completed pass |
| [ncr-save-save-cleanup-after-failure](emulator/prefs-r23-accepted-final/ncr-save-save-cleanup-after-failure/run.json) | 17 | completed pass |
| [ncr-save-save-cleanup-before-cold](emulator/prefs-r23-accepted-final/ncr-save-save-cleanup-before-cold/run.json) | 7 | completed pass |
| [ncr-save-save-cleanup-before-failure](emulator/prefs-r23-accepted-final/ncr-save-save-cleanup-before-failure/run.json) | 17 | completed pass |
| [ncr-save-save-cleanup-drive-cold](emulator/prefs-r23-accepted-final/ncr-save-save-cleanup-drive-cold/run.json) | 7 | completed pass |
| [ncr-save-save-cleanup-drive-failure](emulator/prefs-r23-accepted-final/ncr-save-save-cleanup-drive-failure/run.json) | 19 | completed pass |
| [ncr-save-save-main-after-cold](emulator/prefs-r23-accepted-final/ncr-save-save-main-after-cold/run.json) | 7 | completed pass |
| [ncr-save-save-main-after-failure](emulator/prefs-r23-accepted-final/ncr-save-save-main-after-failure/run.json) | 17 | completed pass |
| [ncr-save-save-main-before-cold](emulator/prefs-r23-accepted-final/ncr-save-save-main-before-cold/run.json) | 7 | completed pass |
| [ncr-save-save-main-before-failure](emulator/prefs-r23-accepted-final/ncr-save-save-main-before-failure/run.json) | 17 | completed pass |
| [ncr-save-save-main-drive-cold](emulator/prefs-r23-accepted-final/ncr-save-save-main-drive-cold/run.json) | 7 | completed pass |
| [ncr-save-save-main-drive-failure](emulator/prefs-r23-accepted-final/ncr-save-save-main-drive-failure/run.json) | 19 | completed pass |
| [ncr-save-save-temp-after-cold](emulator/prefs-r23-accepted-final/ncr-save-save-temp-after-cold/run.json) | 7 | completed pass |
| [ncr-save-save-temp-after-failure](emulator/prefs-r23-accepted-final/ncr-save-save-temp-after-failure/run.json) | 17 | completed pass |
| [ncr-save-save-temp-before-cold](emulator/prefs-r23-accepted-final/ncr-save-save-temp-before-cold/run.json) | 7 | completed pass |
| [ncr-save-save-temp-before-failure](emulator/prefs-r23-accepted-final/ncr-save-save-temp-before-failure/run.json) | 17 | completed pass |
| [ncr-save-save-temp-drive-cold](emulator/prefs-r23-accepted-final/ncr-save-save-temp-drive-cold/run.json) | 7 | completed pass |
| [ncr-save-save-temp-drive-failure](emulator/prefs-r23-accepted-final/ncr-save-save-temp-drive-failure/run.json) | 19 | completed pass |
| [wd-first-backup-copied-new-cold](emulator/prefs-r23-accepted-final/wd-first-backup-copied-new-cold/run.json) | 7 | completed pass |
| [wd-first-backup-copied-new-cut](emulator/prefs-r23-accepted-final/wd-first-backup-copied-new-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [wd-first-backup-copied-new-restore](emulator/prefs-r23-accepted-final/wd-first-backup-copied-new-restore/run.json) | 12 | completed pass |
| [wd-first-backup-flushed-new-cold](emulator/prefs-r23-accepted-final/wd-first-backup-flushed-new-cold/run.json) | 7 | completed pass |
| [wd-first-backup-flushed-new-cut](emulator/prefs-r23-accepted-final/wd-first-backup-flushed-new-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [wd-first-backup-flushed-new-restore](emulator/prefs-r23-accepted-final/wd-first-backup-flushed-new-restore/run.json) | 12 | completed pass |
| [wd-first-backup-removed-new-cold](emulator/prefs-r23-accepted-final/wd-first-backup-removed-new-cold/run.json) | 7 | completed pass |
| [wd-first-backup-removed-new-cut](emulator/prefs-r23-accepted-final/wd-first-backup-removed-new-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [wd-first-backup-removed-new-restore](emulator/prefs-r23-accepted-final/wd-first-backup-removed-new-restore/run.json) | 12 | completed pass |
| [wd-first-before-temp-none-cold](emulator/prefs-r23-accepted-final/wd-first-before-temp-none-cold/run.json) | 7 | completed pass |
| [wd-first-before-temp-none-cut](emulator/prefs-r23-accepted-final/wd-first-before-temp-none-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [wd-first-before-temp-none-restore](emulator/prefs-r23-accepted-final/wd-first-before-temp-none-restore/run.json) | 12 | completed pass |
| [wd-first-done-new-cold](emulator/prefs-r23-accepted-final/wd-first-done-new-cold/run.json) | 7 | completed pass |
| [wd-first-done-new-cut](emulator/prefs-r23-accepted-final/wd-first-done-new-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [wd-first-done-new-restore](emulator/prefs-r23-accepted-final/wd-first-done-new-restore/run.json) | 12 | completed pass |
| [wd-first-main-copied-new-cold](emulator/prefs-r23-accepted-final/wd-first-main-copied-new-cold/run.json) | 7 | completed pass |
| [wd-first-main-copied-new-cut](emulator/prefs-r23-accepted-final/wd-first-main-copied-new-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [wd-first-main-copied-new-restore](emulator/prefs-r23-accepted-final/wd-first-main-copied-new-restore/run.json) | 12 | completed pass |
| [wd-first-main-flushed-new-cold](emulator/prefs-r23-accepted-final/wd-first-main-flushed-new-cold/run.json) | 7 | completed pass |
| [wd-first-main-flushed-new-cut](emulator/prefs-r23-accepted-final/wd-first-main-flushed-new-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [wd-first-main-flushed-new-restore](emulator/prefs-r23-accepted-final/wd-first-main-flushed-new-restore/run.json) | 12 | completed pass |
| [wd-first-main-removed-new-cold](emulator/prefs-r23-accepted-final/wd-first-main-removed-new-cold/run.json) | 7 | completed pass |
| [wd-first-main-removed-new-cut](emulator/prefs-r23-accepted-final/wd-first-main-removed-new-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [wd-first-main-removed-new-restore](emulator/prefs-r23-accepted-final/wd-first-main-removed-new-restore/run.json) | 12 | completed pass |
| [wd-first-partial-temp-none-cold](emulator/prefs-r23-accepted-final/wd-first-partial-temp-none-cold/run.json) | 7 | completed pass |
| [wd-first-partial-temp-none-cut](emulator/prefs-r23-accepted-final/wd-first-partial-temp-none-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [wd-first-partial-temp-none-restore](emulator/prefs-r23-accepted-final/wd-first-partial-temp-none-restore/run.json) | 12 | completed pass |
| [wd-first-temp-closed-either-cold](emulator/prefs-r23-accepted-final/wd-first-temp-closed-either-cold/run.json) | 7 | completed pass |
| [wd-first-temp-closed-either-cut](emulator/prefs-r23-accepted-final/wd-first-temp-closed-either-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [wd-first-temp-closed-either-restore](emulator/prefs-r23-accepted-final/wd-first-temp-closed-either-restore/run.json) | 12 | completed pass |
| [wd-first-temp-flushed-new-cold](emulator/prefs-r23-accepted-final/wd-first-temp-flushed-new-cold/run.json) | 7 | completed pass |
| [wd-first-temp-flushed-new-cut](emulator/prefs-r23-accepted-final/wd-first-temp-flushed-new-cut/run.json) | 7 | intentional SIGKILL; paired recovery |
| [wd-first-temp-flushed-new-restore](emulator/prefs-r23-accepted-final/wd-first-temp-flushed-new-restore/run.json) | 12 | completed pass |
| [wd-lun1-persist-cold](emulator/prefs-r23-accepted-final/wd-lun1-persist-cold/run.json) | 10 | completed pass |
| [wd-lun1-persist-warm](emulator/prefs-r23-accepted-final/wd-lun1-persist-warm/run.json) | 41 | completed pass |
| [wd-persist-cold](emulator/prefs-r23-accepted-final/wd-persist-cold/run.json) | 10 | completed pass |
| [wd-persist-warm](emulator/prefs-r23-accepted-final/wd-persist-warm/run.json) | 41 | completed pass |
| [wd-recover-recover-cleanup-after-cold](emulator/prefs-r23-accepted-final/wd-recover-recover-cleanup-after-cold/run.json) | 7 | completed pass |
| [wd-recover-recover-cleanup-after-failure](emulator/prefs-r23-accepted-final/wd-recover-recover-cleanup-after-failure/run.json) | 17 | completed pass |
| [wd-recover-recover-cleanup-before-cold](emulator/prefs-r23-accepted-final/wd-recover-recover-cleanup-before-cold/run.json) | 7 | completed pass |
| [wd-recover-recover-cleanup-before-failure](emulator/prefs-r23-accepted-final/wd-recover-recover-cleanup-before-failure/run.json) | 17 | completed pass |
| [wd-recover-recover-cleanup-drive-cold](emulator/prefs-r23-accepted-final/wd-recover-recover-cleanup-drive-cold/run.json) | 7 | completed pass |
| [wd-recover-recover-cleanup-drive-failure](emulator/prefs-r23-accepted-final/wd-recover-recover-cleanup-drive-failure/run.json) | 19 | completed pass |
| [wd-recover-recover-main-after-cold](emulator/prefs-r23-accepted-final/wd-recover-recover-main-after-cold/run.json) | 7 | completed pass |
| [wd-recover-recover-main-after-failure](emulator/prefs-r23-accepted-final/wd-recover-recover-main-after-failure/run.json) | 17 | completed pass |
| [wd-recover-recover-main-before-cold](emulator/prefs-r23-accepted-final/wd-recover-recover-main-before-cold/run.json) | 7 | completed pass |
| [wd-recover-recover-main-before-failure](emulator/prefs-r23-accepted-final/wd-recover-recover-main-before-failure/run.json) | 17 | completed pass |
| [wd-recover-recover-main-drive-cold](emulator/prefs-r23-accepted-final/wd-recover-recover-main-drive-cold/run.json) | 7 | completed pass |
| [wd-recover-recover-main-drive-failure](emulator/prefs-r23-accepted-final/wd-recover-recover-main-drive-failure/run.json) | 19 | completed pass |
| [wd-recover-recover-quarantine-after-cold](emulator/prefs-r23-accepted-final/wd-recover-recover-quarantine-after-cold/run.json) | 7 | completed pass |
| [wd-recover-recover-quarantine-after-failure](emulator/prefs-r23-accepted-final/wd-recover-recover-quarantine-after-failure/run.json) | 18 | completed pass |
| [wd-recover-recover-quarantine-before-cold](emulator/prefs-r23-accepted-final/wd-recover-recover-quarantine-before-cold/run.json) | 7 | completed pass |
| [wd-recover-recover-quarantine-before-failure](emulator/prefs-r23-accepted-final/wd-recover-recover-quarantine-before-failure/run.json) | 18 | completed pass |
| [wd-recover-recover-quarantine-drive-cold](emulator/prefs-r23-accepted-final/wd-recover-recover-quarantine-drive-cold/run.json) | 7 | completed pass |
| [wd-recover-recover-quarantine-drive-failure](emulator/prefs-r23-accepted-final/wd-recover-recover-quarantine-drive-failure/run.json) | 20 | completed pass |
| [wd-recover-recover-restored-after-cold](emulator/prefs-r23-accepted-final/wd-recover-recover-restored-after-cold/run.json) | 7 | completed pass |
| [wd-recover-recover-restored-after-failure](emulator/prefs-r23-accepted-final/wd-recover-recover-restored-after-failure/run.json) | 17 | completed pass |
| [wd-recover-recover-restored-before-cold](emulator/prefs-r23-accepted-final/wd-recover-recover-restored-before-cold/run.json) | 7 | completed pass |
| [wd-recover-recover-restored-before-failure](emulator/prefs-r23-accepted-final/wd-recover-recover-restored-before-failure/run.json) | 17 | completed pass |
| [wd-recover-recover-restored-drive-cold](emulator/prefs-r23-accepted-final/wd-recover-recover-restored-drive-cold/run.json) | 7 | completed pass |
| [wd-recover-recover-restored-drive-failure](emulator/prefs-r23-accepted-final/wd-recover-recover-restored-drive-failure/run.json) | 19 | completed pass |
| [wd-recover-recover-source-after-cold](emulator/prefs-r23-accepted-final/wd-recover-recover-source-after-cold/run.json) | 7 | completed pass |
| [wd-recover-recover-source-after-failure](emulator/prefs-r23-accepted-final/wd-recover-recover-source-after-failure/run.json) | 17 | completed pass |
| [wd-recover-recover-source-before-cold](emulator/prefs-r23-accepted-final/wd-recover-recover-source-before-cold/run.json) | 7 | completed pass |
| [wd-recover-recover-source-before-failure](emulator/prefs-r23-accepted-final/wd-recover-recover-source-before-failure/run.json) | 17 | completed pass |
| [wd-recover-recover-source-drive-cold](emulator/prefs-r23-accepted-final/wd-recover-recover-source-drive-cold/run.json) | 7 | completed pass |
| [wd-recover-recover-source-drive-failure](emulator/prefs-r23-accepted-final/wd-recover-recover-source-drive-failure/run.json) | 19 | completed pass |
| [wd-save-save-backup-after-cold](emulator/prefs-r23-accepted-final/wd-save-save-backup-after-cold/run.json) | 7 | completed pass |
| [wd-save-save-backup-after-failure](emulator/prefs-r23-accepted-final/wd-save-save-backup-after-failure/run.json) | 17 | completed pass |
| [wd-save-save-backup-before-cold](emulator/prefs-r23-accepted-final/wd-save-save-backup-before-cold/run.json) | 7 | completed pass |
| [wd-save-save-backup-before-failure](emulator/prefs-r23-accepted-final/wd-save-save-backup-before-failure/run.json) | 17 | completed pass |
| [wd-save-save-backup-drive-cold](emulator/prefs-r23-accepted-final/wd-save-save-backup-drive-cold/run.json) | 7 | completed pass |
| [wd-save-save-backup-drive-failure](emulator/prefs-r23-accepted-final/wd-save-save-backup-drive-failure/run.json) | 19 | completed pass |
| [wd-save-save-cleanup-after-cold](emulator/prefs-r23-accepted-final/wd-save-save-cleanup-after-cold/run.json) | 7 | completed pass |
| [wd-save-save-cleanup-after-failure](emulator/prefs-r23-accepted-final/wd-save-save-cleanup-after-failure/run.json) | 17 | completed pass |
| [wd-save-save-cleanup-before-cold](emulator/prefs-r23-accepted-final/wd-save-save-cleanup-before-cold/run.json) | 7 | completed pass |
| [wd-save-save-cleanup-before-failure](emulator/prefs-r23-accepted-final/wd-save-save-cleanup-before-failure/run.json) | 17 | completed pass |
| [wd-save-save-cleanup-drive-cold](emulator/prefs-r23-accepted-final/wd-save-save-cleanup-drive-cold/run.json) | 7 | completed pass |
| [wd-save-save-cleanup-drive-failure](emulator/prefs-r23-accepted-final/wd-save-save-cleanup-drive-failure/run.json) | 19 | completed pass |
| [wd-save-save-main-after-cold](emulator/prefs-r23-accepted-final/wd-save-save-main-after-cold/run.json) | 7 | completed pass |
| [wd-save-save-main-after-failure](emulator/prefs-r23-accepted-final/wd-save-save-main-after-failure/run.json) | 17 | completed pass |
| [wd-save-save-main-before-cold](emulator/prefs-r23-accepted-final/wd-save-save-main-before-cold/run.json) | 7 | completed pass |
| [wd-save-save-main-before-failure](emulator/prefs-r23-accepted-final/wd-save-save-main-before-failure/run.json) | 17 | completed pass |
| [wd-save-save-main-drive-cold](emulator/prefs-r23-accepted-final/wd-save-save-main-drive-cold/run.json) | 7 | completed pass |
| [wd-save-save-main-drive-failure](emulator/prefs-r23-accepted-final/wd-save-save-main-drive-failure/run.json) | 19 | completed pass |
| [wd-save-save-temp-after-cold](emulator/prefs-r23-accepted-final/wd-save-save-temp-after-cold/run.json) | 7 | completed pass |
| [wd-save-save-temp-after-failure](emulator/prefs-r23-accepted-final/wd-save-save-temp-after-failure/run.json) | 17 | completed pass |
| [wd-save-save-temp-before-cold](emulator/prefs-r23-accepted-final/wd-save-save-temp-before-cold/run.json) | 7 | completed pass |
| [wd-save-save-temp-before-failure](emulator/prefs-r23-accepted-final/wd-save-save-temp-before-failure/run.json) | 17 | completed pass |
| [wd-save-save-temp-drive-cold](emulator/prefs-r23-accepted-final/wd-save-save-temp-drive-cold/run.json) | 7 | completed pass |
| [wd-save-save-temp-drive-failure](emulator/prefs-r23-accepted-final/wd-save-save-temp-drive-failure/run.json) | 19 | completed pass |
