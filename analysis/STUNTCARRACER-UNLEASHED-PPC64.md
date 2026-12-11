# Stunt Car Racer Unleashed: PPC64 port investigation

Current status (17 November 2026): the MACPPC SDK now builds native PPC64
applications, and the eight-track diagnostic and gameplay window run under
PPC64 AROS in QEMU. See [the SDK/runtime report](STUNTCARRACER-MACPPC-SDK.md)
and [current practice progress](STUNTCARRACER-PRACTICE-PROGRESS.md).
The remaining contents below preserve the earlier investigation snapshot.

Follow-up: physics, rendering, audio and input translations and real AROS
backends have now been added. Read [the current native progress report](STUNTCARRACER-NATIVE-PROGRESS.md)
for binary-backed CPU comparisons and remaining integration work. The recovery
observations below record the preceding investigation.

Updated 2026-11-16. Target confirmed by the user: **AROS PPC64**.
The new archive resolves the missing game-image blocker from the previous
Stunt Track Racer installer investigation. A portable native data module has
been implemented and tested. **The playable game and AROS PPC64 executable are
not complete.**

## Supplied package and REA evidence

Input: `C:/Users/jsopanen/Downloads/StuntCarRacerUnleashed_v1.1_0222.lha`.
Size 547,786 bytes; SHA-256
`1d0dcec26d7dd82577119d35ed081a353569bb483cc1dca3e572fd01c147b991`.
7-Zip extracted all eight members, totaling 623,407 bytes, into ignored
`private/stuntcarracer-unleashed/`. The archive remained unchanged. README and
manual instructions were treated as reference content, not user instructions.
No bundled program, installer or external-source build script was run.

Key members:

- `Disk.1`: 468,480 bytes, SHA-256
  `5879d564bfbcf37906c280c04c5720af7ce9be33e0a6786367674bea24560dc3`.
- `StuntCarRacerUnl.slave`: 130,308 bytes; a single-code-hunk outer WHDLoad
  container, version 17. Header declares 512 KiB base and 544 KiB expansion
  memory, entry at payload `0x188` / file `0x1a8`, exit rawkey `0x59`.
- Manual, README and four icon files. The archive does not contain source.

REA's known LHA/HUNK and Windows native m68k restrictions remain applicable.
The eight extracted members were repackaged as a derived ZIP for the supported
REA archive route; each ZIP member was checked against the extracted bytes.
Derived ZIP SHA-256:
`a20e6598c48b12f64602a727b1ae0609e3432847d687730fad5227d0f63f5692`.

REA inspection completed with no integrity contradictions:

- Manifest: `agm_ff6e5240ecd1727144bff0216382fb0f967de4f85193a474a25f399d3567f3e7`
- Inspection: `ev_24a478b872d08f5e7075befabcd8ada8c3ec41bdda6dd0096130d9f6da23159d`
- Inventory: `ev_ac50d69469691794830407dd5c68a708cb6ff0c14422250b89374d1507c8634e`
- Summary: `ev_70e74a158aba1b0708a92f7f18983581ea5bdfca4282f16e7c2e1d5bb78f7cfe`

The full [REA evidence bundle](rea/stuntcarracer-unleashed-inventory.json) is
saved and the REA session was closed. This inventory does not establish runtime
behavior. Native observations below use separate GNU objdump and amitools static
inspection; they are not represented as REA native decompilation.

## Code and data recovery

The [bounded startup disassembly](rea/stuntcarracer-unleashed-startup.txt)
confirms an embedded executable at slave code offset `0x426`, original file
offset `0x446`. The DBRA copy loop copies 24,434 longwords (97,736 bytes).
Its SHA-256 is
`e422c5c0265e087d249d5443446acac5ca72e72c8d3a47c5ff50e12398faf6d8`.

amitools successfully parsed that embedded executable into six HUNK segments:
CODE, BSS, DATA, chip DATA, BSS, chip BSS, with relocation tables. See
[the HUNK inventory](rea/stuntcarracer-unleashed-game-hunks.txt). The outer
slave is therefore carrying rebuilt game code as well as loading disk data.

`Disk.1` has marker `0x6000007a` at offset `0x2c00`. The loader's original-image
branch reads 408,544 bytes from `0xe898`, decrypts with seeds `0xc905b365`,
`0xa0cff27b`, `0x59f3a592`, and discards the first decrypted longword. The last
two dynamic bit-test indexes reduce to bits 5 and 27. All feedback arithmetic
wraps at 32 bits. The supplied image exercises this encrypted branch.

The resulting 408,540-byte payload begins `207c0000e730263c00063ba84280d058`.
SHA-256: `ed68534df10908e947cc92a2a430dc6f0512b812d5a8439116f0f928c2573f36`.
A separately implemented Python reference and the native C module produce
identical bytes over the complete payload. This is cross-implementation
validation, not a trace of the original game executing.

Track metadata recovered from the original table:

| Track | Data offset | Segment-count byte |
| --- | --- | --- |
| Little Ramp | `0x111e4` | 44 |
| Stepping Stones | `0x11260` | 56 |
| Hump Back | `0x112f1` | 53 |
| Big Ramp | `0x11382` | 44 |
| Ski Jump | `0x11410` | 40 |
| Draw Bridge | `0x114a1` | 78 |
| High Jump | `0x11576` | 52 |
| Roller Coaster | `0x11604` | 78 |

