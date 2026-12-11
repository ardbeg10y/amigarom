# AROS AHI output backend

`src/scr_aros_audio.c` is an actual `ahi.device` client using the upstream
AROS device and Exec headers. It has no host fallback that reports success.
This backend now compiles and links with the MACPPC PPC64 SDK, using the genuine
AHI header from its matching Kaffeine source tree. The QEMU test image lacks
ahi.device, so successful playback remains **unverified**. `NOSOUND` explicitly
permits window/input/timer testing without AHI; default startup reports an AHI
open failure and releases the window and game state.

The API uses an opaque native state and takes a previously initialized
`scr_audio` mixer. Zero-initialize `scr_aros_audio`, call
`scr_aros_audio_open(&stream, mixer, frames)`, then
`scr_aros_audio_pump(&stream, &submitted_frames)` to prime playback. The pump
returns without waiting for unfinished IO. Include
`scr_aros_audio_signal_mask(&stream)` in the game's Exec `Wait()` mask and call
the pump again when that mask is signaled. Other game/input/timer work belongs
in the same event loop; this module never blocks on a full audio queue.

The backend opens the configured default AHI unit with request version 4,
creates a reply message port and two request structures, copies the opened
request as specified by AHI's double-buffer contract, and links consecutive
`CMD_WRITE` submissions using `ahir_Link`. Each buffer contains native signed
16-bit interleaved stereo, with the portable mono mixer duplicated into left
and right. `io_Length` is **frames × 2 channels × 2 bytes**, not a sample count.
AHI volume is `0x10000`, balance `0x8000`; output rate is the mixer's configured
rate. Block sizes are bounded to 128–8192 frames.

Two queued blocks can add up to `2 * frames / sample_rate` seconds of latency.
Call the initial pump after setting the desired sound state. For example,
512-frame blocks at 48 kHz queue at most about 21.3 ms. The backend provides
no asynchronous task or hidden game scheduler, and no underrun concealment.

Each pump first reaps completed requests using `CheckIO` followed by `WaitIO`;
only a nonpending buffer is refilled. At most two buffers are mixed/submitted
per call. `scr_aros_audio_close` aborts unfinished IO and waits for every
submitted request before closing the device or freeing requests, message port
and sample buffers. It also handles partial allocation/open failure. The
owning task must call open/pump/close; the port's signal belongs to that task.

On a mix or device IO error, the API reports a failure enum and records the
underlying error in `stream.last_error`; the caller should close the stream.
The previous blocks may still be queued until close aborts/reaps them.

Primary source contracts inspected from the pinned AROS checkout at
`/home/jsopanen/.cache/amigarom/aros-source`:

- `workbench/devs/AHI/Include/C/devices/ahi.h`: `AHIRequest`, `AHIST_S16S`,
  `AHI_DEFAULT_UNIT` and request layout, including native-width private fields.
- `workbench/devs/AHI/Examples/Device/PlayTest/PlayTest.c`: opened request copy,
  linked sends and buffer/request lifetime.
- `workbench/devs/AHI/Device/devcommands.c:796`: `CMD_WRITE` byte-length,
  position, volume and link contract; fields except device/unit/command may be
  trashed, so the backend rewrites all submission fields on every reuse.
- `workbench/devs/AHI/Device/devcommands.c:1169`: completed/unlisted link
  handling. Device internals reverse link direction; the backend tracks its
  own pending/tail state rather than relying on the request's trashed link.
- `workbench/devs/AHI/Docs/ahidev.texinfo:1230`: double-buffer workflow.

Validation performed on 2026-11-16: the available AROS m68k SDK compiled the
backend into `private/stuntcarracer-build/scr_aros_audio-m68k-api-check.o`,
identified as ELF32 big-endian Motorola 68000 relocatable. This verifies the
actual AROS API names, structures and calls against that SDK, **not PPC64
layout, PPC64 ABI, linking, IO execution or playback**. No audio runtime was
available for executing backend tests.

Compile command used in Ubuntu WSL:

```sh
/home/jsopanen/.cache/amigarom/aros-build/bin/linux-x86_64/tools/crosstools/m68k-aros-gcc \
  -std=gnu11 -Os -m68000 -msoft-float \
  -Wall -Wextra -Wconversion -Werror -Wno-volatile-register-var \
  -I ports/stuntcarracer/src -c ports/stuntcarracer/src/scr_aros_audio.c \
  -o private/stuntcarracer-build/scr_aros_audio-m68k-api-check.o
```

GNU C mode is required by the current generated AROS Exec inline headers'
`asm` keyword. The `volatile-register-var` diagnostic is suppressed for those
headers; the application source remains checked with the listed strict flags.
The portable mixer is separately tested as C11 with `-Wpedantic`, ASan and
UBSan. The real PPC64 build still needs to be checked using its actual SDK.
