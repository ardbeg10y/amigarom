# Hard games on Universal Kickstart r3

Tested on 24 November 2026 in FS-UAE 3.2.35. The same game media and
machine settings were used for each r3 and original-ROM pair. The controls
used Kickstart 1.3 on A500, Kickstart 3.1 on A1200 and the original
Kickstart plus extension on CD32. [Run index](emulator/hard-games-20261124/evidence.json) ·
[Audio and RGB measurements](emulator/hard-games-20261124/measurements.json).

| Game | Result |
| --- | --- |
| **Project X Special Edition ’93** | The three preservation IPFs reached level one on A500 with both ROMs. Movement and fire changed the ship position and score. The normal-speed cold pair had pixel-identical opening and mission briefing captures. At the first game-ready screen in the follow-up, both runs were returned to normal speed for the controls test. [r3 gameplay](emulator/hard-games-20261124/project-x-play-r3/07-interactive-active-level.png) · [Kickstart 1.3 gameplay](emulator/hard-games-20261124/project-x-play-ks13/auto-later-level.png) · [Kickstart 1.3 input checkpoints](emulator/hard-games-20261124/project-x-play-ks13/live-evidence.json). |
| **Apidya** | Both A500 runs entered the first level with scrolling graphics and moving sprites. The r3 bee moved upward in response to input, and play reached the continue screen. [r3 gameplay](emulator/hard-games-20261124/apidya-r3/136.0-after-up.png) · [Kickstart 1.3 gameplay](emulator/hard-games-20261124/apidya-ks13/158.0-screen.png) · [r3 continue screen](emulator/hard-games-20261124/apidya-r3/158.0-screen.png). |
| **Alien Breed 3D** | Both stock 2 MiB CD32 runs accepted the original codebook input and entered **The Gate** from the same CD. The first corridor frame matched pixel for pixel, and pad input moved and turned the view on both ROMs. [r3 first frame](emulator/hard-games-20261124/alien-breed-3d-play-r3/06-interactive-enter-level.png) · [Original CD32 first frame](emulator/hard-games-20261124/alien-breed-3d-play-cd32/12-interactive-enter-level.png) · [r3 after moving](emulator/hard-games-20261124/alien-breed-3d-play-r3/07-interactive-corridor-movement.png) · [Original Team17 codebook scan](https://amigaland.de/wp-content/uploads/2024/03/Alien-Breed-3D-Code-book.pdf). |
| **Stunt Car Racer Framerate Unleashed** | The installed WHDLoad game entered Little Ramp practice on A1200 on both ROMs. The opening cockpit matched pixel for pixel. Acceleration started the lap timer and moved the car, and steering changed the view. [r3 practice](emulator/hard-games-20261124/stunt-car-racer-r3/10-interactive-steered-on-track.png) · [Kickstart 3.1 practice](emulator/hard-games-20261124/stunt-car-racer-ks31/10-interactive-steered-on-track.png) · [Install author](https://github.com/Vesuri/stuntcarracer). |
| **Archon** | The NTSC WHDLoad install started a match and reached combat between computer-controlled sides on both host ROMs. The direct-boot floppy failed with the same illegal instruction (`1246` at `0x00021214`) on Kickstart 1.2, Kickstart 1.3, r3, and r5. [r3 combat](emulator/hard-games-20261124/archon-play-r3/08-interactive-later-turn.png) · [Kickstart 3.1 combat](emulator/hard-games-20261124/archon-play-ks31/08-interactive-later-turn.png) · [r3 floppy log](emulator/hard-games-20261124/archon-floppy-r3/emulator.log) · [Kickstart 1.3 floppy log](emulator/hard-games-20261124/archon-floppy-ks13/emulator.log). |
| **Archon II: Adept** | The NTSC WHDLoad install reached the live board beyond setup on both host ROMs. Later turns remain unverified. The direct floppy hit an address error on r3 (`f84ff8`) and r5 (`1f0b4`). Kickstart 1.2 and Kickstart 1.3 stayed at the stereo notice through the inputs tested. [r3 board](emulator/hard-games-20261124/archon-ii-play-r3/10-interactive-active-board.png) · [Kickstart 3.1 board](emulator/hard-games-20261124/archon-ii-play-ks31/10-interactive-active-board.png) · [r3 floppy error](emulator/hard-games-20261124/archon-ii-floppy-r3/048.0-screen.png) · [Kickstart 1.3 floppy](emulator/hard-games-20261124/archon-ii-floppy-ks13/063.0-end.png). |

The Archon installers used the genuine Kickstart 1.3 A500 image inside
WHDLoad on both A1200 hosts. On genuine Kickstart 1.2 (`a500-33.180.rom`,
SHA-256 `1d68ba18412501d2a4b307a0a632b94a50b839c2c7c5ff2df6de2c38b99a921f`),
the direct-boot Archon floppy hit the same illegal instruction (`1246` at
`0x00021214 -> 0x00FC081C`, Guru `#00000004.00C01570`) as Kickstart 1.3, r3,
and r5, and Archon II stayed at the EA stereo notice screen through `63s`
without exceptions. Direct-floppy Archon II remains broken on r3/r5 (`Exception 3`).
[Installer requirements and disk notes](https://www.whdload.de/games/Archon.html) ·
[Earlier ROM substitution test](GAMES-AND-DEMOS.md#what-the-rom-tests-established).

## Music and graphics

- **Alien Breed 3D.** The captured audio matched disc tracks 2 and 3 on
  both ROMs. Track-by-track alignment covered 66 one-second windows,
  including 37 in level one. Median level differences rounded to 0.00 dB.
  Across four frequency bands the 95th-percentile difference was at most
  0.05 dB. No 100 ms near-silent dropouts appeared while the aligned original
  capture was above −40 dBFS. [Disc waveform matches](emulator/hard-games-20261124/alien-breed-3d-disc-audio.json).
- **Project X, Apidya, Archon, Archon II and Stunt Car Racer.** In each
  pair the median level difference in matched audio samples was at most
  0.01 dB. The checks cover Project X's normal-speed opening and briefing,
  Apidya's opening and early level, the Archon title audio and Stunt Car
  Racer's engine and practice sounds. The compared recordings had no
  full-scale samples. [Audio measurements](emulator/hard-games-20261124/measurements.json).
- The graphics comparisons used decoded 640×512 RGB captures. Moving
  scenes were checked at gameplay checkpoints. Full playthroughs,
  continuous frame pacing and physical hardware remain unverified.

The run manifests record the exact ROM, emulator and media hashes.
Interactive runs also record the controller inputs used to reach each
checkpoint. The Project X gameplay rerun used FS-UAE warp mode to shorten
startup and loading, then switched it off at the first level. Its audio
comparison uses the separate normal-speed run. [FS-UAE warp mode](https://fs-uae.net/docs/keyboard-shortcuts/).
