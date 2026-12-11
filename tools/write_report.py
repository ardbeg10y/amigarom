"""Render the reproducible catalog findings as a human-readable report."""
from pathlib import Path
import json
from collections import Counter

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / 'analysis'
d = json.loads((OUT / 'catalog.json').read_text(encoding='utf-8'))
summary = json.loads((OUT / 'summary.json').read_text(encoding='utf-8'))
images = d['images']


def pick(filename):
    return next(i for i in images if any(o['transform'] == 'identity' and o['source'].split('::')[-1].split('\\')[-1] == filename for o in i['origins']))


selected = [
    ('A500/A600/A2000 3.1', '[ROM 014] KS ROM v3.1 r40.063 (A500-A600-A2000).rom'),
    ('A1200 3.1', '[ROM 015] KS ROM v3.1 r40.068 (A1200).rom'),
    ('A3000 3.1', '[ROM 061] KS ROM v3.1 r40.068 (A3000).rom'),
    ('A4000 3.1', '[ROM 013] KS ROM v3.1 r40.070 (A4000).rom'),
    ('A4000T 3.1', '[ROM 017] KS ROM v3.1 r40.070 (A4000T).rom'),
    ('CD32 3.1 main', '[ROM 018] KS ROM v3.1 r40.060 (CD32).rom'),
    ('CD32 3.1 extension', '[ROM 019] Extended ROM v3.1 r40.060 (CD32).rom'),
    ('CDTV 1.0 extension', '[ROM 020] Extended ROM v1.0 (CDTV).rom'),
    ('A500 1.3', 'kick34005.A500'),
    ('Generic 3.2.2', 'KS ROM v3.2.2 r47.111 (A500-A600-A2000-A1000-CDTV).rom'),
]
baseline = [(label, pick(name)) for label, name in selected]
common = set.intersection(*[{r['name'] for r in i['residents']} for _, i in baseline[:6]])
union = set.union(*[{r['name'] for r in i['residents']} for _, i in baseline[:6]])
tables = [r['autoinit']['vectors'] for i in images for r in i['residents'] if r['autoinit']]
reconstructed = [i for i in images if any(o['transform'].startswith('interleave') for o in i['origins'])]
exact_reconstructions = [i for i in reconstructed if any(o['transform'] == 'identity' for o in i['origins'])]
report = [
    '# Amiga ROM analysis for an open-source universal ROM',
    '',
    'Analysis date: 2026-11-16. Scope: classic 68k A500–A4000 families, CD32, CDTV; A1000 bootstrap constraints are included. Inputs: `G:\\My Drive\\AROSPPC`.',
    '',
    '**Initial analysis result:** a shared 68k ROM implementation with machine-specific boot/storage/CD support is a practical design direction. The supplied images provide compatibility observations. Subsequent source-build and emulator results are recorded in [BUILD-AND-EMULATION.md](BUILD-AND-EMULATION.md).',
    '',
    '## Evidence and coverage',
    '',
    f'- Hashed {summary["files"]} source files; inventoried {summary["archives"]} 7-Zip archives, with {len(d["errors"])} extraction/analysis errors.',
    f'- Cataloged {len(images)} unique candidate payloads, including individual chip halves; {summary["resident_validated_images"]} have structurally validated Resident descriptors and {summary["unique_resident_names"]} different resident names.',
    f'- Reassembled {len(reconstructed)} distinct payloads from paired chips; {len(exact_reconstructions)} also match a whole-image input by SHA-256. This validates reconstruction against another representation, not independent dump provenance. Several pairs require 16-bit lane interleaving followed by per-word byte swapping.',
    f'- Decoded {len(tables)} AutoInit function tables with {sum(len(t["entries"]) for t in tables)} vector slots across the 66 images. Statuses: {dict(Counter(t["status"] for t in tables))}. These are table-derived addresses/LVO positions, not function names, prototypes, or proof of function behavior.',
    '- Resident descriptors require the match word, a consistent self-pointer mapping, bounded EndSkip, valid name/id strings and a mapped initialization pointer. `4AFC` alone is insufficient.',
    '- A1000 bootstrap images have a recognizable header but no validated residents in this scan; accelerator firmware and remaining chip halves are retained as unknown payloads.',
    '- `StuntTrackRacer.lha`, archive metadata, `capsimg.so`, preferences and NVRAM were hashed; their contents were not part of the ROM compatibility analysis.',
    '',
    '## REA and fallback provenance',
    '',
    'REA 6.7.0 connected successfully and identified installed Ghidra 12.1.4. Its actual `open_binary` request for raw `m68k` at `0xF80000` failed: **Windows Ghidra P0 accepts native PE and explicitly selected raw 6502 targets only.** This is a provider restriction, not a ROM format failure. Hopper is unavailable on Windows; IDA/Kuna were not configured. No configuration was changed.',
    '',
    'The separate connected Ghidra driver rejected project creation outside its configured file root. The installed Ghidra headless executable was then used directly in this workspace. Its results are local Ghidra static observations, not REA native Evidence. The REA bundle export has zero evidence records; no REA decompilation is claimed. Diagnostics are in `rea/`.',
    '',
    'Seven startup probes succeeded: A4000, A4000T, A1200, generic 3.1, generic 3.2.2, A500 1.3 and A1000 bootstrap. Each decodes reachable instructions only within 192 bytes of the header jump target. The decoder is `68000:BE:32:default` (Ghidra’s 68040-capable variant), not proof of 68000 instruction compatibility. Input copies, databases and disassembly remain in ignored `private/` storage.',
    '',
    '## Representative images',
    '',
    'Machine/version labels below come from input names. Identity is the SHA-256 recorded in the catalog. A validated checksum is an arithmetic result, not authenticity or compatibility certification.',
    '',
    '| Input label | KiB | Resident count | Pointer/file offset bias | Full-image checksum | SHA-256 prefix |',
    '|---|---:|---:|---|---|---|',
]
for label, i in baseline:
    report.append(f'| {label} | {i["size"] // 1024} | {i["resident_count"]} | {", ".join(i["mapping_votes"])} | {"pass" if i["checksum_valid"] else "does not match main-ROM rule"} | `{i["sha256"][:16]}` |')
