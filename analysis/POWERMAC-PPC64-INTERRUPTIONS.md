# Interrupted SCSIPrefs recovery on PPC64 FAT

The `powermac-ppc64-r3` suite exercised interruption and retry on QEMU `mac99` with a PowerPC 970FX. Each case used a disposable FAT16 disk on the emulated SiI3112 SATA controller. Seven cases provided an older valid backup and a newer sealed temporary snapshot. Two cases supplied the sealed temporary snapshot alone. [Boot package](../artifacts/powermac-ppc64-r3/README.md) · [Manifest](../artifacts/powermac-ppc64-r3/manifest.json).

| Recovery checkpoint | Backup plus temporary | Temporary alone |
|---|---|---|
| Before examining candidates | Pass | |
| After flushing the damaged main file to quarantine | Pass | |
| After creating the destination, before writing to it | Pass | Pass |
| After writing and closing the destination, before the volume flush | Pass | Pass |
| After flushing the restored main file | Pass | |
| After removing the temporary file, before cleanup flush | Pass | |
| After removing the backup, before cleanup flush | Pass | |

The test utility acknowledged the requested checkpoint and blocked. The host sent SIGKILL, checked QEMU’s exit status, saved the interrupted image and booted an exact copy in a fresh process. The production utility recovered the expected snapshot byte for byte. Backup cases kept the older committed settings. Temporary-only cases restored the sealed replacement. Each retry preserved the original quarantine, removed staging entries and allowed a second recovery invocation. [Example cut](../artifacts/powermac-ppc64-r3/evidence/backup-copy-opened-cut.log) · [Retry](../artifacts/powermac-ppc64-r3/evidence/backup-copy-opened-retry.log).

A final read-only boot in every case verified the recovered files and the absence of staging entries. Each disk hash matched before and after that boot, and all nine `fsck.fat -vn` audits passed. The original 32 guest checks also passed. The full run contains **32 launches and 122 guest checks**, including the nine intentional interruptions. [Example read-only boot](../artifacts/powermac-ppc64-r3/evidence/temp-copy-opened-cold.log) · [Example FAT audit](../artifacts/powermac-ppc64-r3/evidence/temp-copy-opened-filesystem-audit.log).

The suite tests guest filesystem interruption at DOS operation boundaries. The host and its storage remain powered through each cut. Physical power-loss durability, torn-sector behavior and physical G5 storage remain open.

To reproduce, use the workspace’s MACPPC SDK from WSL and a fresh output directory.

```sh
python3 tools/build_ppc64_boot.py --accept-updated-inputs --output /tmp/amigarom-ppc64-cut-new
```

The output retains the post-cut and repaired disk images alongside the console logs. The optional `--package` argument copies the tested boot image, manifest and logs into a fresh directory. [Previous FAT disk-full and short-write report](POWERMAC-PPC64-FAT.md).
