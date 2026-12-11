"""Read-only Amiga ROM inventory. Python stdlib + installed 7-Zip; never executes ROMs.

Outputs structural observations, not recovered source or a replacement ROM.
Resident layout follows AROS compiler/include/exec/resident.h (classic 68k ABI).
"""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict
import csv
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess

MAX_ROM = 2 * 1024 * 1024


def sha(data):
    return hashlib.sha256(data).hexdigest()


def checksum(data):
    if len(data) % 4:
        return None
    total = 0
    for (word,) in struct.iter_unpack('>I', data):
        total += word
        total = (total & 0xffffffff) + (total >> 32)
    return total


def cstring(data, off):
    if not 0 <= off < len(data):
        return None
    end = data.find(b'\0', off, min(off + 256, len(data)))
    if end < 0 or end == off:
        return None
    value = data[off:end]
    if any(c not in (9, 10, 13) and not 32 <= c <= 126 for c in value):
        return None
    return value.decode('ascii')


def function_vectors(data, pointer, bias):
    """Decode classic MakeLibrary tables. Names and prototypes remain unknown."""
    off = pointer - bias
    if not 0 <= off <= len(data) - 4:
        return {'status': 'unmapped', 'entries': []}
    relative = data[off:off + 2] == b'\xff\xff'
    cursor, width = off + (2 if relative else 0), 2 if relative else 4
    entries = []
    while cursor + width <= len(data) and len(entries) < 1024:
        value = struct.unpack_from('>h' if relative else '>i', data, cursor)[0]
        if value == -1:
            return {'status': 'terminated', 'encoding': 'relative16' if relative else 'absolute32',
                    'count': len(entries), 'entries': entries,
                    'table_sha256': sha(data[off:cursor + width])}
        target = ((pointer + value) if relative else value & 0xffffffff) if value else None
        entries.append({'index': len(entries) + 1, 'lvo': -6 * (len(entries) + 1),
                        'target': hex(target) if target is not None else None,
                        'target_in_payload_mapping': target is not None and bias <= target < bias + len(data)})
        cursor += width
    return {'status': 'unterminated-or-budget', 'entries': entries}


def residents(data):
    """Infer mappings from self pointers; validate all resident name/id pointers.

    Every record carries its own pointer-minus-file-offset bias. This is not
    necessarily a hardware bank base: combined/relocated images can have several.
    Combined images can hold multiple banks.
    EndSkip is a scan boundary, NOT proof of the owning module's complete extent.
    """
    result = []
    for m in re.finditer(b'\x4a\xfc', data):
        off = m.start()
        if off % 2 or off + 26 > len(data):
            continue
        _, match, end, flags, version, kind, priority, name, ident, init = struct.unpack_from('>HIIBBBbIII', data, off)
        base = match - off
        if base < 0 or base > 0xffffffff - len(data) or base % 0x1000:
            continue
        if not match + 26 <= end <= base + len(data):
            continue
        name_s, id_s = cstring(data, name - base), cstring(data, ident - base)
        if not name_s or not id_s or not 0 < kind < 32:
            continue
        if not base <= init < base + len(data):
            continue
        init_off = init - base
        auto = None
        if flags & 0x80 and init_off + 16 <= len(data):
            size, functions, datainit, routine = struct.unpack_from('>IIII', data, init_off)
            auto = {'base_size': size, 'function_table': hex(functions),
                    'data_table': hex(datainit), 'init_routine': hex(routine),
                    'vectors': function_vectors(data, functions, base)}
        result.append({'offset': off, 'address': hex(match), 'inferred_base': hex(base),
                       'end_skip': hex(end), 'flags': flags, 'version': version,
                       'node_type': kind, 'priority': priority, 'name': name_s,
                       'id_string': id_s.strip(), 'init_pointer': hex(init),
                       'autoinit': auto,
                       'descriptor_sha256': sha(data[off:off + 26])})
    return result


