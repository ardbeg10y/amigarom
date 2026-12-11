# Demo music and graphics on Universal Kickstart r3

Tested on 24 November 2026 in FS-UAE 3.2.35 against Kickstart 1.3 on
A500 and A500+ and Kickstart 3.1 on A1200. Each pair used the same
demo images, emulator binary and machine profile. The captures and ROM
load checks are recorded in the run manifests.
[Measurements](emulator/demo-quality-20261124/measurements.json) ·
[Original playback runs](emulator/hard-demos-20261124/evidence.json).

| Demo | Music | Graphics |
| --- | --- | --- |
| **Hardwired** | The disk 2 soundtrack matched the reference in level, stereo balance and frequency balance. The median stereo waveform correlation was 0.994 in the targeted replay. | In the disk 2 replay, every usable capture matched a reference frame pixel for pixel. That includes 106 samples after the prompt, with 25 distinct images. Fourteen of 15 usable cold-boot captures also matched exactly, including the late spline scene. [r3 spline](emulator/hard-demos-20261124/hardwired-native-r3/315.0-screen.png) · [Kickstart 1.3 spline](emulator/hard-demos-20261124/hardwired-native-ks13/315.0-screen.png). |
| **Copper Master** | Soundtrack levels and stereo balance matched across 141 aligned windows. | Found exact RGB matches in three animated sequences. The examples show the same moving color bands about 6.6 seconds apart in the two runs. [r3 frame](emulator/demo-quality-20261124/copper-master-r3/083.6-screen.png) · [Kickstart 1.3 frame](emulator/demo-quality-20261124/copper-master-ks13/077.0-screen.png). |
| **Enigma** | Soundtrack levels and stereo balance matched across 209 aligned windows. | The closest windmill captures had 99.55% identical non-background pixels. [r3 windmill](emulator/demo-quality-20261124/enigma-r3/199.2-screen.png) · [Kickstart 1.3 windmill](emulator/demo-quality-20261124/enigma-ks13/193.4-screen.png). |
| **Nexus 7** | Soundtrack levels and stereo balance matched across 157 aligned windows. | Found a pixel-identical frame in the AGA 3D sequence. [r3 frame](emulator/demo-quality-20261124/nexus7-r3/231.0-screen.png) · [Kickstart 3.1 frame](emulator/demo-quality-20261124/nexus7-ks31/228.2-screen.png). |
| **Desert Dream** | The soundtrack matched in 222 aligned windows before the failure. Music diverged late when the r3 run hit an address error and restarted. | The Cheops pyramid frame matched exactly before the restart. The control reached the later title scene while r3 returned to the loader. [r3 pyramid](emulator/demo-quality-20261124/desert-dream-one-mib-chip-r3/150.2-screen.png) · [Kickstart 1.3 pyramid](emulator/demo-quality-20261124/desert-dream-one-mib-chip-ks13/148.6-screen.png) · [r3 exception log](emulator/hard-demos-20261124/desert-dream-one-mib-chip-r3/emulator.log). |
| **Eon** | r3 had no matched music windows on either expanded memory profile. The Kickstart 1.3 captures had 308 seconds of active audio in each 312-second run. | r3 stalled before later playback. The control reached disk 2 on both profiles. [r3 capture](emulator/hard-demos-20261124/eon-one-mib-chip-r3/312.0-screen.png) · [Kickstart 1.3 capture](emulator/hard-demos-20261124/eon-one-mib-chip-ks13/312.0-screen.png). |

Hardwired was also cold-booted with simulated drive noise muted. Both
ROMs stayed below −90 dBFS during the first disk's 3–140 second interval
and reached the same −1.39 dBFS peak after the disk swap. The 40 aligned
music windows in that pair showed no 100 ms dropouts by the criterion
below. [r3 run](emulator/demo-quality-20261124/hardwired-music-r3/run.json) ·
[Kickstart 1.3 run](emulator/demo-quality-20261124/hardwired-music-ks13/run.json) ·
[FS-UAE drive volume setting](https://fs-uae.net/docs/options/floppy-drive-volume/).

## What the measurements cover

- Audio was captured as 48 kHz, 16-bit stereo PCM. Matching soundtrack events
  compensated for boot delays of roughly three to seven seconds in several
  titles. Correlated one-second windows were compared for level, left-right
  balance and frequency-band energy between 100 Hz and 12 kHz.
- The median level difference rounded to 0.00 dB in each matched run. The
  95th-percentile absolute frequency-band difference across the matched
  windows was at most 0.08 dB in each tested band. No samples hit full scale
  in the paired cold captures. In the aligned playback intervals, no 100 ms
  blocks fell below −62 dBFS while the reference was above −40 dBFS.
- Graphics compares decoded 640×512 RGB captures. Short bursts of five
  screenshots per second supplemented the cold-boot checkpoints. For the
  foreground comparison, a pixel counts as foreground when its color differs
  from the corner pixel in either capture. Scope is the sampled emulator
  output. Frame pacing, sub-100 ms audio glitches and physical Amiga output
  are outside these measurements.
