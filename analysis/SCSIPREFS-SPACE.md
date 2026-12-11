# SCSIPrefs disk-full and short-write recovery

Tested 23 November 2026 on A3000 and A4000T with NTSC timing. All **64 emulator launches passed 570 guest checks**. The suite covers 14 real OFS out-of-space failures and 18 injected short writes. Each case ends with a fresh emulator process loading the recovered settings.

An interrupted copy could leave a partial destination in place after the utility returned failure. When a damaged main file had already been quarantined, recovery refused to overwrite that quarantine and the partial main blocked retry. The utility now closes and removes the incomplete destination it created and keeps the source snapshot intact. It reports the step and DOS error, and flags cleanup errors for inspection. A short legacy version-1 copy can end at a valid record boundary, so cleanup also prevents a well-formed prefix from replacing the complete source during retry.

The guest filled actual OFS partitions through DOS writes, checked the remaining free blocks, and ran the release utility against budgets of zero to three blocks. Exhaustion reached temporary file creation, header writing, backup copying, first-save main creation and backup restoration. OFS reported DOS error 221 for file creation and 103 for the tested data-block allocation failures. After freeing the filler blocks, the guest recovered the complete source or retried a first save, then wrote and loaded the expected final configuration.

The test utility injects a positive short result by writing a prefix of the requested bytes. It exercises the temporary header and body, backup and main copies, and recovery from sealed backup, sealed temporary and legacy backup files. The legacy case writes one complete record from a two-record file. Both models verify that the failed operation leaves live settings intact, the recovered records are complete, and a peer disk remains byte-identical. The host audits the snapshots, directory entries, quarantine, program identities and exact disk lineage into the fresh process.

The initial pilots used partitions too small for the host extractor to recognize. The audited suite uses 4 MiB RDB images with preallocated filler files, then exhausts the remaining blocks in the guest. The host extractor emits data-block warnings for the empty test stage marker. File-specific extraction reproduced those warnings on the marker, and the preference snapshot extracted with the expected bytes.

Physical power loss during an incomplete copy, repeated storage transport errors and hard errors while removing a partial file remain open. The tests model short writes at the utility’s DOS write boundary and use actual filesystem exhaustion for the disk-full cases.

Run `tools/run_prefs_space.py --output prefs-r24-audited --jobs 8` from WSL as root with the pinned SDK and FS-UAE. The output and media directories must be fresh. Run `tools/write_prefs_space_report.py` to audit and publish the accepted evidence.

[Release package](../artifacts/prefs-r24/) · [Previous flush-error report](SCSIPREFS-FAILURES.md) · [Initial failing short writes](emulator/prefs-r24-pilot/) · [Fixture identities](emulator/prefs-r24-audited/media.json) · [Machine-readable validation](emulator/prefs-space.json) · [TODO](../TODO.md)