report += [
    '',
    '`inferred_base` in JSON is the Resident self-pointer minus its file offset. In a single ordinary bank it agrees with the link base; in combined or internally relocated images it is only an address bias. For example, the combined CD32 image must be interpreted as separate banks; mapping the entire file at one inferred bias would be wrong. The extra bias in Kickstart 1.3’s DOS resident also requires relocation-specific interpretation.',
    '',
    'Some CDTV and FMV images do not satisfy the main Kickstart full-image checksum rule. This scan does not classify those dumps as corrupt. Bootstrap images also use a different structural profile.',
    '',
    '## Compatibility findings',
    '',
    f'The six selected 3.1 main-ROM families share {len(common)} resident names out of a union of {len(union)}. Shared names describe an interface surface; identical embedded versions do not establish identical implementation bytes.',
    '',
    'Common resident names: ' + ', '.join(f'`{n}`' for n in sorted(common)) + '.',
    '',
    'The A500/A600/A2000 and A1200 samples contain `card.resource` and `carddisk.device`; the selected A3000/A4000 samples do not. The selected A4000T 3.1 sample omits `workbench.library`, which appears in the other five main samples. These are packaging observations, not complete hardware capability declarations.',
    '',
    'Storage modules require implementation-level follow-up: the generic sample embeds `scsidisk 40.5`, A1200/A3000 embed `scsidisk 40.12`, and A4000/A4000T embed `scsidisk 40.20`. The name `scsi.device` does not identify one controller backend. Equal IDs in the last pair are not sufficient to merge the code.',
    '',
    'CD32’s extension residents infer a bank at `0xE00000`, separate from its main bank at `0xF80000`. Its 13 residents include `cd.device`, `cdfs.library`, `nonvolatile.library`, `lowlevel.library` and UI/player support. CDTV extension residents infer `0xF00000`; they include `cdtv.device`, filesystem/player support and an A590/A2091 handler. FMV is a further optional cartridge image with its own resident mapping at `0x200000`. These need separate build and test profiles.',
    '',
    'The A4000 startup probe shows an end-around-carry checksum loop, an extension-header check at `0xF00000`, accesses to CIA/custom-chip registers and `MOVEC` accesses to CACR. The generic 3.1 probe diverges into a different early hardware-probe path. The A1000 bootstrap jumps to `0xF8008A` and follows a different reset sequence. These bounded observations support retaining per-machine initialization; they do not establish complete boot behavior.',
    '',
    'Input hygiene matters: archive `[ROM 295]`, labeled for the generic A500/A600/A2000/A1000/CDTV family, contains a member named `(A3000)`. Preserve both labels and use the content hash before selecting a reference. Multiple A4000 files also have different hashes despite similar names/version labels.',
    '',
    '## Proposed open-source implementation',
    '',
    'Use the existing AROS m68k implementation as the source base. Pin upstream commit `656d2825b63dce8e3acca5e139197864169dc209`, observed from upstream HEAD during this analysis. Its current boot rules emit separate 512 KiB main and extension banks at `0xF80000` and `0xE00000`. A stock 512 KiB drop-in build is a separate size/feature target; this analysis has not established that the full component set fits.',
    '',
    'Keep a 68000-safe reset path, then detect CPU and select appropriate cache/MMU behavior. Preserve the classic register ABI, structure layouts, library vector offsets, Resident/AutoInit semantics, initialization dependencies and DOS/Exec behavior. CPU-sensitive code and storage/CD/controller support should be selected through measured platform capabilities. Do not identify a machine solely from a ROM filename or assume every register probe is safe on every model.',
    '',
    'Start with an emulator two-bank AROS build. Then add tested machine profiles for ROM size/address decoding, storage controllers, chipset initialization and boot medium. A1000 bootstrap/Kickstart loading and CDTV extension coexistence require explicit delivery paths. A single source tree can produce several packaging layouts; one byte-identical image for every stock socket has not been demonstrated.',
    '',
    'The original tools in this workspace are separately licensed in `LICENSE`. This does not grant rights to the reference ROMs. Use their observations as requirements and test references; do not import their code, disassembly or binary modules into the open-source implementation. Preserve AROS and dependency file-level licenses. No clean-room separation between analysts and implementers has been established here.',
    '',
    '## Build and verification status at the initial analysis stage',
    '',
    'At this initial structural-analysis stage, the build recipe had not yet been compiled or run in an emulator. The table below is historical; see [the subsequent build and emulator report](BUILD-AND-EMULATION.md) for current results.',
    '',
    '| Required check | Current evidence |',
    '|---|---|',
    '| Source inventory and identities | Complete for 130 observed files |',
    '| Resident and AutoInit structural catalog | Complete within documented parser rules |',
    '| CPU/reset and controller behavior | Partial: seven bounded static probes |',
    '| Full library ABI behavior and non-AutoInit exports | Unresolved |',
    '| AROS compilation and output-bank validation | Not run |',
    '| Cold/warm boot per target model | Not run |',
    '| Floppy/ATA/SCSI/CD boot and DOS workloads | Not run |',
    '| CD32 NVRAM, CDTV/A570 and optional FMV | Not run |',
    '| 68000/020/030/040/060 and OCS/ECS/AGA regression matrix | Not run |',
    '',
    'The first acceptance milestone is an AROS two-bank image that reaches a usable shell in an emulator with recorded machine configuration, source revision, output hashes and boot log. Expand to each model only after cold boot, warm reset, basic Exec/DOS workloads, interrupt/timer/input/display operation and the relevant boot devices pass. Preserve filesystem/device register semantics and error paths as explicit compatibility tests; vector counts alone are insufficient.',
    '',
    '## Files and reproduction',
    '',
    '- `catalog.json`: complete identities, origins, transforms, Resident/AutoInit details and limits.',
    '- `residents.csv`, `module-matrix.csv`, `vectors.csv`: reviewable structural tables.',
    '- `summary.json`: scan counts and errors.',
    '- `validation.json`: original-file hash verification, catalog invariants, six passing synthetic tests and seven saved startup-probe records.',
    '- `rea/`: provider diagnostics and empty REA evidence export, kept explicit.',
    '- `../tools/rom_catalog.py`: rerun with Python and installed 7-Zip.',
    '- `../tools/test_rom_catalog.py`: synthetic format fixtures; no original ROM bytes.',
    '',
    '```powershell',
    'python .\\tools\\rom_catalog.py "G:\\My Drive\\AROSPPC" --output .\\analysis',
    'python .\\tools\\write_report.py',
    'python -m unittest discover -s tools -v',
    'python .\\tools\\verify_analysis.py',
    '```',
    '',
    '## Primary references',
    '',
    '- [AROS repository and license](https://github.com/aros-development-team/AROS/tree/656d2825b63dce8e3acca5e139197864169dc209).',
    '- [Resident layout](https://github.com/aros-development-team/AROS/blob/656d2825b63dce8e3acca5e139197864169dc209/compiler/include/exec/resident.h).',
    '- [MakeLibrary vector formats](https://github.com/aros-development-team/AROS/blob/656d2825b63dce8e3acca5e139197864169dc209/rom/exec/makelibrary.c).',
    '- [InitResident semantics](https://github.com/aros-development-team/AROS/blob/656d2825b63dce8e3acca5e139197864169dc209/rom/exec/initresident.c).',
    '- [ROM checksum/footer rules](https://github.com/aros-development-team/AROS/blob/656d2825b63dce8e3acca5e139197864169dc209/arch/m68k-amiga/boot/romcheck.c).',
    '- [m68k boot bank/build definitions](https://github.com/aros-development-team/AROS/blob/656d2825b63dce8e3acca5e139197864169dc209/arch/m68k-amiga/boot/mmakefile.src).',
    '- [Official port status](https://www.aros.org/introduction/ports.html) and [compiling documentation](https://developers.aros.org/cs/documentation/compiling.html).',
    '',
]
(OUT / 'REPORT.md').write_text('\n'.join(report), encoding='utf-8')
print(f'Wrote {OUT / "REPORT.md"}')
