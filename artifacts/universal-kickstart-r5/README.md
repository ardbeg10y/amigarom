# AROS Universal Kickstart r5

| Amiga | Combined FS-UAE Kickstart image |
| --- | --- |
| A500, A500+, A600, A1000, A1200, A2000, A3000, A4000, A4000T and CD32 | [aros-universal-kickstart.rom](aros-universal-kickstart.rom) |
| CDTV | [aros-cdtv-kickstart.rom](aros-cdtv-kickstart.rom) |

Set `kickstart_file` to your model’s image and leave `kickstart_ext_file`
empty. Each file contains a 512 KiB extension bank and a 512 KiB reset
bank. FS-UAE maps the extension at `$E00000` for the shared image and
`$F00000` for CDTV. [FS-UAE ROM settings](https://fs-uae.net/docs/kickstart-roms/).

Install the included AROS [`asl.library`](Libs/asl.library) and
[`iffparse.library`](Libs/iffparse.library) in `LIBS:` on your AROS boot
volume. Back up the previous disk libraries and cold boot after installing
the replacements. These libraries were used in the Deluxe Paint V and
DPlayer tests. [Application compatibility report](../../analysis/APPLICATION-COMPATIBILITY.md).

[Classic emulator matrix](../../analysis/UNIVERSAL-KICKSTART.md) ·
[SCSIPrefs setup](SCSIPrefs-README.md) · [Image and library hashes](manifest.json).

The [AROS build manifest](aros-build-manifest.json) and
[CDTV build manifest](cdtv-build-manifest.json) name the source revision
and patches. To rebuild the disk libraries, run
`make workbench-libs-asl workbench-libs-iffparse` in the configured Amiga
m68k AROS build directory after applying the recorded patches.
[AROS license](AROS-LICENSE.txt).
