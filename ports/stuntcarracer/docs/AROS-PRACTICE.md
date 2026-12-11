# AROS PPC64 application entry

`aros_practice_main.c` builds `scr-game-aros` and the retained `scr-practice-aros`
alias. Both open local menus by default and use native [session](SESSION.md),
Intuition/cybergraphics, AHI and timer.device. Window title:
`Stunt Car Racer - AROS PPC64`. Real MACPPC SDK builds and native PPC64 AROS QEMU
keyboard/menu/AI/render execution have been checked.

```text
scr-game-aros Disk.1 [track 0..7] [NTSC] [NOSOUND]
```

No track means original game-mode/name entry. An explicit track starts practice.
Timing defaults to PAL; optional tokens may occur in any order, once each. The
disk is decoded with `scr_load_disk`; session owns state and original asset copies.
A true-colour screen/cybergraphics.library V40 is required. Workbench icon startup
is not implemented. Game data is required and not distributed.

Arrows navigate and drive; Return confirms; left/right rotate preview. Space is
fire/boost and confirms finish after release. Escape returns from menus/preview,
aborts racing to results or returns from practice. F10, close gadget or Ctrl-C
exits. P pauses; F6/Help retain trainer actions. OS autorepeat is ignored; focus
loss releases input. Mapped joystick keys are removed from the original keyboard
matrix to preserve control priority.

AHI opens only for driving, using two 512-frame blocks. NOSOUND skips it. The host
stops/closes AHI before committing transitions that replace the mixer-owning loop,
clears input and rebases EClock. Device failures are reported. Run from a writable
directory for native career storage.

One asynchronous timer.device UNIT_MICROHZ request supplies idle wakeups at
20,000 µs PAL or rational 16,666/16,667 µs NTSC. Menus/pause/finish may use Exec
Wait. Active driving polls events and presents immediately: no FPS cap, VBlank
wait or rendering sleep. Simulation derives ticks from monotonic ReadEClock and
its frequency with integer fractional carry. It never calls advance(0), which
would still perform a source physics step. Loading/menu time is excluded.

Tick frames are reused; extra renders use private state/contexts and cannot
advance live AI, RNG, damage, input or audio. Poses retain PAL/NTSC updates;
interpolation is absent. Startup requests a 131,072-byte AROS stack. Cleanup
aborts/waits pending timer/audio IO and closes devices/requests/ports before
freeing session/window resources.

Native QEMU checks cover startup, USB keyboard navigation, preview rotation,
racing, results, standings, save/load and exit. The minimal target runs NOSOUND
because AHI is not configured. Physical G5 and audible AHI remain untested.
