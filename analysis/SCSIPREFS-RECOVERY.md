# SCSIPrefs interrupted-save recovery

Validated **19 November 2026, r22**. **74 new emulator launches / 896 passing guest assertions**: 32 deliberate SIGKILL runs (204 pre-crash assertions), 32 successful fresh-process recoveries (448), two recovery/format edge-case runs (40), and eight save/reset/restart regression runs (204). Deliberately terminated runs are counted separately from completed guest workloads. No accepted case reports a failed guest assertion or an unexpected guest fault.

The package is [artifacts/recovery-r22](../artifacts/recovery-r22/), with the [tested utility](../artifacts/recovery-r22/SCSIPrefs), [installation/recovery guide](../artifacts/recovery-r22/SCSIPrefs-README.md), [frozen source](../artifacts/recovery-r22/sources/scsi_prefs.c), and [utility manifest](../artifacts/recovery-r22/SCSIPrefs-manifest.json). ROM banks and emulator are byte-for-byte unchanged from r21. This milestone changes the disk utility only.

The r21 validators were rerun against retained evidence: 50 ROM/classic/storage/timing runs / 1,813 checks remain applicable by exact ROM and engine identity. They were not newly executed for r22. The eight r21 utility runs are superseded by eight new r22 utility regressions. The combined completed-workload inventory is **92 runs / 2,505 checks**, plus the 32 deliberate cuts / 204 checks. Nine historical negative controls remain excluded. See [r21 baseline](NTSC-SCSI-PERSISTENCE.md), [machine-readable evidence](emulator/prefs-recovery.json), and [TODO](../TODO.md).

## Recovery behavior and fixes

r21 refused existing `.tmp`/`.bak` files and left interrupted rename sequences for manual recovery. r22 automatically repairs them before load/save and adds `SCSIPrefs recover FILE`. Explicit recovery changes files only. A validated main file wins; otherwise a validated backup wins; otherwise a complete version-2 temporary snapshot is the last fallback. This deliberately prefers the previous committed configuration over an uncommitted replacement.

New saves include a record count and FNV-1a checksum over the header and complete record bytes. A truncated file ending after a valid record cannot masquerade as a complete temporary snapshot. Version-1 LF/CRLF main/backup files remain readable, but version-1 temporary files are never promoted. Malformed or missing candidates fail without applying runtime settings. Invalid main files are retained as `.bad`; an existing quarantine collision fails closed without overwriting any evidence.

The first sweep exposed a filesystem assumption: on OFS, an unflushed rename can make its only source unreadable after SIGKILL. Four initial recovery runs therefore restored a complete newer temporary snapshot instead of the expected old backup. Those failed expectations remain in [initial evidence](emulator/recovery-r22-final/execution.json), with the [initial source](build/scsi-prefs-r22-initial.c) and [identities](prefs-recovery-media-initial.json), excluded from accepted totals. More seriously, a backup-only recovery could have lost its only candidate if it renamed that candidate and crashed before flushing.

The final fix retains the last trustworthy sources: save writes/closes and flushes temporary data, copies the valid main to backup and flushes it before deleting the main and copying the replacement. Backup and temporary are removed only after the new main has been flushed. Recovery also copies its selected candidate and flushes the main before deleting staging copies. The final sweep adds a crash after main removal and uses backup-only fixtures for interrupted copy/restoration, so a newer temporary fallback cannot hide loss of the old candidate. Load still validates and opens/queries every unit before applying policy, with best-effort rollback on later application failure.

The next [diagnostic sweep](emulator/recovery-r22-fixed/execution.json) restored the old configuration correctly, but two backup-only tests incorrectly expected no quarantine. OFS exposed an empty unflushed main copy, which recovery correctly preserved as `.bad`. The test now compares quarantine contents with the exact interrupted main (also checked by the host), instead of requiring its absence. Those two diagnostic expectations are excluded; the final sweep uses the corrected test on both controllers.

