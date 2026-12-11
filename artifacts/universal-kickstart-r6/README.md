# AROS Universal Kickstart r6

| Amiga | Combined FS-UAE Kickstart image |
| --- | --- |
| A500, A500+, A600, A1000, A1200, A2000, A3000, A4000, A4000T and CD32 | [aros-universal-kickstart.rom](aros-universal-kickstart.rom) |
| CDTV | [aros-cdtv-kickstart.rom](aros-cdtv-kickstart.rom) |

## Emulator Setup (FS-UAE / WinUAE)

Set `kickstart_file` to your model's image and leave `kickstart_ext_file` empty.
Each 1 MiB file contains a 512 KiB extension bank followed by a 512 KiB reset bank:
FS-UAE maps the extension at `$E00000` for `aros-universal-kickstart.rom` and
`$F00000` for `aros-cdtv-kickstart.rom`, and the reset bank executes at `$F80000`.
[FS-UAE ROM settings](https://fs-uae.net/docs/kickstart-roms/).

## Physical EPROM / Flash Images

Pre-split, byte-swapped images for EPROM/Flash programmers live under
[physical-roms/](physical-roms/) with [physical-manifest.json](physical-roms/physical-manifest.json):

- `16bit-single/` — 16-bit single-socket 27C400/27C800 images (A500, A500+, A600, A2000, CD32).
- `32bit-dual/` — 32-bit dual-socket HI/LO images (A1200, A3000, A4000, A4000T).
- `cdtv/` — CDTV 16-bit + 8-bit even/odd `U34`/`U35` images.

A1000 stock 256 KiB WCS cannot load a 1 MiB ROM directly and requires a 512 KiB/1 MiB
adapter or ReKick (emulator direct-ROM loading passes on A1000). Physical hardware
boot/burn validation remains pending.

## Disk Libraries & SCSIPrefs

Install [`asl.library`](Libs/asl.library) and [`iffparse.library`](Libs/iffparse.library)
in `LIBS:` on your AROS boot volume (back up previous libraries first and cold boot).
See [SCSIPrefs-README.md](SCSIPrefs-README.md) for persistent WD/NCR SCSI deadline configuration.

## Verification & Known Limits

- **Classic matrix**: 33 combined-ROM runs passed 788 guest checks across 68000/68010/68020/68030/68040/68060, A500–A4000T, CD32, and CDTV ([compatibility.json](../../analysis/emulator/universal-kickstart-r6/compatibility.json)).
- **Clean-build regression**: 5/5 passed (`a500-stock`, `a500plus-stock`, `a1200`, `a4000-mmu`, `a4000-060`).
- **Peripherals & ABI**: Passed on `a500plus`, `a600`, `a1200`, `a4000-mmu`, and `a4000-060` (keyboard, gameport units 0 & 1, PAL HIRES/LORES screens, Paula audio, RTC, Exec signals/semaphores/softint, `timer.device`, DOS packets/errors, Intuition/GadTools GUI).
- **Known gaps**: `serial.device` and `parallel.device` are absent from the ROM and `AROS/Devs/` (only `Devs/Drivers/serial.hidd` and `parallel.hidd` are built); `OpenResource("card.resource")` returns `NULL` without an inserted PCMCIA card; physical machine validation is pending.

## Provenance & Checksums

- [SHA256SUMS](SHA256SUMS) · [manifest.json](manifest.json) · [LICENSE-INVENTORY.json](LICENSE-INVENTORY.json)
- [aros-build-manifest.json](aros-build-manifest.json) · [cdtv-build-manifest.json](cdtv-build-manifest.json)
- [AROS-LICENSE.txt](AROS-LICENSE.txt) · [CDFS-NOTICE.txt](CDFS-NOTICE.txt) · [NCR-NOTICE.txt](NCR-NOTICE.txt)
