# Suspension, countdown and steering

`scr_dynamics.c` translates the complete suspension state calculations,
`handleRaceStartCountdown`, car-height/start-roll helpers, multiplayer-side
swap test, opponent collision-force application and `calculateSteeringResponse`
from tag1.1. It operates on the same big-endian state buffer as physics/contact.
Steering loads exact configuration from the current or neighboring track
segment and retains high-byte accesses and wrapping word/Q15 arithmetic.

`scr_dynamics_run` exposes countdown, opponent collision and full suspension;
`scr_dynamics_steering` takes matching physics/track contexts. The full physics
composition calls them in source order. Invalid context sizes/modes are rejected.

The source's `playSample` calls become an ordered array of at most two sample
events. The host copies dynamic impact/grind/sample-volume fields and submits
the requested effects to the audio module. A source collision sound followed
by an impact sound remains in that order; output is not an unordered bit mask.

Verification: `compare_68k_dynamics.py` executes 1,000 cases for each of four
entries, comparing all408,540 state bytes and ordered audio events. The supplied
binary's playSample entry is replaced by RTS only in emulator RAM and its calls
are recorded. Suspension/countdown/steering instructions are unchanged.

The native implementation and original CPU match in all4,000 cases. Full
composed-physics/spawn tests provide additional integration checks. This does
not validate Paula DMA or a complete original race/render loop.
