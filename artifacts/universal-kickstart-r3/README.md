# AROS Universal Kickstart r3

Select a ROM image for your model in FS-UAE.

| Amiga | Kickstart image |
| --- | --- |
| A500, A500+, A600, A1000, A1200, A2000, A3000, A4000, A4000T and CD32 | [aros-universal-kickstart.rom](aros-universal-kickstart.rom) |
| CDTV | [aros-cdtv-kickstart.rom](aros-cdtv-kickstart.rom) |

Set `kickstart_file` to the selected image and leave `kickstart_ext_file`
empty. Both images are 1 MiB UAE combined ROMs. The shared image maps the
extension at `$E00000` and CDTV maps it at `$F00000`. Both boot from the main
bank at `$F80000`. [FS-UAE ROM settings](https://fs-uae.net/docs/kickstart-roms/).

r3 fixes floppy media-change notifications, invalidates cached data on
removal and rejects stale extended reads and writes before transfer. CD32
now returns a no-disc error to active CD audio requests when the disc is
ejected. [Disc operation tests](../../analysis/DISC-OPERATIONS.md).

Use the workspace's patched FS-UAE for repeated CD32 swaps. Stock
FS-UAE 3.2.35 can return cached sectors from the previous disc.
[FS-UAE cache patch and build instructions](../../emulator-patches/README.md).

~~~ini
[fs-uae]
amiga_model = A500
kickstart_file = /path/to/aros-universal-kickstart.rom
floppy_drive_0 = /path/to/boot.adf
~~~

The A1000 emulator loads the full image directly. Original A1000 Kickstart
disk loading and physical ROM sockets still need validation. Power Mac G5
systems use the [native PPC64 AROS image](../powermac-ppc64-r4/README.md).

[Compatibility matrix](../../analysis/UNIVERSAL-KICKSTART.md) ·
[SCSIPrefs setup](SCSIPrefs-README.md) · [ROM hashes](manifest.json) ·
[AROS source and patch identities](aros-build-manifest.json) ·
[CDTV build identities](cdtv-build-manifest.json).
