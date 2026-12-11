# CD audio, disc changes and extended A3000 SCSI

**Six final configurations pass 145 guest checks.** Both optical models additionally pass stereo PCM and pause-silence measurements. Nonzero SCSI LUNs are routed and safely rejected by the available emulator; successful nonzero-LUN storage remains unverified.

| Configuration | Result | Evidence |
|---|---|---|
| CD32 audio, media and DOS replacement | 23/23 pass | [run](emulator/cd32-audio-r9/run.json) |
| CDTV audio, media and DOS replacement | 23/23 pass | [run](emulator/cdtv-audio-r9/run.json) |
| A3000 targets 0, 2, 5, 6 and LUN rejection | 33/33 pass | [run](emulator/a3000-multi-r9/run.json) |
| A3000 boot from SCSI ID 6 alone | 22/22 pass | [run](emulator/a3000-id6-r9/run.json) |
| A1200 IDE regression | 22/22 pass | [run](emulator/a1200-extended-r9/run.json) |
| A500 native floppy regression | 22/22 pass | [run](emulator/a500-extended-r9/run.json) |

## Audio and media evidence

The original CUE fixtures each contain a bootable ISO data track and a 12-second stereo WAVE audio track. Disc A carries 440 Hz left / 880 Hz right; disc B carries 660 Hz left / 1320 Hz right. Data volume names and disc-id.txt contents also differ. Each run records the CUE, referenced ISO and referenced WAVE hashes before boot and verifies they stayed unchanged.

Guest serial and persisted disk results provide the verdict. Screenshots are retained, but some concurrent Xvfb captures are blank; this matrix does not establish GUI application behavior.

The guest checks mixed-mode TOC/track types, asynchronous play, playing/paused states, pause/resume, pending requests during pause, aborted completion and natural completion. The emulator media menu then physically ejects A and inserts B. The guest verifies both counter transitions, empty-drive NoDisk, the new raw PVD, new DOS file content and audio completion on B. Menu events and input sequences are retained in run.json.

OpenAL Soft writes the actual emulator stereo PCM output to audio.wav. The analyzer measures the expected frequencies in quarter-second windows, requires at least one second of channel-correct tones for each disc, and checks near-silence during the controlled pause. Pause analysis estimates the waveform clock offset from the shared shutdown time and excludes 0.6 seconds at either boundary to allow buffering. These are digital-output measurements, not an analogue listening test.

- [CD32 measured PCM](emulator/cd32-audio-r9/audio-analysis.json) and [capture](emulator/cd32-audio-r9/audio.wav).
- [CDTV measured PCM](emulator/cdtv-audio-r9/audio-analysis.json) and [capture](emulator/cdtv-audio-r9/audio.wav).

## Fixes

- **CDTV audio:** added native play/stop/pause commands, TOC queries, volume-latch initialization, asynchronous retained requests and completion/abort handling. A play acknowledgement can precede PLAYING; the driver now waits for the playing transition before treating a later idle state as natural completion.
- **Disc coherency:** both backends now support retained ADDCHANGEINT registrations, removal/AbortIO cleanup and Cause callbacks. CDVDFS normally polls every three seconds; on-access Mount_Check now compares media generations before resolving a new path. It runs before the empty-volume packet gate and clears cached sectors before remounting, so insertion does not leave a new open returning NoDisk or old contents until the next timer tick. Interrupt-driven clients can also receive notifications. The final source leaves the unused legacy cdfs implementation unchanged.
- **CD32 protocol:** sector waits check actual DMA completion after shared-signal wakeups. Command handling now validates and consumes one complete, checksummed response at a time. Multiple notifications can share the RX ring; summing the entire ring produced checksums such as FD/FC and falsely rejected valid replies. Media events invalidate the software TOC/read range and stop data DMA.
- **FS-UAE cache:** v3.2.35 retained Akiko host sectors across media changes and returned A data after B was inserted at the same LBA. The separately recorded emulator patch invalidates both host sector caches on actual changes. It does not change the ROM or fake a guest result. The packaged emulator remains installed unchanged.
- **A3000 addressing:** added per-target/per-LUN capacity, unit state and boot nodes; WD destination/LUN and legacy CDB LUN bits now follow target + 10*LUN. Selection/check-condition errors stay on the addressed device. Probe failures issue REQUEST SENSE and absent units do not alias ID 0.
- **SCSI completion window:** one earlier ID-6-only boot reached the guest success message but failed an AFFS metadata flush with error 42, leaving no persisted result file. The bounded polling window was widened and timeout/status diagnostics added. The final ID-6 run must retain its full 22-check disk result and contain no controller timeout. The earlier log did not distinguish the precise underlying WD phase/timeout cause.

