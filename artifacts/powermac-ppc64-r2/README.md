# AROS PPC64 for Power Mac G5

From WSL, run `bash boot-qemu.sh` in this directory. The launcher runs QEMU `mac99,via=pmu` with a PowerPC 970FX and opens the AROS serial shell. The workspace’s OpenBIOS is the default. Set `OPENBIOS_PPC` to its path if needed. The manifest records the tested firmware hash.

Add `--disk /path/to/disk.img` to attach a raw disk image through the emulated SiI3112 controller. The default uses a temporary QEMU overlay and mounts the disk read-only in AROS. Add `--write` when you intend to save changes to the supplied image.

At the shell, assign the libraries and run the utility with the preference file path. This example assumes a FAT volume named `AROSFAT`.

```text
RAM:C/Assign LIBS: RAM:Libs
RAM:C/SCSIPrefs check AROSFAT:SCSI.prefs
RAM:C/SCSIPrefs recover AROSFAT:SCSI.prefs
```

Recovery needs a writable volume that supports `ACTION_FLUSH`. `kernel-qemu` is the QEMU loader image. `kernel.elf64` is the native big-endian PPC64 link output for debugging. See the [FAT validation report](../../analysis/POWERMAC-PPC64-FAT.md) for the tested failure cases and restart evidence.
