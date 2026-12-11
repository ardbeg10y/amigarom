# Primary gameplay font and HUD

`scr_hud.c` translates the original primary font control-byte parser, shifted
two-word glyph masks, transparency, backspace, seven-pixel spacing and cursor
wrap. Foreground/background masks retain their original meaning and layout.
The alternate player-name font is explicitly unsupported by this API.

Translated HUD paths include lap-time display, fuel digits, static L/B labels,
speedometer, game messages and distance digits/leader selection. Source byte
and word wrapping is retained. The speedometer copies the complete first bar
row into its second row, as the original does; it does not independently paint
only the changed span in both rows.

The practice loop keeps HUD pixels between frames. The scene renderer writes
to a separate scratch frame, and the original central viewport and lower edge
copy regions are copied into the selected native frame. This prevents a new
road frame from erasing incremental HUD changes.

`compare_68k_hud.py` passes 5,000 comparisons against the supplied PAL code:
1,000 each for character processing, lap times, speedometer, messages and
distance display. Every comparison checks all 408,540 game bytes and the
complete selected 32,000-byte planar framebuffer. Font, lap, speedometer and
message drawing execute their original bodies without substituted drawing
leaves. Distance icon blits use a declared RAM-only RTS boundary, with ordered
object IDs checked; the separate overlay oracle checks masked pixel bodies.

One native framebuffer replaces original two-buffer duplication. This is not
a complete original gameplay-frame equality test or AROS PPC64 execution.
See [the comparison report](../../../analysis/rea/stuntcarracer-hud-cpu-comparison.json).
