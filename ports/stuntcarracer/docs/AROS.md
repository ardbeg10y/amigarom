# AROS window and input backend

`src/scr_aros.c` is a real Intuition/cybergraphics implementation. It is not a
host mock and does not include fabricated SDK declarations. The MACPPC SDK
builds and links this backend for AROS PPC64. QEMU checks now show gameplay
pixels and clean Escape/F10 exit. Physical G5, resize/focus stress and audible
AHI output remain unverified. See the separate
[SDK report](../../../analysis/STUNTCARRACER-MACPPC-SDK.md).

## Implemented operations

- `scr_aros_open`: opens Intuition V39 and cybergraphics V40, locks the current
  public screen, requires an RTG bitmap deeper than eight bits, and opens a
  resizable Intuition window with its own message port. It copies the title
  into owned storage (maximum 127 bytes) and allocates a 320x200 RGB24 frame.
  Every failure path releases resources already acquired.
- `scr_aros_present_rgb`: copies exactly 192,000 R,G,B bytes into owned storage,
  then scales using nearest-neighbour RGB-byte sampling and sends bounded
  4096-by-16 tiles through `WritePixelArray` with `RECTFMT_RGB`. Tile strides
  fit UWORD even for very wide windows; scratch memory is bounded at 192 KiB.
  This avoids the temporary HIDD bitmaps required by `ScalePixelArray`, which
  left the firmware framebuffer blank in the first target screenshot. The
  image fills the current inner window area. Byte sampling avoids packed-pixel
  endian assumptions. Aspect-ratio/fullscreen policy is not imposed here.
- `scr_aros_poll`: nonblocking dispatch for rawkeys, close requests, resize,
  refresh and activation changes. It copies message fields and replies every
  dequeued IntuiMessage before returning. The caller never owns an OS message.
  Rawkey events feed `scr_input_rawkey` and report its trainer action to the
  caller. OS-generated repeat events are reported but do not retrigger input
  state or trainer actions; this is the chosen physical-key event policy.
- Resize redraws the retained frame. Refresh uses `BeginRefresh`, redraw and
  `EndRefresh`. A clipped or hidden destination may write zero pixels; that is
  not claimed as proof of successful display presentation.
- Focus loss clears held keyboard/joystick state while preserving the input
  obfuscation counter, preventing stale held keys when release events occurred
  outside the active window.
- `scr_aros_signal_mask` exposes the real UserPort signal bit as a 32-bit Exec
  signal mask, allowing the caller to combine it with its timer/audio signals.
  No busy wait, timer scheduling or game simulation policy is supplied here.
- `scr_aros_close`: closes the window before unlocking the screen and closing
  libraries, then frees the owned frame and context. The implementation relies
  on AROS `CloseWindow` to stop message delivery, reply remaining queued events
  and dispose its private UserPort. It never detaches or shares this port.

All operations must run on the task owning the window. Callers must leave their
game loop on `SCR_AROS_EVENT_CLOSE` and then call `scr_aros_close`; a close gadget
event does not itself free the backend. `scr_aros_present_rgb` retains no caller
pixel pointer. Library bases are stored per context through the real generated
`__INTUITION_LIBBASE` and `__CYBERGRAPHICS_LIBBASE` hooks, avoiding globals that
would conflict with other native backends. Exec `SysBase` is supplied by normal
AROS application startup. Tag pointer values use native `IPTR` casts, never
32-bit `ULONG` casts.

Physical gamepad acquisition is not implemented by this window backend.
Keyboard controls are functional through Intuition rawkey events; a future
gamepad driver can feed the existing `scr_input_set_joystick` interface. The
native application entry now wires gameplay, simulation timing, trainer state
and the audio backend. No original 68k hardware registers are read or written here.

## API references examined

The local AROS source checkout is commit
`656d2825b63dce8e3acca5e139197864169dc209`, at
`/home/jsopanen/.cache/amigarom/aros-source` in Ubuntu WSL.

| API / contract | Local upstream reference |
| --- | --- |
| Window tags, rawkey messages and resize events | `developer/debug/test/cgfx/scalepixelarray.c:94` and `:127` |
| RGB pixel writing and clipping | `workbench/libs/cgfx/writepixelarray.c` |
| Temporary bitmap requirements of the replaced scaling path | `workbench/libs/cgfx/scalepixelarray.c` |
| RGB24 byte order | `workbench/libs/cgfx/writepixelarray.c:63` |
| RTG and depth attributes | `workbench/libs/cgfx/getcybermapattr.c:35` |
| CloseWindow ownership and queued message cleanup | `rom/intuition/closewindow.c:176` onward |
| Why the backend does not use ModifyIDCMP(win, 0) for teardown | `rom/intuition/modifyidcmp.c:27` onward |
| Library-base customization macros | SDK `include/proto/intuition.h`, `include/inline/intuition.h`, `include/proto/cybergraphics.h` |

The API sources establish the intended interfaces. They do not establish
behavior on an unavailable PPC64 ABI or a running target.

## Bounded SDK compilation check

The installed compiler is GCC 6.5.0, with the real existing m68k AROS headers.
This command completed successfully without diagnostics:

```sh
/home/jsopanen/.cache/amigarom/aros-build/bin/linux-x86_64/tools/crosstools/m68k-aros-gcc \
  -std=gnu11 -Os -m68000 -msoft-float \
  -Wall -Wextra -Wpedantic -Wconversion -Werror \
  -Wno-volatile-register-var -fmax-errors=8 \
  -I /mnt/c/Users/jsopanen/Development/AMIGAROM/ports/stuntcarracer/src \
  -c /mnt/c/Users/jsopanen/Development/AMIGAROM/ports/stuntcarracer/src/scr_aros.c \
  -o /home/jsopanen/.cache/amigarom/scr-aros-api-check.o
```

GNU C extensions are required by the SDK's register-call inline assembly. A
strict `-std=c11` attempt failed in those existing headers because they use
`asm`. The narrowly scoped `-Wno-volatile-register-var` suppresses a warning
from the existing SDK's m68k register-call macros. It is not an assertion about
the PPC64 SDK's requirements.

`m68k-amiga-aros-objdump -f` identifies the result as `elf32-m68k`, architecture
`m68k:68000`. `nm -u` lists only `SysBase`, libc allocation/copy functions and
the input module functions; Intuition/cybergraphics base symbols are not global
unresolved dependencies. This object has not been linked or run. It is an API
compilation check, not a 32-bit game port and not the requested PPC64 build.

For target integration, compile this source only for real AROS and link it with
the input module and normal AROS startup/libc. Keep it excluded from ordinary
host builds. Retain the application's separate AROS PPC64 macro, pointer-size
and SDK ABI checks; this backend's AROS-only compilation guard intentionally
permits the bounded m68k API check above. A real PPC64 SDK must still validate
the library call ABI, window lifecycle, input codes and frame presentation.
