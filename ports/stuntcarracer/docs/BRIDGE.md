# Original drawbridge animation

`scr_bridge_update` translates the complete `animateDrawBridge` routine from
Vesuri's tag 1.1, including the Unleashed elapsed-frame phase update. It keeps
the source wrapping-byte phase reset, player/opponent proximity inhibition,
mirrored profile writes, high-bit sentinel and unusual offsets 0x10/0x13 used
for one generated height. All game-state/profile values remain big-endian.

The source relocated BSS pointer is represented by an optional explicit
84-byte generated-vertex buffer. The practice renderer instead rebuilds its
native mesh from the changed profile after the original once-per-display
animation call. This makes subsequent contact and rendering use the same
moving geometry. No original address becomes a host pointer.

`compare_68k_bridge.py` passes 4,000 comparisons against the supplied PAL
executable, comparing all 408,540 game-state bytes and all 84 generated render
bytes. It executes the complete original routine without substituting any
callee. The BSS pointer is redirected to an isolated test buffer only in
emulator RAM. Results are in
[the comparison report](../../../analysis/rea/stuntcarracer-bridge-cpu-comparison.json).

PAL multiplier 6 is binary-validated. Multiplier 7 follows the public NTSC
source but is not validated against a matching NTSC executable. No AROS PPC64
execution is established by these host comparisons.
