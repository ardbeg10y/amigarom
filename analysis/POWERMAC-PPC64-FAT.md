# PPC64 SATA FAT recovery

The `powermac-ppc64-r2` package passed **32 native guest checks** across the release and validation boots on QEMU `mac99` with a PowerPC 970FX. The new cases exercise a full FAT16 volume and a short destination write behind the emulated SiI3112 controller and the MACPPC K2 test bridge. [Package and launch instructions](../artifacts/powermac-ppc64-r2/README.md) · [Build manifest](../artifacts/powermac-ppc64-r2/manifest.json).

- The guest filled the FAT volume through DOS writes, verified zero free sectors and observed error 221. The production utility reported the same error while restoring a snapshot. It preserved the sealed temporary source and the original quarantine, removed the partial destination, and recovered the exact snapshot after the filler file was deleted.
- The short-write test wrote the first complete record of a two-record legacy backup to the destination and returned a short byte count. Recovery removed the partial main and kept the full backup and quarantine. The production utility then restored both records.
- After AROS set the clean flag in both FAT copies, a fresh emulator process mounted the same image read-only and verified all restored files and staging cleanup. The image hash matched before and after that boot. A host `fsck.fat -vn` check passed and found six allocated data clusters for the six resulting files. [Failure console](../artifacts/powermac-ppc64-r2/evidence/fat-errors-serial.log) · [Restart console](../artifacts/powermac-ppc64-r2/evidence/restart-serial.log) · [Host FAT audit](../artifacts/powermac-ppc64-r2/evidence/fat-filesystem-audit.log).

The package launcher accepts `--disk RAW_IMAGE` with a temporary overlay and AROS writes disabled. The explicit `--write` option allows changes to that image. Separate launcher runs used a disposable disk whose path contained spaces and a comma. The default run preserved its hash. The writable run saved a marker file to the image. [Overlay launch log](../artifacts/powermac-ppc64-r2/evidence/launcher-overlay.log) · [Writable launch log](../artifacts/powermac-ppc64-r2/evidence/launcher-write.log).

To reproduce the guest and FAT audits, run the build in WSL with the existing MACPPC SDK and a fresh output directory.

```sh
python3 tools/build_ppc64_boot.py --accept-updated-inputs --output /tmp/amigarom-ppc64-fat-audit
```

Physical G5 boot and storage tests, power interruption while FAT metadata is being written, and a PPC64 backend for live SCSIPrefs controls remain open. [Original PPC64 build report](POWERMAC-PPC64.md).
