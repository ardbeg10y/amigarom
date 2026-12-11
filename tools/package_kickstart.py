"""Package verified AROS banks into UAE combined Kickstart images."""

import argparse
import hashlib
import json
from pathlib import Path
import shutil

from rom_catalog import analyze

ROOT = Path(__file__).resolve().parents[1]
BANK_SIZE = 512 * 1024
GENERAL_ROM = 'aros-universal-kickstart.rom'
CDTV_ROM = 'aros-cdtv-kickstart.rom'


def make_image(source, manifest_name, stem, extension_base):
    manifest = json.loads((source / manifest_name).read_text(encoding='utf-8'))
    banks = {record['artifact']: record for record in manifest['banks']}
    image = bytearray()
    records = []
    # UAE expects the extension first and the reset bank second.
    for section, base in (('ext', extension_base), ('rom', 0xf80000)):
        name = f'{stem}-{section}.bin'
        data = (source / name).read_bytes()
        info = analyze(data)
        if (len(data) != BANK_SIZE or not info['checksum_valid']
                or info['sha256'] != banks[name]['sha256']
                or set(info['mapping_votes']) != {hex(base)}):
            raise ValueError(f'{source / name} does not match the expected AROS bank at {base:#x}')
        records.append(dict(source=name, offset=len(image), load_address=hex(base),
                            bytes=len(data), sha256=info['sha256']))
        image.extend(data)
    return image, dict(bytes=len(image), sha256=hashlib.sha256(image).hexdigest(),
                       banks=records, source_revision=manifest['source_revision'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, default=ROOT / 'artifacts/prefs-r24')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    general = make_image(args.source, 'rom-build-manifest.json', 'aros-amiga-m68k', 0xe00000)
    cdtv = make_image(args.source / 'cdtv', 'build-manifest.json', 'aros-cdtv', 0xf00000)
    if general[1]['source_revision'] != cdtv[1]['source_revision']:
        parser.error('The two ROM variants must come from the same AROS revision')
    args.output.mkdir(parents=True)
    manifest = dict(format='UAE combined ROM, extension then main', images={})
    for name, (image, record) in ((GENERAL_ROM, general), (CDTV_ROM, cdtv)):
        (args.output / name).write_bytes(image)
        manifest['images'][name] = record
    for name in ('AROS-LICENSE.txt', 'CDFS-NOTICE.txt', 'NCR-NOTICE.txt',
                 'SCSIPrefs', 'SCSIPrefs-README.md', 'SCSIPrefs-manifest.json',
                 'a3000.prefs.example', 'a4000t.prefs.example'):
        shutil.copyfile(args.source / name, args.output / name)
    shutil.copytree(args.source / 'sources', args.output / 'sources')
    shutil.copyfile(args.source / 'rom-build-manifest.json', args.output / 'aros-build-manifest.json')
    shutil.copyfile(args.source / 'cdtv/build-manifest.json', args.output / 'cdtv-build-manifest.json')
    build = json.loads((args.source / 'rom-build-manifest.json').read_text(encoding='utf-8'))
    libraries = build.get('companion_disk_libraries', {})
    for name, record in libraries.items():
        path = Path(name)
        if len(path.parts) != 2 or path.parts[0] != 'Libs' or path.suffix != '.library':
            raise ValueError(f'Invalid companion library path {name!r}')
        data = (args.source / path).read_bytes()
        if len(data) != record['bytes'] or hashlib.sha256(data).hexdigest() != record['sha256']:
            raise ValueError(f'{args.source / path} does not match its build manifest')
        (args.output / path.parent).mkdir(exist_ok=True)
        (args.output / path).write_bytes(data)
    if libraries:
        manifest['companion_disk_libraries'] = libraries
    (args.output / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