def analyze(data):
    rs = residents(data)
    total = checksum(data)
    boot = None
    if len(data) >= 8 and data[0:2] in (b'\x11\x11', b'\x11\x12', b'\x11\x13', b'\x11\x14') and data[2:4] == b'\x4e\xf9':
        boot = {'signature_word': hex(struct.unpack_from('>H', data)[0]),
                'absolute_jump': hex(struct.unpack_from('>I', data, 4)[0])}
    footer = None
    if len(data) >= 24:
        declared = struct.unpack_from('>I', data, len(data) - 20)[0]
        tail = list(struct.unpack_from('>8H', data, len(data) - 16))
        footer = {'declared_size': declared, 'size_matches': declared == len(data),
                  'standard_tail': tail == list(range(0x18, 0x20))}
    return {'sha256': sha(data), 'size': len(data), 'checksum_sum': None if total is None else hex(total),
            'checksum_valid': total == 0xffffffff, 'boot_header': boot, 'footer': footer,
            'mapping_votes': dict(Counter(x['inferred_base'] for x in rs)),
            'resident_count': len(rs), 'residents': rs,
            'recognition': 'resident-validated' if rs else ('header-only' if boot else 'unrecognized-or-split'),
            'architecture': 'm68k-format-inferred' if rs or boot else 'unknown'}


def swap16(data):
    out = bytearray(data)
    out[0::2], out[1::2] = data[1::2], data[0::2]
    return bytes(out)


def interleave(a, b, width):
    out = bytearray()
    for i in range(0, len(a), width):
        out.extend(a[i:i + width])
        out.extend(b[i:i + width])
    return bytes(out)


def eligible(name, size):
    return 4096 <= size <= MAX_ROM and size & (size - 1) == 0 and Path(name).suffix.lower() not in {'.so', '.dll', '.exe', '.png'}


def archive_members(exe, path):
    cp = subprocess.run([exe, 'l', '-slt', '-ba', '-sccUTF-8', str(path)], capture_output=True, timeout=30)
    if cp.returncode:
        raise RuntimeError(cp.stderr.decode('utf-8', 'replace')[:500])
    records = []
    for block in re.split(r'\r?\n\r?\n', cp.stdout.decode('utf-8', 'replace')):
        item = dict(line.split(' = ', 1) for line in block.splitlines() if ' = ' in line)
        if 'Path' in item and 'Size' in item:
            records.append({'name': item['Path'], 'size': int(item['Size']),
                            'directory': item.get('Folder') == '+', 'encrypted': item.get('Encrypted') == '+'})
    return records


def read_member(exe, path, member):
    # Exact literal member selection; bounded by validated inventory sizes and timeout.
    cp = subprocess.run([exe, 'e', '-so', '-spd', '-y', str(path), member['name']], capture_output=True, timeout=30)
    if cp.returncode or len(cp.stdout) != member['size']:
        raise RuntimeError('7-Zip extraction failed or size mismatch: ' + member['name'])
    return cp.stdout


