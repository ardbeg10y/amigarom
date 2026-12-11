# Composed physics, spawn and practice frame state

`scr_simulation.c` composes translated original operations over one shared
game-state buffer. No interpreter is included in the native implementation.
The original CPU is used separately by the verification harness.

`scr_simulation_physics` follows complete `updateGamePhysics` order:

1. Matrices and wheel corners.
2. Actual three-wheel track contact and expected surface heights.
3. World-to-local velocity, wheel speed and view angles.
4. Complete suspension/damage/countdown/opponent-force calculations.
5. Under `frameProcessingFlag`: orientation, steering, secondary coordinates,
   drag, damping, angular integration and tertiary coordinates.
6. Linear integration and world position/angle updates.

This is all17 source calls when the gate is set; the gate-clear path retains
the original subset. `last_stage` records which stage failed on invalid input.
Sound calls are emitted as ordered native events, not hardware DMA operations.

`scr_simulation_spawn` translates complete `initializePlayerAtSegment`:
backward search for a permitted spawn, state clear, original grid-derived pose,
camera/road setup, the complete physics call, height/lateral adjustment,
suspension initialization and chain/start fields. Invalid maps with no valid
spawn are bounded and rejected rather than looping forever.

`scr_simulation_prepare_frame` translates the practice-mode physical state
portion of `processGameFrame`: camera/grid conversion, grid and subgrid search,
straight/diagonal/curved geometry, road flags and progression/visibility state.
It retains the source off-grid path. Active opponent/network modes are rejected
at this entry; their processing cannot be silently omitted. The original
graphics command-queue preparation and complete render phase are not included.

## Binary-backed checks

`compare_68k_simulation.py` passes:

- 1,000 complete `updateGamePhysics` calls across all8 original tracks, with
  500 gate-clear and 500 gate-set cases.
- 1,000 complete `initializePlayerAtSegment` calls, including original backward
  spawn search and both start/respawn height branches.
- 1,000 practice-mode `processGameFrame` state preparations, including grid,
  adjacent-cell and off-grid paths.

Every case compares all408,540 state bytes. The only audio boundary replaces
playSample by RTS in emulator RAM and compares ordered sound events. For frame
preparation, clearRenderBuffers is also replaced by RTS and the source's
`framesToProcess` early return stops before original graphics commands. These
explicit boundaries exclude no physics or contact calculations from their
respective complete entry checks, but do exclude graphics/hardware behavior.

The [report](../../../analysis/rea/stuntcarracer-simulation-cpu-comparison.json)
contains hashes, addresses, boundaries and all3,000 results. These are isolated
calls on identical valid track/state preconditions, not a whole-race replay or
AROS PPC64 runtime test.