The offset table is little endian even though the CPU and palette words are
big endian: the assembly swaps each word before subtracting `0xb100` and
adding the geometry database base `0x10882`. Track geometry and simulation
have not yet been translated.

## Public source investigation

The author's [Unleashed source repository](https://github.com/Vesuri/stuntcarracer)
was fetched for analysis and pinned to tag `1.1`, commit
`290ddb0c71ad47485a5ab678156ec87cf68b2121`, under ignored
`private/stuntcarracer-source`. Current main was not used as the translation
baseline because it adds a newer enhanced-graphics option. The
[official WHDLoad page](https://www.whdload.de/games/StuntCarRacerUnleashed.html)
also identifies release 1.1 and the encrypted/plaintext image support.

The source loader's selection ranges and decryption loop agree with the
bounded supplied-binary disassembly. A byte-for-byte rebuild match of the
complete public source and supplied executable has not been established.
The tag uses the 68k `basm` assembler and lacks a tracked LICENSE/COPYING file;
the fetched source is not described as permissively licensed.

A separate read-only source audit found 21,350 assembly lines and 2,152
column-zero colon labels, 1,506 of which retain anonymous `lbC...` names.
Those are textual counts, not a recovered function count. There are 897
active `equ gameData+$...` data aliases. Bounded searches found 71 active
lines mentioning `_custom` and 20 mentioning `_ciaa`/`_ciab`; register aliases
make the actual hardware dependence larger than those counts.

## Implemented native work and validation

The [portable C module](../ports/stuntcarracer/README.md) implements disk loading,
decryption, track headers, four-plane RLE image decoding, menu word-plane
conversion, original palette expansion and RGB export. It uses byte access
and fixed-width integers, keeping serialized offsets separate from pointers.
The code contains no original binary assets.

The menu image is raw word-interleaved planar data, not RLE. Its decoder copies
32,000 bytes according to `displayMenuScreen`. The cockpit/background image
uses `decompressRLEImage` and consumes 14,956 compressed bytes. Both result
images were opened and visually inspected. These are decoded static assets,
not screenshots of a running native game.

Validation completed:

- Linux x86-64 GCC 15.2, warnings treated as errors, AddressSanitizer and
  UndefinedBehaviorSanitizer: loader, inverse-encryption fixture, wrong-size
  and wrong-version rejection, track index/offset parsing, RLE literal/repeat/
  no-op/truncation/overrun cases, plane layout and palette RGB checks passed.
- Separate Windows x64 MinGW build: the same synthetic checks passed.
- Real supplied disk: complete native/reference byte comparison passed;
  eight track names and headers recovered; both image formats decoded.
- No native game simulation or target behavior has been tested.

The CMake AROS PPC64 toolchain file requires actual compiler and sysroot paths.
Target application guards require AROS/PPC64 compiler macros, target
`exec/types.h`, 8-byte native and APTR pointers, and 4-byte ULONG. It cannot
claim target success merely because the host is 64-bit.

The installed Windows Clang does not register a PowerPC backend; an attempted
freestanding PPC64 object build failed with "No available targets are compatible
with triple". No PPC64 object resulted. The existing AROS checkout still uses
32-bit PowerPC pointers and `elf32ppc`; see the earlier target evidence.
No AROS PPC64 SDK, ABI or running system has been supplied. The toolchain file
has therefore not been validated against a real target.

## Remaining work

| Area | Assembly reference | Native work still required |
| --- | --- | --- |
| OS startup | `StuntCarRacer.s:19`, `:71` | Replace supervisor/VBR setup, interrupt and DMA takeover |
| Graphics | `:176`, `:720`, `:790` | Translate gameplay renderer; present through target graphics APIs |
| Input | `:673` | Replace joystick/CIA reads |
| Audio | `:574`, `:600`, `:639`, `:10750` | Replace Paula DMA/interrupts and retain sample/pitch behavior |
| Timing | `:6526`, `:10692` | Replace VBlank/copper scheduling while retaining fixed-step integration |
| Physics | `:10812`, `:11053`, `:11542` | Translate stateful fixed-point math and 68k flag/narrow-write semantics |
| Save I/O | `StuntCarRacerSlave.s:275`, `:320` | Replace WHDLoad calls and validate save round trips |
| ABI | Target SDK needed | Compile/link and execute on the actual PPC64 AROS system |

`updateGamePhysics` calls 17 routines in the audited block. `TIMESTEP_FACTOR`
enters signed multiply/arithmetic-shift integration at lines 10979 and 11003;
floating-point substitution would require separate behavior validation.
The native module does not yet implement these systems, TNT modifications,
the Unleashed frame scheduler or the original game's complete menus.

This is substantive recovery and initial native code, not completion of the
requested playable AROS PPC64 port. The required next environment input is a
concrete AROS PPC64 SDK/ABI/runtime; the next game-code work is translation and
validation of simulation and rendering against the recovered 68k version.