def catalog(source, output, exe):
    files, images, errors = [], {}, []
    def add(data, origin, transform='identity'):
        digest = sha(data)
        if digest not in images:
            images[digest] = analyze(data)
            images[digest]['origins'] = []
        ref = {'source': origin, 'transform': transform}
        if ref not in images[digest]['origins']:
            images[digest]['origins'].append(ref)
        return images[digest]
    for path in sorted(source.rglob('*')):
        if not path.is_file():
            continue
        rel = str(path.relative_to(source))
        raw = path.read_bytes()
        row = {'path': rel, 'size': len(raw), 'sha256': sha(raw)}
        files.append(row)
        try:
            if path.suffix.lower() == '.7z':
                members = archive_members(exe, path)
                row['members'] = members
                payloads = []
                if sum(m['size'] for m in members) > 16 * MAX_ROM or len(members) > 100:
                    raise RuntimeError('Archive exceeds analysis budget')
                for member in members:
                    if member['directory'] or member['encrypted'] or not eligible(member['name'], member['size']):
                        continue
                    data = read_member(exe, path, member)
                    origin = rel + '::' + member['name']
                    entry = add(data, origin)
                    payloads.append((data, origin))
                    if not entry['resident_count']:
                        swapped = swap16(data)
                        if residents(swapped):
                            add(swapped, origin, 'swap16')
                if len(payloads) == 2 and len(payloads[0][0]) == len(payloads[1][0]) and 2 * len(payloads[0][0]) <= MAX_ROM:
                    candidates = []
                    for reverse in (False, True):
                        a, b = payloads[::-1] if reverse else payloads
                        for width in (1, 2):
                            data = interleave(a[0], b[0], width)
                            for swapped in (False, True):
                                candidate = swap16(data) if swapped else data
                                info = analyze(candidate)
                                score = (info['resident_count'], info['checksum_valid'], bool(info['boot_header']))
                                candidates.append((score, candidate,
                                                   f'interleave{width * 8}' + ('+swap16' if swapped else '') + f': {a[1]} + {b[1]}'))
                    best_score = max(r[0] for r in candidates)
                    for score, data, desc in candidates:
                        if score == best_score and (score[0] or score[2]):
                            add(data, rel, desc)
            elif eligible(path.name, len(raw)):
                entry = add(raw, rel)
                if not entry['resident_count'] and residents(swap16(raw)):
                    add(swap16(raw), rel, 'swap16')
            else:
                row['coverage'] = 'hashed-only; non-ROM file or unsupported container'
        except (OSError, ValueError, RuntimeError, subprocess.TimeoutExpired) as exc:
            errors.append({'source': rel, 'error': str(exc)})
    output.mkdir(parents=True, exist_ok=True)
    result = {'schema': 1, 'source_root': str(source), 'files': files,
              'images': list(images.values()), 'errors': errors,
              'limitations': ['Static structural evidence only; no ROM was executed.',
                              'Names and version strings are untrusted embedded metadata.',
                              'inferred_base is a pointer-minus-file-offset address bias, not necessarily a hardware bank base; combined and relocated images need separate interpretation.',
                              'No-resident payloads remain unknown, including accelerator firmware/chip halves.',
                              'EndSkip does not establish full module code boundaries or equivalence.',
                              'Only .7z containers are expanded; other files are hashed and eligible raw payloads scanned.',
                              'Archives are locally supplied; per-member output is size-checked after 7-Zip completes.']}
    (output / 'catalog.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
    with (output / 'residents.csv').open('w', newline='', encoding='utf-8') as stream:
        writer = csv.writer(stream)
        writer.writerow(['image_sha256', 'source', 'offset', 'address', 'name', 'version', 'priority', 'flags', 'init_pointer', 'id_string'])
        for image in images.values():
            for r in image['residents']:
                writer.writerow([image['sha256'], image['origins'][0]['source'], hex(r['offset']), r['address'], r['name'], r['version'], r['priority'], hex(r['flags']), r['init_pointer'], r['id_string']])
    recognized = [i for i in images.values() if i['resident_count']]
    names = sorted({r['name'] for i in recognized for r in i['residents']})
    with (output / 'module-matrix.csv').open('w', newline='', encoding='utf-8') as stream:
        writer = csv.writer(stream)
        writer.writerow(['image_sha256', 'source', *names])
        for i in recognized:
            modules = defaultdict(list)
            for r in i['residents']:
                modules[r['name']].append(r['id_string'])
            writer.writerow([i['sha256'], i['origins'][0]['source'], *[' | '.join(modules[n]) for n in names]])
    summary = {'files': len(files), 'archives': sum('members' in f for f in files),
               'unique_payloads_including_chip_halves': len(images), 'resident_validated_images': len(recognized),
               'unique_resident_names': len(names), 'errors': errors}
    with (output / 'vectors.csv').open('w', newline='', encoding='utf-8') as stream:
        writer = csv.writer(stream)
        writer.writerow(['image_sha256', 'module', 'status', 'lvo', 'target', 'target_in_payload_mapping'])
        for i in recognized:
            for r in i['residents']:
                if not r['autoinit']:
                    continue
                vectors = r['autoinit']['vectors']
                for v in vectors['entries']:
                    writer.writerow([i['sha256'], r['name'], vectors['status'], v['lvo'], v['target'], v['target_in_payload_mapping']])
    (output / 'summary.json').write_text(json.dumps(summary, indent=2), encoding='utf-8')
    return summary


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('--output', type=Path, default=Path('analysis'))
    parser.add_argument('--seven-zip', default=shutil.which('7z'))
    args = parser.parse_args()
    if not args.source.is_dir() or not args.seven_zip:
        parser.error('Source directory and installed 7-Zip are required')
    source, output = args.source.resolve(), args.output.resolve()
    if output == source or source in output.parents:
        parser.error('Output must be outside the source tree')
    print(json.dumps(catalog(source, output, args.seven_zip), indent=2))
