# AROS Universal Kickstart r2

Select a ROM image for your model in FS-UAE.

| Amiga | Kickstart file |
| --- | --- |
| A500, A500+, A600, A1000, A1200, A2000, A3000, A4000, A4000T and CD32 | [aros-universal-kickstart.rom](aros-universal-kickstart.rom) |
| CDTV | [aros-cdtv-kickstart.rom](aros-cdtv-kickstart.rom) |

Set `kickstart_file` to the selected image and leave `kickstart_ext_file`
empty. Both images are 1 MiB UAE combined ROMs. CDTV uses its own image
because it maps the extension at `$F00000`. The shared image uses `$E00000`.
Both boot from the main bank at `$F80000`. [FS-UAE ROM settings](https://fs-uae.net/docs/kickstart-roms/).

This build preserves raster DMA state when blanking the system view and lets
programs keep their own second Copper list while the view is blank. The
original Alien Breed 3D CD32 release reaches its manual-code prompt.
[Game and demo tests](../../analysis/GAMES-AND-DEMOS.md) ·
[Source patch](../../patches/0022-amiga-display-handoff.patch).

Example A500 configuration. Replace the paths with your ROM and floppy.

~~~ini
[fs-uae]
amiga_model = A500
kickstart_file = /path/to/aros-universal-kickstart.rom
floppy_drive_0 = /path/to/boot.adf
~~~

The A1000 emulator loads the full ROM directly. Original A1000 Kickstart
disk loading and physical ROM sockets still need validation. Power Mac G5
systems boot the separate [native PPC64 AROS image](../powermac-ppc64-r4/README.md).

The package includes the classic SCSIPrefs utility.
[SCSIPrefs setup](SCSIPrefs-README.md) ·
[ROM hashes](manifest.json) · [AROS source and patch identities](aros-build-manifest.json) ·
[CDTV build identities](cdtv-build-manifest.json) ·
[Compatibility and reproduction](../../analysis/UNIVERSAL-KICKSTART.md).
