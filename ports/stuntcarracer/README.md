# Stunt Car Racer: native local racing for AROS PPC64

The port now includes original local opponent AI and an integrated local career:
game mode/name entry, practice selection, matchup, rotating track preview, racing,
results, standings, promotion, season replay and native save/load. It builds with
the MACPPC SDK and runs under PPC64 AROS in QEMU. This remains a development
port; physical G5 operation and audible AHI output have not been tested. See
[current progress](../../analysis/STUNTCARRACER-LOCAL-RACING-PROGRESS.md).

The runtime is portable C11 with genuine AROS Intuition, cybergraphics, AHI and
timer.device backends. It executes no 68000 interpreter. Original addresses are
checked offsets into big-endian byte arrays. Native pointers are 64-bit while
original game arithmetic retains explicit byte/word/long wrapping.

Implemented systems include disk decoding, all eight tracks, the 17-stage physics
and spawn path, contact/suspension/collision, input, engine audio/mixer, moving
bridge, damage, timers and completion. Gameplay uses original visibility, edge
allocation, near/far ordering and rasterization, including opponent shapes,
mountains, cockpit, HUD, particles and wheel sprites. AI includes speed selection,
avoidance, wheel forces, positioning, overtaking, progression and initialization.
League scoring retains two points for a win and one for fastest lap, with original
pairings, divisions, promotion/relegation and Super League context.

Active 3D presentation is uncapped. Simulation retains PAL 50 Hz or source-derived
NTSC 60 Hz timing. Extra renders use private state and cannot advance AI, RNG,
physics or audio. Pose interpolation is not implemented.

## Run on AROS PPC64

Use your own original `Disk.1` with a true-colour public screen and
`cybergraphics.library` V40 or later:

```text
scr-game-aros Disk.1 NOSOUND
scr-game-aros Disk.1
scr-game-aros Disk.1 NTSC
scr-game-aros Disk.1 0 NOSOUND
```

Omitting a track opens the startup menu. Choose **Local Racing** to open the
original menus with the supplied disk. An explicit track 0..7 starts practice
directly. `scr-practice-aros` remains an alias of the same menu-capable
entry. `NOSOUND` skips AHI; otherwise racing requires configured AHI. Arrows
navigate and drive; Return confirms; Space supplies fire/boost and confirms a
finished race. Left/right rotate the preview. Escape returns or aborts the race;
F10 or the close gadget exits. P pauses; Help/F6 retain existing trainer actions.

Storage uses the native `StuntCarRacer.sav` in the current directory. The
`scr-whdload` companion imports one legacy career slot and optional time records.
It can also export a new WHDLoad archive. [Save and conversion instructions](docs/SAVE.md)

## TCP head-to-head

Start AROSTCP on both machines, then run `scr-game-aros` without arguments.
Choose **TCP Host** on one machine and **TCP Join** on the other. The host can
leave the bind address at `0.0.0.0`. The joining player enters the host's LAN
IPv4 address. Keep port `17765` or enter the same port on both machines. Tab
moves between fields and Enter starts the race. Escape returns to the menu
after the finish.

Switchyard is a three-lane course with eight speed gates. The command-line
shortcuts are also available. Use the host's LAN address in both commands.

```text
scr-game-aros TCP host 192.168.77.1 17765
scr-game-aros TCP join 192.168.77.1 17765
```

Use W to accelerate, S to brake and X to coast. The selected power stays in
effect until the next command. Use 1, 2 or 3 to choose a lane and steer toward
the gate highlighted in mint. Escape closes the window, including after the
finish. Add `CONSOLE` for a text-only session or `AUTO` for an automatic driver.
Switchyard has its own course, controls and TCP protocol and requires only
the executable and system libraries. [Setup and validation](docs/TCP.md)

## Build and validate

Host C11 build:

```sh
cmake -S ports/stuntcarracer -B private/scr-host64 -DCMAKE_BUILD_TYPE=Debug
cmake --build private/scr-host64
ctest --test-dir private/scr-host64 --output-on-failure
private/scr-host64/scr-assets path/to/Disk.1 --extract private/game-data.bin
private/scr-host64/scr-preview-test private/game-data.bin
private/scr-host64/scr-session-test private/game-data.bin
private/scr-host64/scr-natural-race-test private/game-data.bin
```

The 25 Linux host suites pass with strict warnings and ASan/UBSan, including a
TCP loopback test. Real-data tests cover
repeated races, season/replay/storage, all preview views and a naturally completed
opponent race without driving input or trainer. The separate verification harness
executes original PAL 68000 routines; it is not linked into the game. This revision
adds 28,264 bounded comparisons: 13,000 opponent, 8,000 league, 5,200 menu,
2,000 records and 64 preview frames. Shared visibility/scene/menu regressions were
also rerun. Limits, substituted platform leaves and hashes are in `analysis/rea/`.

Build with the extracted Linux-host MACPPC SDK under Linux/WSL:

```sh
export AROS_PPC64_SDK=/absolute/path/to/aros-ppc64-sdk-20261117
cmake -S ports/stuntcarracer -B private/scr-aros-ppc64 \
  -DCMAKE_TOOLCHAIN_FILE=cmake/aros-ppc64.cmake -DBUILD_TESTING=OFF \
  -DCMAKE_BUILD_TYPE=Release \
  -DSCR_AROS_AHI_INCLUDE_DIR=/path/to/matching/kaffeine/workbench/devs/AHI/Include/C
cmake --build private/scr-aros-ppc64
```

The include option supplies the genuine AHI header omitted by the current SDK;
omit it when the SDK contains that header. The build enforces AROS/PPC64 macros,
8-byte pointers/APTR and 4-byte ULONG. Executables are AROS ELF64 big-endian
PowerPC64 ELFv1. See [application details](docs/AROS-PRACTICE.md) and
[SDK provenance](../../analysis/STUNTCARRACER-MACPPC-SDK.md).

## Coverage and remaining work

Detailed translations: [opponent](docs/OPPONENT.md), [league](docs/LEAGUE.md),
[menus](docs/MENU.md), [preview](docs/PREVIEW.md), [records](docs/RECORDS.md),
[loop](docs/LOOP.md), [physics](docs/PHYSICS.md), [contact](docs/CONTACT.md),
[source frames](docs/SOURCEFRAME.md), [audio](docs/AUDIO.md),
[AROS audio](docs/AROS-AUDIO.md).

The TCP adapter builds for AROS PPC64 and Linux. Two PPC64 AROS guests completed
Switchyard in `scr-game-aros` using native windows and USB keyboard input.
Legacy serial-link racing, TNT data, blocking palette fades and the complete masked-portrait
statistics layout remain unfinished. [TCP transport](docs/TCP.md)
Standings use a compact native composition of original fonts/panels. Native
event/timer scheduling replaces original interrupt/polling interleaving. Only the
supplied PAL executable is the binary oracle; NTSC follows source timing. QEMU
checks do not establish physical G5 or audible AHI correctness.

## Provenance

Algorithms/offsets were investigated against Vesuri's Unleashed tag `1.1`, commit
`290ddb0c71ad47485a5ab678156ec87cf68b2121`, and the supplied PAL image. Original
game: Geoff Crammond / Microstyle (1989). Framerate Unleashed: Vesuri/dA JoRMaS;
the slave also credits Codetapper/Action and StingRay. The fetched tag has no
tracked LICENSE/COPYING and is not described as permissively licensed. No game
data, SDK or OS libraries are distributed with the application package. Private
inputs and screenshots stay under `private/`.
