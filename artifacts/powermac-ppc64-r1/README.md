# AROS PPC64 for Power Mac G5

Boot the tested QEMU configuration from WSL using `bash boot-qemu.sh` in this directory. It targets `mac99,via=pmu` with a PowerPC 970FX and uses the previously tested OpenBIOS from the workspace. Set `OPENBIOS_PPC` to that firmware path when needed. The manifest records the firmware hash.

At the AROS prompt, run these commands with a preference file on a volume that supports `ACTION_FLUSH`.

```text
RAM:C/Assign LIBS: RAM:Libs
RAM:C/SCSIPrefs check FILE
RAM:C/SCSIPrefs recover FILE
```

`kernel-qemu` is the loader image. `kernel.elf64` is the native big-endian PPC64 link output for debugging. Physical G5 boot, other PPC64 boards and live SCSI deadline configuration still require platform work. The [compatibility report](../../analysis/POWERMAC-PPC64.md) describes the exact inputs and 20 native checks.
