# Original coordinate and visibility producer

`scr_visibility` translates the tag1.1 `StuntCarRacer.s` routines rather than
using the partial mesh painter. The original big-endian game aliases remain
serialized bytes. Original BSS edge pointers become integer virtual handles
with base `0x1000`; the high byte retains the source clipping flags. No guest
address is cast to a native pointer.

The translated routines include `prepareFrameRendering` (13772), camera/grid
conversion (9235), segment view conversion (9093), `processTrackVisibility`
(14250), its characteristic/vertex preparation (3928–3989),
`processRenderData` and barrier-post extension (14560–14688),
`shiftCoordinateArrays` (14216), `processTrackSegments`,
`generateTrackEdgeLines`, and `drawTrackLines` (16982). Opponent coordinate
projection also uses the original `updateCoordinateTransforms` ordering.
Source line references are for the recovered tag1.1 file.

Native context arrays explicitly represent the original BSS. The 80-entry
`segment_data` table includes the source contiguous `segmentDataPointers`
and `drawBridgeSegmentPointer` storage. Each entry is a byte offset into
`segment_geometry`, including valid offset zero. The original 10,000-byte
edge storage has a 272-byte guard because its capacity check precedes the
last variable-sized record. Calls reject malformed indices or storage
overruns instead of corrupting host memory.

`compare_68k_visibility.py` executes recovered, relocated 68000 code under
machine68k 0.5.1 without patching instructions. A deterministic 2,250-case
run compares all 408,540 game bytes, the complete 1,648-byte queue, and every
produced edge byte for fifteen entry points. Original edge addresses are
normalized to native virtual handles. Tests include active barrier-post
preparation, clip/sign combinations, both direction modes, interpolation
wrap, and queue repair. The report is
`analysis/rea/stuntcarracer-visibility-cpu-comparison.json`.

`test_visibility.c` independently checks serialized vertical-edge samples,
terminators, capacity rejection, invalid handles, empty visibility scans,
barrier rejection, and queue binding. Host validation does not establish
AROS PPC64 execution. The complete producer/frame composition is separate
from these source routines; collision, networking, cockpit overlays, and
presentation are outside this module. The separate `scr_sourceframe`
composition now validates the complete original producer and scene path;
see [SOURCEFRAME.md](SOURCEFRAME.md) for its bounded whole-scene proof.
