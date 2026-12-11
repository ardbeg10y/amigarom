"""Freeze the tested r22 utility with unchanged, previously validated r21 ROMs."""
from pathlib import Path
import hashlib,json,shutil
ROOT=Path(__file__).resolve().parent.parent
def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def main():
    metadata=json.loads((ROOT/'analysis/prefs-recovery-media.json').read_text())
    out=ROOT/'artifacts/recovery-r22';out.mkdir(exist_ok=False)
    old=ROOT/'artifacts/prefs-r21'
    for name in ('aros-amiga-m68k-rom.bin','aros-amiga-m68k-ext.bin','aros-amiga-m68k-reloc.elf.map','AROS-LICENSE.txt','CDFS-NOTICE.txt','NCR-NOTICE.txt'):
        shutil.copyfile(old/name,out/name);assert sha(out/name)==sha(old/name)
    shutil.copytree(old/'cdtv',out/'cdtv')
    shutil.copyfile(old/'build-manifest.json',out/'rom-build-manifest.json')
    (out/'sources').mkdir()
    for name in ('scsi_prefs.c','native_scsi_deadlines.h'):
        assert sha(ROOT/'tools'/name)==metadata['source_sha256'][name]
        shutil.copyfile(ROOT/'tools'/name,out/'sources'/name)
    binary=metadata['binaries']['SCSIPrefs'];assert sha(Path(binary['path']))==binary['sha256']
    shutil.copyfile(binary['path'],out/'SCSIPrefs')
    for model in ('a3000','a4000t'):shutil.copyfile(old/(model+'.prefs.example'),out/(model+'.prefs.example'))
    manifest=dict(date='2026-11-19',milestone='r22 interrupted-save recovery',rom_banks_reused_from='artifacts/prefs-r21',
        rom_banks={name:sha(out/name) for name in ('aros-amiga-m68k-rom.bin','aros-amiga-m68k-ext.bin')},
        binary='SCSIPrefs',binary_sha256=binary['sha256'],source_files={name:metadata['source_sha256'][name] for name in ('scsi_prefs.c','native_scsi_deadlines.h')},
        source_license='Original utility MIT; ABI header APL 1.1; linked AROS runtime retains upstream licenses.',
        recipe='tools/prepare_recovery_media.py; tools/package_recovery_prefs.py',
        fault_injection='Only SCSIPrefsTest has SCSIPREFS_TEST; it is not distributed in this package.')
    (out/'SCSIPrefs-manifest.json').write_text(json.dumps(manifest,indent=2))
    (out/'SCSIPrefs-README.md').write_text('''# SCSIPrefs r22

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
Concurrent access is unsupported. Handler/drive flush-failure injection remains
future work. The ABI remains private and per command attempt, not a queue/retry
budget. ROM banks are byte-for-byte copies of r21; this milestone changes the
disk utility only. No crash-hook binary is included in this package.

Original utility: MIT; ABI header: APL 1.1. Linked runtime/upstream ROM components
retain their notices; see the included source and ROM notices.
''')
    print(json.dumps(manifest,indent=2))
if __name__=='__main__':main()
