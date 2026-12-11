# SCSIPrefs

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
