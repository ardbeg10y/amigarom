# Open CDFS and positive SCSI LUN compatibility

The later [full classic matrix](CLASSIC-MATRIX.md) validates rebuilt r13 banks across all model profiles and records the A4000-family SCSI detection fix. The eight-run r12 milestone below retains its original hashes and results.

The new ROM banks exclude CDVDFS and link AROS CDFS / ISO9660 under APL 1.1. All 8 final configurations pass, totaling 200 guest checks, with stereo PCM and pause-silence checks passing on CD32 and CDTV. Successful native A3000 I/O is verified on three nonzero LUNs, including a boot from target 6/LUN 7 alone.

| Configuration | Result | Evidence |
|---|---|---|
| CD32 ISO9660 / Rock Ridge filesystem | 29/29 pass | [run](emulator/open-cd32-fs-r12/run.json) |
| CDTV 68000 ISO9660 / Rock Ridge filesystem | 29/29 pass | [run](emulator/open-cdtv-fs-r12b/run.json) |
| CD32 audio and DOS disc replacement | 23/23 pass | [run](emulator/open-cd32-audio-r12/run.json) |
| CDTV audio and DOS disc replacement | 23/23 pass | [run](emulator/open-cdtv-audio-r12b/run.json) |
| A3000 independent SCSI target/LUN I/O | 30/30 pass | [run](emulator/open-a3000-luns-r12/run.json) |
| A3000 boot from target 6 / LUN 7 alone | 22/22 pass | [run](emulator/open-a3000-lun7-boot-r12/run.json) |
| A1200 native IDE regression | 22/22 pass | [run](emulator/open-a1200-r12/run.json) |
| A500 native floppy regression | 22/22 pass | [run](emulator/open-a500-r12/run.json) |

## Filesystem replacement and fixes

Both native optical boot nodes now request DosType CDFS (0x43444653). The general and CDTV bank resident scans contain cdfs-handler and exclude cdrom-handler. The retained component link map includes cdfs_handler.ko and excludes cdrom_handler.ko. CDVDFS source remains in the pinned checkout for history, but is not linked into these ROM banks. Its previous patches and notices remain associated with the earlier artifacts/current build.

The replacement is the upstream AROS CDFS implementation by Jason S. McMullan. Every included CDFS C/header file carries an APL 1.1 header, preserved in artifacts/open-cdfs/CDFS-NOTICE.txt; the AROS license is included. Source and patch hashes are in the build manifest. This removes the CDVDFS non-commercial restriction from the optical filesystem component. Other upstream components retain their own licenses; no proprietary reference ROM bytes were imported.

- Cache invalidation now acknowledges the new change generation rather than restoring the old counter. An access after removal can mount inserted media even when no volume is currently mounted.
- A stock 68000 CDTV initially faulted after the seven-byte Rock Ridge SP entry: the following signature was odd-aligned, but CDFS loaded it as a word. Tracing and disassembly isolated that access. System-use records are now packed and signatures decoded from bytes. Increasing the handler stack did not fix the fault and was reverted; final tests retain the 4 KiB stack.
- OpenFromLock originally filled fh_Arg1 but returned DOSFALSE. It now validates the lock, rejects directory conversion, and returns DOSTRUE on success. The new workload checks conversion and subsequent file reads.

The 29-check filesystem workload boots directly from its original ISO, with no host-directory drive or replacement kickstart fallback. It covers a 65,537-byte patterned payload, sector crossings, unaligned reads, absolute/current/end seeks, failed-seek position preservation, short EOF reads, an empty file, nested long Rock Ridge names, case-insensitive lookup, missing paths, read-only create/delete errors, directory locks, enumeration, parent/duplicate locks and lock-to-handle conversion.

## Independent multi-LUN backend

The pinned stock FS-UAE hardfile path rejected every nonzero LUN. The separate GPL emulator patch adds an independent scsi_data/hardfile object for each configured target/LUN and uses the WD target/LUN registers to select that object for native select/transfer. Each backing object validates its own LUN. Missing LUNs still return INVALID LUN and cannot perform disk I/O. The guest ROM is not patched to fabricate capacities or return test data.

The new controller syntax scsiT@L selects target T (0..6) and LUN L (1..7); plain scsiT retains LUN 0. Internal slots 0..7 retain LUN 0 and slots 8/9 retain XT/ST-506; new LUN slots use 10 + 8*(LUN-1) + target. Guest unit numbers remain target + 10*LUN. The source patch and emulator binary hashes are recorded separately from the ROM.

| Target / LUN | Guest unit | Capacity | Marker |
|---|---|---|---|
| 0 / 0 | 0 | 16 MiB | AMIGAROM_LUN_00 |
| 0 / 1 | 10 | 24 MiB | AMIGAROM_LUN_01 |
| 2 / 3 | 32 | 32 MiB | AMIGAROM_LUN_23 |
| 6 / 7 | 76 | 40 MiB | AMIGAROM_LUN_67 |

The guest checks all capacities and markers, saves a reserved sector, writes different patterns to all four devices before reading any back, checks all four results, then restores each original sector. Host validation requires each complete output image to equal its original SHA-256. This detects LUN aliasing and verifies restoration. Targets 2 and 6 have no LUN 0. Missing LUN 2 and out-of-range LUN 8 are rejected. A separate 32 MiB RDB image boots solely through target 6/LUN 7, executes the 22-check DOS workload and persists its results; there is no target 0 disk.

