# Native ATA, SCSI and CD boot results

**All four requested native storage targets pass.** The final storage build also passes the A500 floppy regression: 112 guest checks across five configurations.

| Target | Boot medium and controller | Guest result | Evidence |
|---|---|---|---|
| A1200 IDE | 32 MiB RDB/OFS HDF, Gayle IDE 0 | 22/22 pass | [run](emulator/a1200-native-final/run.json) |
| A3000 WD33C93/SuperDMAC SCSI | 32 MiB RDB/OFS HDF, mainboard SCSI ID 0/LUN 0 | 22/22 pass | [run](emulator/a3000-native-confirm/run.json) |
| CD32 Akiko CD | ISO 9660 data disc, native model controller | 23/23 pass | [run](emulator/cd32-native-final/run.json) |
| CDTV DMAC/TriPort CD, stock 1 MiB Chip RAM | ISO 9660 data disc, native model controller | 23/23 pass | [run](emulator/cdtv-native-final/run.json) |
| A500 native floppy regression | 880 KiB OFS ADF, trackdisk | 22/22 pass | [run](emulator/a500-native-regression/run.json) |

## Evidence and scope

Each storage target boots without a host directory drive. UAE filesystem boot ROM support is explicitly disabled, and the effective configuration is checked in the emulator log. The exact main/extension CRCs must match the supplied ROMs. No reference Kickstart or original extension firmware is used.

Hard disks contain a conventional checksum-valid RDSK/PART table and one bootable DOS0/OFS partition. The input image contains no smoke-results.txt. The guest loads its executable, creates/writes/reopens/reads/seeks/deletes a file on that disk, and writes its 22-check result to disk. After emulator exit the harness extracts those newly written results; output image hashes differ from the pristine input.

The optical workload loads its executable from the ISO, checks all 65,536 bytes of a deterministic payload, and reports 23 checks through native serial. Its temporary write/read tests use RAM:, since the boot medium is read-only. These tests validate CD boot and data reads; they do not demonstrate CD writing. CD32 and CDTV end on a plain grey display after startup; serial output supplies the test verdict. A3000 was repeated alone with the same ROM and media hashes after a blank concurrent display capture; both runs passed the disk tests and the repeat also shows the completed guest console.

A3000 uses the 68030 MMU. CD32 uses its 2 MiB Chip RAM without Fast RAM. CDTV uses a 68000, 1 MiB Chip RAM and no Fast RAM. The older CDTV profile incorrectly used 512 KiB; it is corrected for this matrix. The A500 regression retains 512 KiB Chip plus 512 KiB slow RAM.

## Fixes

1. **RDB test fixture:** initial hardfile images advertised a raw boot-block path with de_TableSize=19/de_BootBlocks=2. The bootstrap consequently examined block zero (RDSK) as a boot block. A conventional 16-entry RDB DOS environment fixes the media fixture. A1200 IDE then passes with the existing ATA driver; no ATA source patch was needed.
2. **A3000 SCSI:** the checked-in WD33C93 stub did not provide native boot. Added an original scsi_a3000.device with WD33C93/SuperDMAC register I/O, capacity/read/write commands, a 512-byte Chip-RAM DMA bounce buffer, bounded status waits, serialized I/O, geometry and boot-node registration. Ending-disconnect IRQ suppression avoids stale completion notifications. Target 0/LUN 0 is the implemented scope.
3. **CDTV optical:** cd.device previously offered only the Akiko backend. Added a CDTV backend detected through its ConfigDev manufacturer 514/product 3, with native DMAC DMA and TriPort command I/O. Timer polling missed brief STEN acknowledgements; mode-1 TriPort status latching fixes that failure. DMA completion uses a PORTS interrupt server, bounded waits, and checks controller error/media status before copying data. The ISO primary volume descriptor supplies capacity.

The patches contain original source additions under AROS Public License 1.1. Register behavior was checked against the pinned FS-UAE hardware emulation; proprietary ROM code was not imported. The final build has no temporary partition/boot diagnostic modifications.

Diagnostic runs (including bad media, the initial CD32 image lacking its executable, and CDTV status-poll timeouts) remain separate from the five final cases. They are not counted as successful tests.

## Packages and provenance

The latest packages are in `artifacts/native-storage/` and `artifacts/native-storage/cdtv/`. Each contains two 512 KiB banks; general extension E00000, CDTV extension F00000, main F80000. Checksums, sizes and footer checks pass. The earlier root artifacts and their 12-model matrix are preserved as an earlier build, with their original hashes.