## SCSI coverage

The four-drive run uses independent disposable RDB images with per-target markers. The guest opens IDs 0, 2, 5 and 6, checks media identity, writes/reads a reserved scratch sector, verifies target isolation, restores that sector and rejects unaligned I/O. Host validation confirms that every marker and restored scratch sector is intact. An additional run boots and performs DOS writes from ID 6 with ID 0 absent.

FS-UAE logs show READ CAPACITY routed to every nonzero LUN (1..7), followed by its INVALID LUN rejection. Guest unit 10 and unit 70 fail to open, rather than exposing LUN 0; the initiator and out-of-range LUN are also rejected. This does not prove successful data I/O to an existing nonzero LUN.

## Packages and reproduction

Latest banks and manifests: `artifacts/current/` and `artifacts/current/cdtv/`. They remain two 512 KiB banks: main F80000, extension E00000 (general) or F00000 (CDTV). The checksum, size and footer checks pass. Earlier artifacts and diagnostic candidates are preserved; their test results must not be attributed to this build.

AROS source: `656d2825b63dce8e3acca5e139197864169dc209`. FS-UAE source: `4ae7ddaec50b567ed80d71ffbff067cb58e945a3`, binary SHA-256 `7b836cff02a1d9c430cc1281e4a9673d7d163133ad42dee8bc3c5babb6debdc0`.

- `patches/0001-map-uae-runtime-rom.patch` — `921bf0960160c8ec30129efb6c11873a03c6f40e8705929555e9c254e96e3299`
- `patches/0002-native-storage.patch` — `24c1060269a383b68b099e78a5fc4f772c9510ae08f2a8ff6b33d3dd7ed80715`
- `patches/0003-audio-media-multi-scsi.patch` — `2a170b77c0d7b16ee11ffcf71d276e70ea4f61bf3ba6383afc893350a93ef604`
- `patches/0004-media-coherence-completion.patch` — `b75b4d0723aeaaf23a946a20a25e1d38f3cd9d6f6da45482d13c3db654d01166`
- `patches/0005-disc-change-notifications.patch` — `bfd606c888ecb21d747104fbd4b885c9a165fbecbbaaaba2799ced956782410c`
- `patches/0006-cdvdfs-generation-check.patch` — `22da65c0fc3df618410789ae96705935bd61d93650a417a93f2013266ab0c7e4`
- `patches/0007-cdvdfs-empty-drive-remount.patch` — `1fc906fc5a11a10d949e909fc942d37f16f08fdcf714b38e37957a1f6d117a28`
- `patches/0008-cd32-response-completion.patch` — `c075170df6a422086745daed85e106f4c7922298ea21db0668a02e8b112240b9`
- `patches/0009-cd32-packet-boundaries.patch` — `5b4d5330cf4ab1243d292f1f3b3b79c67ffee44be0b3b5615faf8fa1d5f79577`
- `emulator-patches/0001-akiko-media-cache.patch` — `75f064162de44fd67fa4e90e176ff13d5342fe55d9658cb01519230b014ee782` (emulator only).

The build tree is verified against the recorded patch series. See the two build manifests for bank hashes and the emulator-build.json for test-engine identity.

## Licensing status

