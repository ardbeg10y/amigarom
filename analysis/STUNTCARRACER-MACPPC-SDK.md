# MACPPC SDK build and native runtime — 17 November 2026

Latest revision: [local opponent and career flow](STUNTCARRACER-LOCAL-RACING-PROGRESS.md)
adds AI, menus, previews, seasons, replay and native saves while retaining
[uncapped 3D rendering](STUNTCARRACER-UNCAPPED-RENDER.md). The evidence below
records the preceding SDK bring-up revision; its missing-system list is historical.

The SDK is now installed, and the native practice port **builds, links and runs
under PPC64 AROS in QEMU**. This replaces the earlier SDK discovery report.
Opponent AI/network, original menus/saves and TNT remain absent; audio playback
and physical G5 hardware have not been tested. Missing-feature mask: `0x18`.

## SDK and build

[MACPPC PR #43](https://github.com/ardbeg10y/macppc/pull/43) is merged. The
validated SDK package was built from packaging commit
`6f020b9b0b3f099d9495567ecca53d67791a67d0`. The installed archive is
69,946,640 bytes, SHA256
`ee3c83972318d56a74be80e6290de471612484097e6cd4cee385cd713d023c15`.
Its compiler is GCC 10.5.0 with binutils 2.32, hosted by Linux x86-64/WSL.

Local SDK:
`/home/jsopanen/aros-g5-sdk-validation-20261117/sdk-final/aros-ppc64-sdk-20261117`.
Kaffeine source: `31b5be97e3cbec785eba43b5e48328bbe5c700cf`, with MACPPC patches.

The package lacks `devices/ahi.h`. The build uses the genuine version 6.1 header
from the matching Kaffeine source tree through `SCR_AROS_AHI_INCLUDE_DIR`.
Its SHA256 is
`506634db8f6e2a9e60367b6c8583883cf4bb9bb530971018b550bdfbb737d036`.
No SDK header or compiler was modified; no substitute declarations were added.

Reproduce from the workspace root inside WSL:

```sh
export AROS_PPC64_SDK=/home/jsopanen/aros-g5-sdk-validation-20261117/sdk-final/aros-ppc64-sdk-20261117
cmake -S ports/stuntcarracer -B /home/jsopanen/.cache/amigarom/scr-aros-ppc64-sdk \
  -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/aros-ppc64.cmake \
  -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release \
  -DSCR_AROS_AHI_INCLUDE_DIR=/home/jsopanen/aros-g5-sdk-validation-20261117/kaffeine/workbench/devs/AHI/Include/C
cmake --build /home/jsopanen/.cache/amigarom/scr-aros-ppc64-sdk -j 4
```

All four executables build with strict warnings and `-Werror`. The AROS backend
and entry retain the SDK inline-header exception `-Wno-volatile-register-var`.
Compiler guards check AROS/PPC64, 8-byte native/APTR pointers and 4-byte ULONG.
`readelf` identifies the files as AROS ELF64, big-endian, EM_PPC64, ELFv1;
ET_REL is the AROS application load format. SDK `nm -u` is empty for every file.
They contain native C runtime code, with no embedded 68000 interpreter.

## Target execution

QEMU 10.2.1: `mac99,via=pmu`, `970fx`, 1024 MiB, MACPPC-compatible OpenBIOS
SHA256 `d887db7ae55689612a4355d49f3eee74b492e27272fa3477edcd4e7f414aae94`.
The distribution OpenBIOS did not reach the shell; results below use the known
compatible image. Boot logs confirm `MSR=8000000000002000` and the PPC64 AROS
shell. A separate test kernel was linked from the SDK validation build's
existing kernel objects, adding the programs, runtime libraries and private
Disk.1 through a USTAR boot archive. Original kernel object/archive hashes
were checked unchanged; the installed SDK and original kernel were not replaced.
The test boot archive contains private game data and is not in the release ZIP.

`scr-runtime-probe RAM:Disk.1` reports pointer size 8 and uint32 size 4, decodes
the actual disk, and runs 800 UP+FIRE ticks on each track. Each advance must
produce one simulation step; any missing drawing command fails the probe.
All 6,400 ticks pass. Complete final 192,000-byte RGB frame CRC32s match the
independent x86-64 host build:

| Track | RGB CRC32 |
| --- | --- |
| 0 | a4d12e18 |
| 1 | 61d7cbf2 |
| 2 | 6d9577a9 |
| 3 | 54bb16eb |
| 4 | 55fe9be7 |
| 5 | d3575807 |
| 6 | f9aee025 |
| 7 | 9112e160 |

The target also writes a PPM with `scr-practice`, and the probe rejects absent
input. This demonstrates native startup, stdio, disk decoding, physics/contact,
gameplay scheduling and rendering on the requested ABI. It is a bounded replay,
not a complete race or new original-68000 comparison.

The minimal test image lacked cybergraphics.library. Its matching Kaffeine
sources were compiled into an isolated test directory and added to the test
boot archive. `ScalePixelArray` opened a window but produced no pixels on the
firmware framebuffer. The backend now scales RGB bytes with nearest-neighbour
sampling and writes bounded tiles through `WritePixelArray`; scratch allocation
is fixed at 192 KiB and each row stride fits UWORD. Captured screenshots show
the original cockpit, HUD, mountains and track in a 640x400 game window on an
800x600x32 screen. This checks actual pixels, beyond accepting a zero API return.

PAL track 0 exits through USB Escape; NTSC track 7 exits through USB F10.
Both return to the shell with zero omitted drawing commands and no fatal
serial diagnostics. Default audio startup correctly reports the absent AHI
device and releases the window/game state. `NOSOUND` explicitly bypasses AHI;
duplicate options are rejected. Successful audio playback is not established.
Seventeen host ASan/UBSan suites also pass after the presentation changes.

## Artifacts and evidence

- [Native package](../ports/stuntcarracer/dist/StuntCarRacer-AROS-PPC64-practice-20261117.zip):
  four unstripped executables as tested, README and SHA256SUMS; no original data,
  SDK or OS libraries. ZIP SHA256:
  `ed7ff13b23f943caf21ea0356b96a0c2121860d70d64080d051576482d666489`.
- [Build receipt](rea/stuntcarracer-ppc64-sdk-build.json): compiler, source,
  input and binary hashes, ABI metadata and explicit runtime limits.
- [Headless results](rea/stuntcarracer-ppc64-qemu-headless.json) and
  [serial log](rea/stuntcarracer-ppc64-qemu-headless.log).
- [PAL GUI results](rea/stuntcarracer-ppc64-qemu-gui-pal.json) and
  [serial log](rea/stuntcarracer-ppc64-qemu-gui-pal.log).
- [NTSC/error results](rea/stuntcarracer-ppc64-qemu-gui-ntsc-and-errors.json) and
  [serial log](rea/stuntcarracer-ppc64-qemu-gui-ntsc-and-errors.log).
- Screenshots remain local under `private/stuntcarracer-ppc64-validation/`:
  `native-pal.png` and `native-ntsc.png`.

Run on AROS PPC64 with a true-colour public screen, cybergraphics.library V40
and the matching C runtime libraries:

```text
scr-practice-aros Disk.1 0 NOSOUND
```

Remove `NOSOUND` when the configured default AHI unit is available. Physical G5
execution, audible AHI, resize/focus stress and physical gamepads still need
validation. Opponent AI/network, original menus/league/save flow and TNT are
unfinished. The NTSC application runs, but original binary comparisons still
use the supplied PAL executable.
