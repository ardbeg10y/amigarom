# AROS Universal Kickstart r4

| Amiga | Combined FS-UAE Kickstart image |
| --- | --- |
| A500, A500+, A600, A1000, A1200, A2000, A3000, A4000, A4000T and CD32 | [aros-universal-kickstart.rom](aros-universal-kickstart.rom) |
| CDTV | [aros-cdtv-kickstart.rom](aros-cdtv-kickstart.rom) |

Set `kickstart_file` to your model’s image and leave `kickstart_ext_file`
empty. Both files contain a 512 KiB extension bank and a 512 KiB reset bank.
FS-UAE maps the extension at `$E00000` for the shared image and `$F00000`
for CDTV. [FS-UAE ROM settings](https://fs-uae.net/docs/kickstart-roms/).

For Deluxe Paint V and DPlayer, install the included AROS
[`asl.library`](Libs/asl.library) and [`iffparse.library`](Libs/iffparse.library)
in `LIBS:` on your AROS boot volume. Back up the previous disk libraries
and cold boot after installing the replacements.
[Application compatibility tests](../../analysis/APPLICATION-COMPATIBILITY.md).

Both images passed the classic FS-UAE matrix, including native floppy,
IDE, SCSI and CD boot. The A1000 emulator loads the image directly.
[Classic emulator matrix](../../analysis/UNIVERSAL-KICKSTART.md) ·
[SCSIPrefs setup](SCSIPrefs-README.md) · [Image and library hashes](manifest.json).

The [AROS build manifest](aros-build-manifest.json) and
[CDTV build manifest](cdtv-build-manifest.json) identify the source revision
and patches. To rebuild the disk libraries, use
`make workbench-libs-asl workbench-libs-iffparse` in the configured
Amiga m68k AROS build directory after applying the recorded patches.
[AROS license](AROS-LICENSE.txt).