The original m68k driver additions use APL 1.1. The included [CDVDFS source header](https://github.com/aros-development-team/AROS/blob/656d2825b63dce8e3acca5e139197864169dc209/rom/filesys/CDVDFS/src/device.c) permits redistribution for non-commercial purposes. Its notice is preserved in artifacts/current/CDVDFS-NOTICE.txt; this component has not been relicensed by these patches. The [Open Source Definition](https://opensource.org/osd) requires unrestricted redistribution and use in business. Accordingly, the combined ROM is not yet represented as a fully unrestricted open-source release. The FS-UAE test-engine patch is separate GPL v2 code.

```bash
# Ubuntu/WSL; AROS source/build environment as in the earlier report.
JOBS=12 bash tools/build_aros.sh --with-cpu=68000 --with-serial-debug
AROS_ARTIFACT_DIR="$PWD/artifacts/current" python3 tools/record_aros_build.py
AROS_CDTV_OUTPUT_DIR="$PWD/artifacts/current/cdtv" bash tools/link_cdtv_variant.sh
# FS-UAE prerequisites: libsdl2-dev libglib2.0-dev libpng-dev libopenal-dev
# libfreetype-dev libxi-dev libmpeg2-4-dev autoconf automake libtool gettext zip.
JOBS=12 bash tools/build_fs_uae.sh
python3 tools/prepare_audio_media.py --output /home/jsopanen/.cache/amigarom/fresh-audio-media
python3 tools/prepare_scsi_media.py  # requires a fresh multi-scsi-media/base directory
# Use run_emulator_wsl.sh with the explicit latest ROMs and:
# Optical: --cd .../disc-A.cue --cd-swap .../disc-B.cue --capture-audio
# Engine: --emulator /home/jsopanen/.cache/amigarom/fs-uae-source/fs-uae
# Multi-SCSI: --controller scsi0 --hardfile .../target-0.hdf --serial-results
#   --extra-hardfile scsi2=.../target-2.hdf --extra-hardfile scsi5=.../target-5.hdf
#   --extra-hardfile scsi6=.../target-6.hdf
python3 tools/write_build_report.py
```

## Remaining limits

- Physical hardware, socket/flash delivery, electrical DMA timing and real drive error recovery remain untested.
- SCSI target IDs 0..6 and LUNs 0..7 are addressed using target + 10*LUN; initiator ID 7 is reserved. Successful I/O is verified only on targets 0, 2, 5 and 6 at LUN 0.
- FS-UAE hardfiles reject all nonzero LUNs with CHECK CONDITION/INVALID LUN. CDB routing for LUNs 1..7 and rejection without aliasing were verified; successful nonzero-LUN I/O requires another emulator/backend or real hardware.
- SCSI remains a 512-byte-sector, 32-bit byte-offset boot/data driver; generic SCSI passthrough, large disks, removable SCSI and comprehensive retry/recovery are not implemented.
- Audio coverage is mixed-mode track play, short LSN play, pause/resume, AbortIO, natural completion and digital PCM output. Analogue output, fades/attenuation, MSF edge cases, CD+G, CD32 MPEG and title/application compatibility are not established.
- Disc changes cover A -> empty -> B once per final run, change counters, raw reads, DOS file content and continued audio. Rapid swaps, removal during active data transfer, repeated-cycle endurance and all outstanding-lock combinations remain untested.
- The new build has six focused configurations; the earlier broad 12-model matrix remains associated with its earlier ROM hashes.
- CDVDFS source retains a non-commercial redistribution notice. This component prevents claiming that the combined ROM is wholly OSI-open-source under the recorded notices; license cleanup or replacement is still needed for the original unrestricted open-source-ROM objective.
- ADDCHANGEINT/REMCHANGEINT support is implemented; this matrix validates polling-based media detection and DOS remount, without separately counting callbacks or exercising all registration/abort combinations.

## Primary references

- [AROS CDVDFS source](https://github.com/aros-development-team/AROS/tree/656d2825b63dce8e3acca5e139197864169dc209/rom/filesys/CDVDFS/src).
- [FS-UAE Akiko cache and media detection](https://github.com/FrodeSolheim/fs-uae/blob/v3.2.35/src/akiko.cpp).
- [FS-UAE CDTV commands and volume latch](https://github.com/FrodeSolheim/fs-uae/blob/v3.2.35/src/cdtv.cpp).
- [FS-UAE hardfile LUN rejection](https://github.com/FrodeSolheim/fs-uae/blob/v3.2.35/src/hardfile.cpp).
- [OpenAL Soft wave backend](https://github.com/kcat/openal-soft/blob/master/alsoftrc.sample).
