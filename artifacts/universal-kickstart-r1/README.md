# AROS Universal Kickstart r1

Select one ROM file in FS-UAE and attach your boot floppy, hard disk or CD.

| Amiga | Kickstart file |
| --- | --- |
| A500, A500+, A600, A1000, A1200, A2000, A3000, A4000, A4000T and CD32 | [aros-universal-kickstart.rom](aros-universal-kickstart.rom) |
| CDTV | [aros-cdtv-kickstart.rom](aros-cdtv-kickstart.rom) |

In FS-UAE, set `kickstart_file` to that image and leave `kickstart_ext_file`
empty. Both images are 1 MiB UAE combined ROMs. CDTV uses its own image
because it maps the extension at $F00000. The shared image uses $E00000.
Both boot from the main bank at $F80000.
[FS-UAE ROM settings](https://fs-uae.net/docs/kickstart-roms/).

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

The images use the source-built 68k AROS banks from r24. The package includes
the classic SCSIPrefs utility and its [installation guide](SCSIPrefs-README.md).
[ROM hashes](manifest.json) · [AROS source and patch identities](aros-build-manifest.json) ·
[CDTV build identities](cdtv-build-manifest.json) ·
[Compatibility and reproduction](../../analysis/UNIVERSAL-KICKSTART.md).