| Fixture | Phase | Checks |
|---|---|---:|
| [ncr-first-0](emulator/prefs-r24-audited/ncr-first-0-test/run.json) | test | 12 |
| [ncr-first-0](emulator/prefs-r24-audited/ncr-first-0-restart/run.json) | restart | 5 |
| [ncr-first-1](emulator/prefs-r24-audited/ncr-first-1-test/run.json) | test | 12 |
| [ncr-first-1](emulator/prefs-r24-audited/ncr-first-1-restart/run.json) | restart | 5 |
| [ncr-first-2](emulator/prefs-r24-audited/ncr-first-2-test/run.json) | test | 13 |
| [ncr-first-2](emulator/prefs-r24-audited/ncr-first-2-restart/run.json) | restart | 5 |
| [ncr-first-main-copy](emulator/prefs-r24-audited/ncr-first-main-copy-test/run.json) | test | 11 |
| [ncr-first-main-copy](emulator/prefs-r24-audited/ncr-first-main-copy-restart/run.json) | restart | 5 |
| [ncr-first-temp-body](emulator/prefs-r24-audited/ncr-first-temp-body-test/run.json) | test | 10 |
| [ncr-first-temp-body](emulator/prefs-r24-audited/ncr-first-temp-body-restart/run.json) | restart | 5 |
| [ncr-first-temp-header](emulator/prefs-r24-audited/ncr-first-temp-header-test/run.json) | test | 10 |
| [ncr-first-temp-header](emulator/prefs-r24-audited/ncr-first-temp-header-restart/run.json) | restart | 5 |
| [ncr-recover-bad-0](emulator/prefs-r24-audited/ncr-recover-bad-0-test/run.json) | test | 16 |
| [ncr-recover-bad-0](emulator/prefs-r24-audited/ncr-recover-bad-0-restart/run.json) | restart | 5 |
| [ncr-recover-bad-1](emulator/prefs-r24-audited/ncr-recover-bad-1-test/run.json) | test | 16 |
| [ncr-recover-bad-1](emulator/prefs-r24-audited/ncr-recover-bad-1-restart/run.json) | restart | 5 |
| [ncr-recover-bad-recover-copy](emulator/prefs-r24-audited/ncr-recover-bad-recover-copy-test/run.json) | test | 14 |
| [ncr-recover-bad-recover-copy](emulator/prefs-r24-audited/ncr-recover-bad-recover-copy-restart/run.json) | restart | 5 |
| [ncr-recover-legacy-recover-copy](emulator/prefs-r24-audited/ncr-recover-legacy-recover-copy-test/run.json) | test | 13 |
| [ncr-recover-legacy-recover-copy](emulator/prefs-r24-audited/ncr-recover-legacy-recover-copy-restart/run.json) | restart | 5 |
| [ncr-recover-temp-recover-copy](emulator/prefs-r24-audited/ncr-recover-temp-recover-copy-test/run.json) | test | 13 |
| [ncr-recover-temp-recover-copy](emulator/prefs-r24-audited/ncr-recover-temp-recover-copy-restart/run.json) | restart | 5 |
| [ncr-replace-0](emulator/prefs-r24-audited/ncr-replace-0-test/run.json) | test | 14 |
| [ncr-replace-0](emulator/prefs-r24-audited/ncr-replace-0-restart/run.json) | restart | 5 |
| [ncr-replace-3](emulator/prefs-r24-audited/ncr-replace-3-test/run.json) | test | 14 |
| [ncr-replace-3](emulator/prefs-r24-audited/ncr-replace-3-restart/run.json) | restart | 5 |
| [ncr-replace-backup-copy](emulator/prefs-r24-audited/ncr-replace-backup-copy-test/run.json) | test | 13 |
| [ncr-replace-backup-copy](emulator/prefs-r24-audited/ncr-replace-backup-copy-restart/run.json) | restart | 5 |
| [ncr-replace-main-copy](emulator/prefs-r24-audited/ncr-replace-main-copy-test/run.json) | test | 12 |
| [ncr-replace-main-copy](emulator/prefs-r24-audited/ncr-replace-main-copy-restart/run.json) | restart | 5 |
| [ncr-replace-temp-body](emulator/prefs-r24-audited/ncr-replace-temp-body-test/run.json) | test | 12 |
| [ncr-replace-temp-body](emulator/prefs-r24-audited/ncr-replace-temp-body-restart/run.json) | restart | 5 |
| [wd-first-0](emulator/prefs-r24-audited/wd-first-0-test/run.json) | test | 12 |
| [wd-first-0](emulator/prefs-r24-audited/wd-first-0-restart/run.json) | restart | 5 |
| [wd-first-1](emulator/prefs-r24-audited/wd-first-1-test/run.json) | test | 12 |
| [wd-first-1](emulator/prefs-r24-audited/wd-first-1-restart/run.json) | restart | 5 |
| [wd-first-2](emulator/prefs-r24-audited/wd-first-2-test/run.json) | test | 13 |
| [wd-first-2](emulator/prefs-r24-audited/wd-first-2-restart/run.json) | restart | 5 |
| [wd-first-main-copy](emulator/prefs-r24-audited/wd-first-main-copy-test/run.json) | test | 11 |
| [wd-first-main-copy](emulator/prefs-r24-audited/wd-first-main-copy-restart/run.json) | restart | 5 |
| [wd-first-temp-body](emulator/prefs-r24-audited/wd-first-temp-body-test/run.json) | test | 10 |
| [wd-first-temp-body](emulator/prefs-r24-audited/wd-first-temp-body-restart/run.json) | restart | 5 |
| [wd-first-temp-header](emulator/prefs-r24-audited/wd-first-temp-header-test/run.json) | test | 10 |
| [wd-first-temp-header](emulator/prefs-r24-audited/wd-first-temp-header-restart/run.json) | restart | 5 |
| [wd-recover-bad-0](emulator/prefs-r24-audited/wd-recover-bad-0-test/run.json) | test | 16 |
| [wd-recover-bad-0](emulator/prefs-r24-audited/wd-recover-bad-0-restart/run.json) | restart | 5 |
| [wd-recover-bad-1](emulator/prefs-r24-audited/wd-recover-bad-1-test/run.json) | test | 16 |
| [wd-recover-bad-1](emulator/prefs-r24-audited/wd-recover-bad-1-restart/run.json) | restart | 5 |
| [wd-recover-bad-recover-copy](emulator/prefs-r24-audited/wd-recover-bad-recover-copy-test/run.json) | test | 14 |
| [wd-recover-bad-recover-copy](emulator/prefs-r24-audited/wd-recover-bad-recover-copy-restart/run.json) | restart | 5 |
| [wd-recover-legacy-recover-copy](emulator/prefs-r24-audited/wd-recover-legacy-recover-copy-test/run.json) | test | 13 |
| [wd-recover-legacy-recover-copy](emulator/prefs-r24-audited/wd-recover-legacy-recover-copy-restart/run.json) | restart | 5 |
| [wd-recover-temp-recover-copy](emulator/prefs-r24-audited/wd-recover-temp-recover-copy-test/run.json) | test | 13 |
| [wd-recover-temp-recover-copy](emulator/prefs-r24-audited/wd-recover-temp-recover-copy-restart/run.json) | restart | 5 |
| [wd-replace-0](emulator/prefs-r24-audited/wd-replace-0-test/run.json) | test | 14 |
| [wd-replace-0](emulator/prefs-r24-audited/wd-replace-0-restart/run.json) | restart | 5 |
| [wd-replace-3](emulator/prefs-r24-audited/wd-replace-3-test/run.json) | test | 14 |
| [wd-replace-3](emulator/prefs-r24-audited/wd-replace-3-restart/run.json) | restart | 5 |
| [wd-replace-backup-copy](emulator/prefs-r24-audited/wd-replace-backup-copy-test/run.json) | test | 13 |
| [wd-replace-backup-copy](emulator/prefs-r24-audited/wd-replace-backup-copy-restart/run.json) | restart | 5 |
| [wd-replace-main-copy](emulator/prefs-r24-audited/wd-replace-main-copy-test/run.json) | test | 12 |
| [wd-replace-main-copy](emulator/prefs-r24-audited/wd-replace-main-copy-restart/run.json) | restart | 5 |
| [wd-replace-temp-body](emulator/prefs-r24-audited/wd-replace-temp-body-test/run.json) | test | 12 |
| [wd-replace-temp-body](emulator/prefs-r24-audited/wd-replace-temp-body-restart/run.json) | restart | 5 |
