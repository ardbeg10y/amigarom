"""Package the exact tested utility alongside the r21 ROM banks."""
from pathlib import Path
import hashlib,json,shutil
ROOT=Path(__file__).resolve().parent.parent
metadata=json.loads((ROOT/'analysis/scsi-prefs-media.json').read_text())
out=ROOT/'artifacts/prefs-r21';sources=out/'sources';sources.mkdir(exist_ok=True)
for name in ('scsi_prefs.c','native_scsi_deadlines.h'):
    data=(ROOT/'tools'/name).read_bytes()
    assert hashlib.sha256(data).hexdigest()==metadata['source_sha256'][name]
    (sources/name).write_bytes(data)
binary=metadata['binaries']['SCSIPrefs'];data=Path(binary['path']).read_bytes()
assert hashlib.sha256(data).hexdigest()==binary['sha256']
(out/'SCSIPrefs').write_bytes(data)
for model,device in [('a3000','scsi_a3000.device'),('a4000t','scsi_a4000t.device')]:
    (out/(model+'.prefs.example')).write_text(f'AMIGAROM-SCSI 1\n{device} 0 2000 2000 2000\n')
instructions='''# SCSIPrefs

Copy SCSIPrefs to C: on your writable Amiga boot disk. The program requests a
32 KiB stack automatically. These commands use the private native WD/NCR ABI.

For A3000 target 0 / LUN 0:

```
C:SCSIPrefs show scsi_a3000.device 0
C:SCSIPrefs set scsi_a3000.device 0 4000 700 900
C:SCSIPrefs save S:SCSI.prefs scsi_a3000.device 0
```

For A4000T use scsi_a4000t.device. WD unit numbers are target + 10 * LUN;
NCR currently supports units 0–6 at LUN 0. Save additional units with the same
file path to merge them; saving an existing unit replaces only that record.

Add this line to S:Startup-Sequence after DOS/assigns are available:

```
C:SCSIPrefs load S:SCSI.prefs
```

Values are read, write and flush milliseconds: 20–120000, with zero selecting
the 2000-ms default. `set` changes runtime policy; `save` records current effective
settings. A valid file begins with AMIGAROM-SCSI 1 and contains one supported
device/unit/three-value record per line. LF and CRLF are accepted. The separate
example files each refer to one machine; use the appropriate one, not both.

Load validates the whole file and opens/queries every listed unit before
changing policy. A missing unit, unknown device, invalid range, duplicate or
malformed record fails without applying earlier records. Application/read-back
failures trigger best-effort rollback, with an explicit error if rollback fails.

Save writes a temporary file, closes it, replaces the old file through a backup
rename, removes the backup, then asks the filesystem handler to flush the volume.
It refuses existing .tmp/.bak recovery files or malformed existing preferences.
Inspect recovery files after an interrupted save; this is not a crash-journal
or a guarantee against physical power loss. Use one configuration writer at a
time. Settings take effect after startup loading; initial ROM discovery/boot
continues to use defaults. They are not a whole-request queue/retry deadline.

The utility returns 0 for success and 20 for failure. Original utility source is
MIT licensed; the ABI header retains APL 1.1 and linked AROS runtime components
retain their upstream notices. ROM/source license notices are included separately.
'''
(out/'SCSIPrefs-README.md').write_text(instructions)
manifest=dict(date='2026-11-19',binary='SCSIPrefs',binary_sha256=binary['sha256'],
    source_files={name:metadata['source_sha256'][name] for name in ('scsi_prefs.c','native_scsi_deadlines.h')},
    source_license='Original utility MIT; ABI header APL 1.1; linked AROS runtime retains upstream licenses.',
    compiler=json.loads((out/'build-manifest.json').read_text())['compiler'],
    recipe='tools/prepare_prefs_media.py and tools/package_scsi_prefs.py',
    scope='Disk-backed, post-DOS startup restore; no ROM/NVRAM writes; at most 16 records and fewer than 4096 file bytes.')
(out/'SCSIPrefs-manifest.json').write_text(json.dumps(manifest,indent=2))
print('Packaged the exact tested SCSIPrefs binary and source')
