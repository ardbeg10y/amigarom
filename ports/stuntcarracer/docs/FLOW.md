# Local main-loop restart and end decisions

`scr_flow_after_display` translates the original local main-loop section after
its once-per-display jobs: buffer-sync/end gating, outcome flags, impact-hole
selection, display toggle, off-track height check, wrapping restart countdown,
blink gating, restart segment and Escape exit conditions.

The result separates four original branch destinations: continue, restart,
game over and return to menu. Network mode is explicitly rejected. Display
buffer addresses are replaced by the native presentation backend; the source
toggle byte is retained. Blocking audio, fade, message, fire-wait and menu
entry routines are caller boundaries.

The practice loop dispatches restart through the translated player-spawn
routine and stops audio on session exit. Its initial-frame presentation around
restart is a native policy; it does not reproduce the original two-buffer
initialization/fade sequence. The AROS entry ends the process on session exit
because the original menu/save flow is not available yet.

P toggles native pause on a key-down edge. Pausing stops the mixer and freezes
simulation/time accumulation; resuming restarts engine audio. That scheduling
policy is not an emulation of the original blocking pause routine or interrupt
interleaving. Game messages and the original pause panel remain a rendering gap.

`compare_68k_flow.py` checks 4,000 cases against execution of the supplied PAL
main-loop decision section. It compares all 408,540 game bytes and the original
branch destination, covering continue, restart, game over and Escape exit.
Presentation/audio/pause leaf callees are RTS boundaries only in emulator RAM;
the display-toggle side effect and supplied keycheck flags are explicit test
hooks. Execution stops at the original restart/menu destinations. Results:
[CPU comparison](../../../analysis/rea/stuntcarracer-flow-cpu-comparison.json).
