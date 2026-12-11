"""Package r23 diagnostic utility; preserve the exact unchanged ROM banks."""
from pathlib import Path
import json,shutil
from prepare_prefs_failure_media import ROOT,sha
def main():
    media=json.loads((ROOT/'analysis/prefs-failure-media.json').read_text());old=ROOT/'artifacts/recovery-r22';out=ROOT/'artifacts/prefs-r23'
    shutil.copytree(old,out)
    for name in ('scsi_prefs.c','native_scsi_deadlines.h'):
        assert sha(ROOT/'tools'/name)==media['source_sha256'][name];shutil.copyfile(ROOT/'tools'/name,out/'sources'/name)
    utility=media['binaries']['SCSIPrefs'];assert sha(Path(utility['path']))==utility['sha256'];shutil.copyfile(utility['path'],out/'SCSIPrefs')
    manifest=json.loads((old/'SCSIPrefs-manifest.json').read_text())
    manifest.update(date='2026-11-21',milestone='r23 first-save and failed-barrier validation',binary_sha256=utility['sha256'],
        source_files={name:media['source_sha256'][name] for name in ('scsi_prefs.c','native_scsi_deadlines.h')},
        recipe='tools/prepare_prefs_failure_media.py; tools/package_prefs_failures.py',
        fault_injection='Test binary only: before/after failure returns and reserved-sector drive-failure arming. No test binary in release.')
    for name,identity in manifest['rom_banks'].items():assert sha(out/name)==identity
    (out/'SCSIPrefs-manifest.json').write_text(json.dumps(manifest,indent=2))
    guide=(out/'SCSIPrefs-README.md').read_text().replace('SCSIPrefs r22','SCSIPrefs r23')
    guide=guide.replace('Handler/drive flush-failure injection remains\nfuture work.','One-shot SCSI cache-flush failure propagation through OFS ACTION_FLUSH is tested\non both native controllers. Persistent/transport/metadata-write flush failures\nremain outside this milestone.')
    guide+='''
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
'''
    (out/'SCSIPrefs-README.md').write_text(guide)
    print(json.dumps(manifest,indent=2))
if __name__=='__main__':main()
