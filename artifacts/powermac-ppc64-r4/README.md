# AROS PPC64 r4 for Power Mac G5

From WSL, run `bash boot-qemu.sh` in this directory. The launcher opens the AROS
serial shell on QEMU `mac99,via=pmu` with a PowerPC 970FX. It uses the workspace's
OpenBIOS by default. Set `OPENBIOS_PPC` to use another path for the firmware
identified in the manifest.

Use `--disk /path/to/disk.img` to attach a raw disk image through the emulated
SiI3112 controller. The drive uses an overlay and AROS mounts it read-only by
default. Add `--write` to save changes to the image.

At the AROS shell, assign the included libraries and run SCSIPrefs. Replace
`AROSFAT:SCSI.prefs` with your file path.

```text
RAM:C/Assign LIBS: RAM:Libs
RAM:C/SCSIPrefs check AROSFAT:SCSI.prefs
RAM:C/SCSIPrefs recover AROSFAT:SCSI.prefs
```

Recovery needs a writable volume that implements `ACTION_FLUSH`. `kernel-qemu`
is the QEMU loader image. `kernel.elf64` is the native big-endian PPC64 link
output. [Optimization and regression report](../../analysis/POWERMAC-PPC64-OPTIMIZATION.md) ·
[Build and test manifest](manifest.json).