A subsequent [host metadata audit](emulator/recovery-r22-accepted/execution.json) rejected two otherwise guest-passing replacement-rename cases: directory enumeration retained a stale temporary entry that could not be opened by name. Consequently the final implementation copies the replacement too. It performs no rename of a valid preference candidate; only invalid-main quarantine uses rename with an immediate flush. Final validation requires no temporary/backup entries in either guest lookup or host directory extraction. The diagnostic images remain preserved and excluded from accepted totals.

## Actual crash tests

Each save run starts with two sealed records: primary 3000/800/1000 ms and peer target 2 at 6000/1100/1300 ms. The replacement changes only primary to 4000/900/1100 ms. A separately compiled `SCSIPrefsTest` uses the same I/O path with a checkpoint that emits `PREFS_CRASH_READY <point>` and blocks. The host requires that exact marker and SIGKILL exit -9, then boots an exact hash-linked copy of the resulting disk in a new emulator process. All recovery and subsequent save/load operations use the production binary, whose embedded disk hash is checked. The production binary does not expose crash commands, and the test binary is excluded from the release package.

| Operation boundary | A3000 68030/MMU, NTSC | A4000T 68040/MMU, NTSC | Required restoration |
|---|---|---|---|
| save: `before-temp` | pass | pass | old |
| save: `partial-temp` | pass | pass | old |
| save: `temp-closed` | pass | pass | old |
| save: `temp-flushed` | pass | pass | old |
| save: `backup-copied` | pass | pass | old |
| save: `backup-flushed` | pass | pass | old |
| save: `main-removed` | pass | pass | old |
| save: `main-copied` | pass | pass | old or new complete snapshot |
| save: `main-flushed` | pass | pass | new |
| save: `backup-removed` | pass | pass | new |
| save: `done` | pass | pass | new |
| recovery: `recover-quarantine` | pass | pass | old; retained quarantine for quarantine case |
| recovery: `recover-copied` | pass | pass | old; retained quarantine for quarantine case |
| recovery: `recover-restored` | pass | pass | old; retained quarantine for quarantine case |
| recovery: `recover-temp-removed` | pass | pass | old; retained quarantine for quarantine case |
| recovery: `recover-backup-removed` | pass | pass | old; retained quarantine for quarantine case |

The pre-flush main copy permits either complete snapshot because metadata may already have reached backing storage. After main-flushed, the new snapshot is required. Every recovery verifies primary policy, unchanged peer policy, exact two-record file, removal of staging files, quarantine state, idempotent repeated recovery and a subsequent successful save/reload. Host validation also checks disk/binary/ROM/engine/screenshot hashes and peer-disk byte identity.

Each controller passes 20 additional checks covering legacy load/backup, main-vs-backup-vs-temporary precedence, damaged-main quarantine, quarantine collision, absent candidates, unsealed/truncated temporary files, checksum/count mismatch, unchanged runtime on failure, save after automatic recovery and disabled production crash commands. The eight regression launches cover A3000 units 0 and 10 (LUN 1), and A4000T with/without MMU, each across guest reset and a second emulator process. These retain the r21 malformed-file, merge/replacement, unit-validation, CRLF and reset checks with version-2 output and automatic stale-file cleanup.

## Reproduction and limits

Build media with `tools/prepare_recovery_media.py` in WSL using the pinned AROS toolchain; run `tools/run_prefs_recovery.py` as WSL root, package with `tools/package_recovery_prefs.py`, and validate with `tools/write_prefs_recovery_report.py --revalidate-baseline`. Output/media/package directories must be fresh; use the runner output option and update validator evidence paths for a new accepted run. [Fixture identities](prefs-recovery-media.json), [execution records](emulator/recovery-r22-copy-final/execution.json), [engine manifest](emulator/emulator-deadline-build.json).

