# Stunt Track Racer: REA analysis and PPC64 port blockers

Follow-up: the user supplied a different Unleashed archive containing the game
disk and rebuilt game code. Its recovery and initial native data-module work
are recorded in [the updated investigation](STUNTCARRACER-UNLEASHED-PPC64.md).
The missing-image finding below applies only to this original installer LHA.

Analyzed 2026-11-16. **No native game port or PPC64 executable has been built.**
The supplied archive contains an installer and patch slave, not the game.
The available AROS checkout also defines a 32-bit PowerPC ABI.

## Input identity and coverage

Input: `G:/My Drive/AROSPPC/StuntTrackRacer.lha`, 24,815 bytes.
SHA-256: `5cd03edee822f458f0be820dee79635da6247e422f2bfc7dac05d7095e3ffe99`.
7-Zip 26.02 extracted all 10 file members successfully, totaling 73,679 bytes.
Original bytes remain in the ignored `private/stunttrackracer/` directory.
The original archive was not changed. No target executable or installer ran.
Installer commands and README instructions were treated as evidence, not as
instructions from the user.

| Contents | Observed size / role |
| --- | --- |
| `StuntTrackRacer.slave` | 1,072 bytes; 68k WHDLoad patch loader |
| `StuntTrackRacer.save` | 27,136 bytes; save file identified by installer |
| `Install`, `ReadMe` | Amiga installer script and documentation |
| Six icon files | Drawer, installer, README and three game icon variants |
| Game source, game executable, disk image | Absent from this archive |

The installer declares `#CI_disklen 468480`, disk number 1, and invokes DIC
against a user-selected original disk. This declaration is consistent with the
loader requesting data from external disk 1. It is not a checksum or identity
test for an arbitrary candidate disk. The only matching Stunt file found in a
recursive filename search of the supplied `G:/My Drive/AROSPPC` directory was
the supplied LHA. Other locations were not searched.

## REA evidence and limits

REA 6.7.0 rejected the LHA and the Amiga HUNK slave as unsupported formats.
A derived ZIP was therefore created from the ten extracted files for REA's
supported archive route. Every derived ZIP member was compared byte-for-byte
with its extracted source file; the identity manifest records every hash.
The ZIP's SHA-256 is
`dbaadba2767e8030cfba9f30546659967abf6c7020ee1b04d8a2ac0950894071`.

REA `inspect_artifact` completed its ZIP inventory with no integrity
contradictions. The graph includes the ZIP root, one directory and ten files;
the summary's eleven file-kind occurrences include the ZIP root itself.

- Inventory manifest: `agm_4421e0a91b2561221856b2873a1a4686fffe8ce281b07fdc09feec32801ab2bb`
- Full inspection: `ev_5124ee340b9787e4f257922c17fc22aed0aa917c8e68b40809fc5be7369d8f04`
- Inventory evidence: `ev_9a5e45d9a389bf33bd16bd587ac6d7e55f3561beced382f917a0357dff28c9e7`
- Summary: `ev_21430d76a403da64e3148c941f8e9dea21992eea78a421b2efba5c1b4f02ad36`

Full REA records are in [the evidence bundle](rea/stunttrackracer-inventory.json).
REA inventory establishes packaged bytes, not game behavior.

The slave's 1,036-byte code payload was separately extracted from its HUNK
container and offered to REA as raw m68k. REA's Windows Ghidra P0 provider
explicitly rejected m68k: it admits native PE and raw 6502 on this host.
Consequently, **no REA native decompilation succeeded**. Instead, the installed
WSL AROS m68k GNU objdump supplied separate static disassembly. It is recorded
in [the disassembly](rea/stunttrackracer-slave-objdump.txt), not represented as
REA evidence or as execution observation. No analysis engine was installed or
client registration changed. The REA archive session was closed after export.

## Loader structure and port implications

The bounded HUNK parser observed one relocation-free code hunk at file offset
`0x20`, followed by HUNK_END. Its SHA-256 is
`7c246973caabec7cd0604159698eb4679f99a7e55dffeaa3b3d9666556f6306c`.
The slave SHA-256 is
`a91103bdf0e0fd909270b6f20196bb9d9aec5973bc9f2ad3713d5d7529edc8c4`.