## Audio and media

Both final mixed-mode tests use the unchanged original v4 A/B discs. Each passes 23 guest checks: TOC, native audio playback, pause/resume, AbortIO, natural completion, actual emulator eject/insert, generation counters, empty-drive NoDisk, new raw volume identity, new DOS file content and continued audio. OpenAL capture verifies A at 440 Hz left/880 Hz right, B at 660 Hz left/1320 Hz right, and silence during the controlled pause. These measure digital PCM, not analogue output.

- [CD32 PCM measurements](emulator/open-cd32-audio-r12/audio-analysis.json).
- [CDTV PCM measurements](emulator/open-cdtv-audio-r12b/audio-analysis.json).

## Artifact identity and reproduction

Current package: artifacts/open-cdfs; earlier artifacts/current remains the unchanged r9 milestone. Banks contain build dates, so a fresh rebuild can have different byte hashes.

- General main: `824ffa7afa74053ee23b6551323dbc938e96689349ad4ff5b7a64fde5a479a07`; extension: `889bf6bf6fea502cc6228b7b5ff6cd97be3d91eb621b761dc901027d0c2d8f00`.
- CDTV main: `6805c9cabc1a7c3680597858a97d0136bedbed009e92e9b5a0b73aeba80a8698`; extension: `82de3238ed5e86a64bdd19587ab1775887bd6cf420719c80a6e3774a47a74c3c`.
- FS-UAE binary: `66b8422cc84ebd1a09ed0aae2bd9d651aa92efeff05fc2079dcc3e11290667c1`.

AROS uses pinned revision 656d2825b63dce8e3acca5e139197864169dc209 plus patches 0001..0012. FS-UAE uses 4ae7ddaec50b567ed80d71ffbff067cb58e945a3 plus emulator patches 0001..0002. See the [ROM manifest](../artifacts/open-cdfs/build-manifest.json), [emulator manifest](emulator/emulator-multi-lun-build.json), and [machine-readable results](emulator/open-cdfs-luns.json).

```bash
export AROS_SOURCE_DIR=/home/jsopanen/.cache/amigarom/aros-source
export AROS_BUILD_DIR=/home/jsopanen/.cache/amigarom/aros-build
JOBS=12 bash tools/build_aros.sh --with-cpu=68000 --with-serial-debug
python3 tools/record_aros_build.py
AROS_CDTV_OUTPUT_DIR="$PWD/artifacts/open-cdfs/cdtv" bash tools/link_cdtv_variant.sh
JOBS=12 bash tools/build_fs_uae.sh
# Fixture generators require a fresh output directory:
python3 tools/prepare_cdfs_media.py --output /path/to/fresh-cdfs-media
python3 tools/prepare_lun_media.py --output /path/to/fresh-lun-media
# Each run.json records the complete emulator config and input hashes.
python3 tools/write_open_cdfs_report.py
```

Guest tests, fixture generators, emulator patches and isolated WSL runner are included in tools/ and emulator-patches/. Each emulator run uses disposable writable disk copies. The report validator checks banks, explicit emulator ROM-load CRC evidence, patch identity, screenshot hashes, guest results, restored media and PCM. Screenshots support these tests but do not establish full GUI or application compatibility.

The initial CDTV address fault and OpenFromLock failures are retained under cdfs-cdtv-debug2 and open-cd32-filesystem/open-cdtv-stock-filesystem. Two r12 CDTV attempts started while their banks were being recopied, failed exact load-identity validation and are excluded; the r12b reruns use stable final banks. The harness now snapshots ROM inputs before launch so end-of-run hashes always describe the loaded files. An [additional LUN-7 boot](emulator/open-a3000-lun7-snapshot-r12/run.json) verifies the frozen inputs and passes 22 checks; this repeat is excluded from the eight-run total.

## Remaining limits

- Physical hardware, socket/flash delivery and electrical DMA timing remain untested. ROMs still use two 512 KiB banks, with a separately linked F00000 CDTV extension.
- Positive nonzero-LUN coverage is target 0/LUN 1, target 2/LUN 3 and target 6/LUN 7. Targets 2 and 6 have no LUN 0. Other target/LUN combinations remain untested.
- The test engine is FS-UAE 3.2.35 with a separate experimental WD/A3000 multi-LUN backend patch. Stock packaged FS-UAE still rejects nonzero hardfile LUNs. Other controller types, generic PIO selection, save states and SCSI bus reselection are not validated.
- The guest SCSI driver remains limited to 512-byte sectors and 32-bit byte offsets. Generic passthrough, large disks, removable SCSI and comprehensive recovery are not implemented.
- CDFS coverage is ISO9660 with tested Rock Ridge names, directory enumeration, reads, bounded seeks, lock conversion and read-only errors. Joliet, HFS, multi-session, malformed-disc fuzzing, Rock Ridge continuation/symlinks and arbitrary commercial-title compatibility are not established.
- Disc changes cover A to empty to B once in each final audio run. Outstanding-lock combinations, rapid/repeated swaps and removal during active transfers remain untested.
- PCM measurements validate digital stereo track playback and pause silence. Analogue output, fades, CD+G, MPEG, NVRAM and application/game compatibility remain outside this matrix.
- The earlier broad model matrix retains its earlier ROM hashes; these eight final runs do not revalidate every classic model with the new banks.