Pinned AROS revision: `656d2825b63dce8e3acca5e139197864169dc209`. Source patch content is verified against an independently constructed Git tree before recording a build.

- `patches/0001-map-uae-runtime-rom.patch` — SHA-256 `921bf0960160c8ec30129efb6c11873a03c6f40e8705929555e9c254e96e3299`
- `patches/0002-native-storage.patch` — SHA-256 `24c1060269a383b68b099e78a5fc4f772c9510ae08f2a8ff6b33d3dd7ed80715`

| Bank | SHA-256 |
|---|---|
| General main | `6a2006af743b809aea04f1f2b1cebf4e3be84f67feea7a32c7d6630326539e6b` |
| General extension | `09a88f5baff621c218bea306c6d21ebb78d63b14abf2ae8ff1fb12affc695679` |
| CDTV main | `cbd41e2f771d9731e3ea9e92048c7ee5f0682754c978876d9ebc75d1d1b6d02a` |
| CDTV extension | `72072df565c554d070640cf15113cadc71a866c09f6dfe04edff6ed06b4597e2` |

## Reproduce

Run inside the configured Ubuntu WSL environment. The recorded build toolchain is GCC 6.5.0; FS-UAE is 3.2.35. Image creation uses the built copytoafs and install-bootblock helper plus genisoimage. Use a fresh output directory for each image/test.

```bash
export AROS_SOURCE_DIR=/home/jsopanen/.cache/amigarom/aros-source
export AROS_BUILD_DIR=/home/jsopanen/.cache/amigarom/aros-build
JOBS=12 bash tools/build_aros.sh --with-cpu=68000 --with-serial-debug
python3 tools/record_aros_build.py  # latest series defaults to artifacts/current
AROS_CDTV_OUTPUT_DIR="$PWD/artifacts/current/cdtv" bash tools/link_cdtv_variant.sh
gcc "$AROS_SOURCE_DIR/arch/m68k-amiga/boot/floppy/install.c" -o "$AROS_BUILD_DIR/install-test-bootblock"
python3 tools/prepare_native_disk.py --disk-dir artifacts/test-disk --output /tmp/fresh-native-media \
  --copytoafs "$AROS_BUILD_DIR/bin/linux-x86_64/tools/copytoafs" \
  --install-bootblock "$AROS_BUILD_DIR/install-test-bootblock"
python3 tools/prepare_cd_media.py
# From Windows, use tools/run_emulator_wsl.sh as in the main report.
# A1200/A3000: --hardfile .../native-test.hdf --controller ide0 / scsi0
# CD32/CDTV: --cd /home/jsopanen/.cache/amigarom/native-cd.iso
# Pass the explicit native-storage ROM banks and fresh --output path.
python3 tools/write_build_report.py  # includes native evidence validation
```

## Remaining limits

- Emulator tests only; physical machines, ROM sockets and flash delivery are untested.
- New SCSI and CDTV backends are experimental boot/data implementations, not complete device replacements.
- A3000 SCSI covers target 0/LUN 0, 512-byte sectors and 32-bit byte-offset I/O; other IDs, large disks, removable SCSI, error recovery and passthrough are untested or unimplemented.
- CDTV covers fixed inserted ISO data media, 2048-byte sectors and read-only boot. Audio, TOC/playback APIs, hot swaps, NVRAM, remote control, FMV and coexistence with original extension firmware are untested or unimplemented.
- CD32 optical boot/data passed; CD audio, MPEG and application/game compatibility were not validated by this workload.
- Only these five configurations were rerun on the native-storage build; the earlier 12-model matrix retains its original hashes.

## Primary references

- [Pinned AROS source and structures](https://github.com/aros-development-team/AROS/tree/656d2825b63dce8e3acca5e139197864169dc209).
- [FS-UAE v3.2.35 A3000/WD33C93 register behavior](https://github.com/FrodeSolheim/fs-uae/blob/v3.2.35/src/a2091.cpp).
- [FS-UAE v3.2.35 CDTV DMAC/TriPort behavior](https://github.com/FrodeSolheim/fs-uae/blob/v3.2.35/src/cdtv.cpp).
- [Commodore CDTV service manual, specifications](https://amiga.net.au/files/Tech_Amiga/Commodore_CDTV_Servicemanual_%28pn-400403-01%29%281991-05%29_ocr.pdf).