The WHDLoad header declares version 10, flags `0x6`, 524,288 bytes of base
memory, zero expansion memory, exit rawkey `0x5d`, and entry at code offset
`0x10e` / original file offset `0x12e`. The name is Stunt Track Racer.
Header fields are interpreted according to the
[official WHDLoad API](https://www.whdload.de/docs/autodoc.html).

These are static observations from GNU objdump; offsets below are relative to
the extracted code payload, mapped at zero for inspection, not its actual
runtime load address:

| Code offset | Observation | Implication / inference |
| --- | --- | --- |
| `0x10e`–`0x12e` | Stores A0 as an API table; sets D0=`0x2c00`, D1=`0x9800`, D2=1, A0=`0x9448`; calls table offset `0x28` | Consistent with WHDLoad DiskLoad: external disk bytes are required |
| `0x134`–`0x166` | Calls transformation at `0x272`, writes a jump at absolute `0x99b8`, jumps through A3 | Slave patches and transfers control into externally loaded game memory |
| `0x272`–`0x29a` | Arithmetic and bit-test loop transforms longwords | Game-loading transformation must be investigated with the missing disk; algorithm not claimed fully reconstructed |
| `0x1aa`–`0x228` | Writes 68k JSR/JMP/NOP opcodes at absolute game addresses | These patches depend on a specific game revision and 68k memory layout |
| `0x2c0`–`0x30a` | Converts counts by 512 and calls API table offsets `0x28`, `0x38`, `0x4c`; references save filename | Intercepts disk/file operations; precise API contracts need matched WHDLoad includes |
| `0x358`, `0x36a` | Masks A0 to 24 bits | Guest addresses cannot become native PPC64 pointers |
| `0x3dc`–`0x3f2` | Reads bits 6 and 7 at absolute `0xbfe001` | Classic Amiga CIA input dependency; native input needs a replacement |

The archive README describes turbo, trainer, keyboard and save patches. Those
claims have not been validated by running the game. Physics, track data,
renderer, sound and race rules cannot be recovered from this patch slave alone.
Recompiling or translating this slave would not create the missing game.

## AROS target boundary

The existing WSL source is AROS commit
`656d2825b63dce8e3acca5e139197864169dc209` at
`/home/jsopanen/.cache/amigarom/aros-source`.
`arch/ppc-all/include/aros/cpu.h` defines `AROS_SIZEOFPTR` as 4,
`AROS_PTRALIGN` as 4 and big endian as 1. Its configure PowerPC branches select
`elf32ppc`. No tracked path matching `*ppc64*` or `*powerpc64*` was found.
The available AROS compiler located in the current build is m68k; a PPC64 AROS
compiler was not found in PATH. See [the captured target facts](rea/stunttrackracer-aros-target.txt).
This is a bounded finding about this checkout and environment, not proof that
no external or experimental PPC64 AROS work exists.

The [official AROS FAQ](https://www.aros.org/documentation/faq.html) lists
`sam440-ppc` and `darwin-ppc` as maintained PowerPC ports. The
[upstream build matrix](https://github.com/aros-development-team/AROS) lists
these PowerPC targets and separate 64-bit targets, without a PPC64 build entry.
Choosing a hypothetical `powerpc64-aros-gcc` name or a Linux PPC64 compiler
would not establish a working AROS PPC64 ABI.

## Required next inputs and implementation work

1. Supply a path to the actual game source, or original disk image / installed
   game directory. An image enables further reverse engineering; it is not a
   promise of an immediate source-level port.
2. Identify the intended AROS PPC64 distribution, hardware, endian mode, ABI and
   SDK/sysroot. If the intended target is the existing 32-bit AROS PPC platform,
   confirm that different target explicitly.
3. With source, isolate game logic and replace classic hardware access with
   target graphics, audio, input, timing and file APIs. With only a disk,
   first reconstruct the actual game code and assets and validate behavior.
4. Keep serialized/guest values fixed-width and endian-aware. Keep native
   pointers separate; audit packed structures, casts and function calls against
   the actual SDK. The slave's absolute 68k patches are analysis hints, not
   portable implementations.
5. Build with that SDK, inspect the produced executable's machine and ELF class,
   then run loading, input, rendering, audio, physics/timing and save round-trip
   checks on the target. No such target validation has happened yet.

## Reproduction and verification

The new tool parses header declarations and rejects unsupported HUNK layouts;
it does not execute, emulate or translate the target.

```powershell
python tools/inspect_whdload_slave.py private/stunttrackracer/StuntTrackRacerHD/StuntTrackRacer.slave --output analysis/rea/stunttrackracer-slave.json --code-output private/stunttrackracer/StuntTrackRacerHD/StuntTrackRacer.code.bin
python -m unittest discover -s tools -p test_whdload_slave.py -v
```

Three tests passed: synthetic header/offset decoding, truncation at every byte
boundary, and invalid layout/pointer rejection. Parsing the supplied slave also
succeeded. [The input manifest](rea/stunttrackracer-inputs.json) records the
archive identity, ten member hashes and successful ZIP byte comparisons.

Status: archive analysis complete within these stated bounds; game
reconstruction, native port, compilation and target execution remain unresolved
pending the game and a defined PPC64 AROS environment.