SIGKILL discards guest filesystem state without a normal emulator shutdown. The host filesystem/page cache remains running; this does not simulate a physical drive or host power failure. Tests stop at selected operation boundaries, not every instruction or torn-sector boundary. OFS is the tested filesystem. The utility does not repair arbitrary filesystem hash-chain corruption in older damaged images. Quarantined partial files can trigger unADF data-block warnings; the valid main snapshot and embedded program bytes are verified independently. Handler/drive flush-error injection, disk-full behavior and concurrent access remain open; use one process at a time for a given preference file. FNV-1a is an integrity checksum, not authentication. Existing physical-ROM delivery, accelerator MMU, NCR LUN/protocol and broader software limitations remain unchanged.

## Accepted run evidence

| Run | Checks | Outcome |
|---|---:|---|
| [ncr-edges-edges-edges](emulator/recovery-r22-copy-final/ncr-edges-edges-edges/run.json) | 20 | completed pass |
| [ncr-nommu-persist-cold](emulator/recovery-r22-copy-final/ncr-nommu-persist-cold/run.json) | 10 | completed pass |
| [ncr-nommu-persist-warm](emulator/recovery-r22-copy-final/ncr-nommu-persist-warm/run.json) | 41 | completed pass |
| [ncr-persist-cold](emulator/recovery-r22-copy-final/ncr-persist-cold/run.json) | 10 | completed pass |
| [ncr-persist-warm](emulator/recovery-r22-copy-final/ncr-persist-warm/run.json) | 41 | completed pass |
| [ncr-recover-recover-backup-removed-cut](emulator/recovery-r22-copy-final/ncr-recover-recover-backup-removed-cut/run.json) | 5 | intentional SIGKILL; restoration paired |
| [ncr-recover-recover-backup-removed-restore](emulator/recovery-r22-copy-final/ncr-recover-recover-backup-removed-restore/run.json) | 14 | completed pass |
| [ncr-recover-recover-copied-cut](emulator/recovery-r22-copy-final/ncr-recover-recover-copied-cut/run.json) | 5 | intentional SIGKILL; restoration paired |
| [ncr-recover-recover-copied-restore](emulator/recovery-r22-copy-final/ncr-recover-recover-copied-restore/run.json) | 14 | completed pass |
| [ncr-recover-recover-quarantine-cut](emulator/recovery-r22-copy-final/ncr-recover-recover-quarantine-cut/run.json) | 5 | intentional SIGKILL; restoration paired |
| [ncr-recover-recover-quarantine-restore](emulator/recovery-r22-copy-final/ncr-recover-recover-quarantine-restore/run.json) | 14 | completed pass |
| [ncr-recover-recover-restored-cut](emulator/recovery-r22-copy-final/ncr-recover-recover-restored-cut/run.json) | 5 | intentional SIGKILL; restoration paired |
| [ncr-recover-recover-restored-restore](emulator/recovery-r22-copy-final/ncr-recover-recover-restored-restore/run.json) | 14 | completed pass |
| [ncr-recover-recover-temp-removed-cut](emulator/recovery-r22-copy-final/ncr-recover-recover-temp-removed-cut/run.json) | 5 | intentional SIGKILL; restoration paired |
| [ncr-recover-recover-temp-removed-restore](emulator/recovery-r22-copy-final/ncr-recover-recover-temp-removed-restore/run.json) | 14 | completed pass |
| [ncr-save-backup-copied-cut](emulator/recovery-r22-copy-final/ncr-save-backup-copied-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [ncr-save-backup-copied-restore](emulator/recovery-r22-copy-final/ncr-save-backup-copied-restore/run.json) | 14 | completed pass |
| [ncr-save-backup-flushed-cut](emulator/recovery-r22-copy-final/ncr-save-backup-flushed-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [ncr-save-backup-flushed-restore](emulator/recovery-r22-copy-final/ncr-save-backup-flushed-restore/run.json) | 14 | completed pass |
| [ncr-save-backup-removed-cut](emulator/recovery-r22-copy-final/ncr-save-backup-removed-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [ncr-save-backup-removed-restore](emulator/recovery-r22-copy-final/ncr-save-backup-removed-restore/run.json) | 14 | completed pass |
| [ncr-save-before-temp-cut](emulator/recovery-r22-copy-final/ncr-save-before-temp-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [ncr-save-before-temp-restore](emulator/recovery-r22-copy-final/ncr-save-before-temp-restore/run.json) | 14 | completed pass |
| [ncr-save-done-cut](emulator/recovery-r22-copy-final/ncr-save-done-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [ncr-save-done-restore](emulator/recovery-r22-copy-final/ncr-save-done-restore/run.json) | 14 | completed pass |
| [ncr-save-main-copied-cut](emulator/recovery-r22-copy-final/ncr-save-main-copied-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [ncr-save-main-copied-restore](emulator/recovery-r22-copy-final/ncr-save-main-copied-restore/run.json) | 14 | completed pass |
| [ncr-save-main-flushed-cut](emulator/recovery-r22-copy-final/ncr-save-main-flushed-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [ncr-save-main-flushed-restore](emulator/recovery-r22-copy-final/ncr-save-main-flushed-restore/run.json) | 14 | completed pass |
| [ncr-save-main-removed-cut](emulator/recovery-r22-copy-final/ncr-save-main-removed-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [ncr-save-main-removed-restore](emulator/recovery-r22-copy-final/ncr-save-main-removed-restore/run.json) | 14 | completed pass |
| [ncr-save-partial-temp-cut](emulator/recovery-r22-copy-final/ncr-save-partial-temp-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [ncr-save-partial-temp-restore](emulator/recovery-r22-copy-final/ncr-save-partial-temp-restore/run.json) | 14 | completed pass |
| [ncr-save-temp-closed-cut](emulator/recovery-r22-copy-final/ncr-save-temp-closed-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [ncr-save-temp-closed-restore](emulator/recovery-r22-copy-final/ncr-save-temp-closed-restore/run.json) | 14 | completed pass |
| [ncr-save-temp-flushed-cut](emulator/recovery-r22-copy-final/ncr-save-temp-flushed-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [ncr-save-temp-flushed-restore](emulator/recovery-r22-copy-final/ncr-save-temp-flushed-restore/run.json) | 14 | completed pass |
| [wd-edges-edges-edges](emulator/recovery-r22-copy-final/wd-edges-edges-edges/run.json) | 20 | completed pass |
| [wd-lun1-persist-cold](emulator/recovery-r22-copy-final/wd-lun1-persist-cold/run.json) | 10 | completed pass |
| [wd-lun1-persist-warm](emulator/recovery-r22-copy-final/wd-lun1-persist-warm/run.json) | 41 | completed pass |
| [wd-persist-cold](emulator/recovery-r22-copy-final/wd-persist-cold/run.json) | 10 | completed pass |
| [wd-persist-warm](emulator/recovery-r22-copy-final/wd-persist-warm/run.json) | 41 | completed pass |
| [wd-recover-recover-backup-removed-cut](emulator/recovery-r22-copy-final/wd-recover-recover-backup-removed-cut/run.json) | 5 | intentional SIGKILL; restoration paired |
| [wd-recover-recover-backup-removed-restore](emulator/recovery-r22-copy-final/wd-recover-recover-backup-removed-restore/run.json) | 14 | completed pass |
| [wd-recover-recover-copied-cut](emulator/recovery-r22-copy-final/wd-recover-recover-copied-cut/run.json) | 5 | intentional SIGKILL; restoration paired |
| [wd-recover-recover-copied-restore](emulator/recovery-r22-copy-final/wd-recover-recover-copied-restore/run.json) | 14 | completed pass |
| [wd-recover-recover-quarantine-cut](emulator/recovery-r22-copy-final/wd-recover-recover-quarantine-cut/run.json) | 5 | intentional SIGKILL; restoration paired |
| [wd-recover-recover-quarantine-restore](emulator/recovery-r22-copy-final/wd-recover-recover-quarantine-restore/run.json) | 14 | completed pass |
| [wd-recover-recover-restored-cut](emulator/recovery-r22-copy-final/wd-recover-recover-restored-cut/run.json) | 5 | intentional SIGKILL; restoration paired |
| [wd-recover-recover-restored-restore](emulator/recovery-r22-copy-final/wd-recover-recover-restored-restore/run.json) | 14 | completed pass |
| [wd-recover-recover-temp-removed-cut](emulator/recovery-r22-copy-final/wd-recover-recover-temp-removed-cut/run.json) | 5 | intentional SIGKILL; restoration paired |
| [wd-recover-recover-temp-removed-restore](emulator/recovery-r22-copy-final/wd-recover-recover-temp-removed-restore/run.json) | 14 | completed pass |
| [wd-save-backup-copied-cut](emulator/recovery-r22-copy-final/wd-save-backup-copied-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [wd-save-backup-copied-restore](emulator/recovery-r22-copy-final/wd-save-backup-copied-restore/run.json) | 14 | completed pass |
| [wd-save-backup-flushed-cut](emulator/recovery-r22-copy-final/wd-save-backup-flushed-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [wd-save-backup-flushed-restore](emulator/recovery-r22-copy-final/wd-save-backup-flushed-restore/run.json) | 14 | completed pass |
| [wd-save-backup-removed-cut](emulator/recovery-r22-copy-final/wd-save-backup-removed-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [wd-save-backup-removed-restore](emulator/recovery-r22-copy-final/wd-save-backup-removed-restore/run.json) | 14 | completed pass |
| [wd-save-before-temp-cut](emulator/recovery-r22-copy-final/wd-save-before-temp-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [wd-save-before-temp-restore](emulator/recovery-r22-copy-final/wd-save-before-temp-restore/run.json) | 14 | completed pass |
| [wd-save-done-cut](emulator/recovery-r22-copy-final/wd-save-done-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [wd-save-done-restore](emulator/recovery-r22-copy-final/wd-save-done-restore/run.json) | 14 | completed pass |
| [wd-save-main-copied-cut](emulator/recovery-r22-copy-final/wd-save-main-copied-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [wd-save-main-copied-restore](emulator/recovery-r22-copy-final/wd-save-main-copied-restore/run.json) | 14 | completed pass |
| [wd-save-main-flushed-cut](emulator/recovery-r22-copy-final/wd-save-main-flushed-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [wd-save-main-flushed-restore](emulator/recovery-r22-copy-final/wd-save-main-flushed-restore/run.json) | 14 | completed pass |
| [wd-save-main-removed-cut](emulator/recovery-r22-copy-final/wd-save-main-removed-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [wd-save-main-removed-restore](emulator/recovery-r22-copy-final/wd-save-main-removed-restore/run.json) | 14 | completed pass |
| [wd-save-partial-temp-cut](emulator/recovery-r22-copy-final/wd-save-partial-temp-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [wd-save-partial-temp-restore](emulator/recovery-r22-copy-final/wd-save-partial-temp-restore/run.json) | 14 | completed pass |
| [wd-save-temp-closed-cut](emulator/recovery-r22-copy-final/wd-save-temp-closed-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [wd-save-temp-closed-restore](emulator/recovery-r22-copy-final/wd-save-temp-closed-restore/run.json) | 14 | completed pass |
| [wd-save-temp-flushed-cut](emulator/recovery-r22-copy-final/wd-save-temp-flushed-cut/run.json) | 7 | intentional SIGKILL; restoration paired |
| [wd-save-temp-flushed-restore](emulator/recovery-r22-copy-final/wd-save-temp-flushed-restore/run.json) | 14 | completed pass |
