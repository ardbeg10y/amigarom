"""Generate a linked-component license and provenance inventory for a Kickstart package."""

import argparse
import hashlib
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package', type=Path, default=ROOT / 'artifacts/universal-kickstart-r6')
    parser.add_argument('--banks', type=Path, default=Path('/home/jsopanen/.cache/amigarom/universal-kickstart-r6-banks'))
    args = parser.parse_args()

    pkg = args.package.resolve()
    banks = args.banks.resolve()
    build_manifest = json.loads((pkg / 'aros-build-manifest.json').read_text(encoding='utf-8'))
    map_path = banks / 'aros-amiga-m68k-reloc.elf.map'
    linked_objs = []
    if map_path.exists():
        text = map_path.read_text(errors='replace')
        seen = set()
        for m in re.finditer(r'([^\s()]+\.(?:ko|o|a))\b', text):
            name = Path(m.group(1)).name
            if name not in seen:
                seen.add(name)
                linked_objs.append(name)

    residents = []
    for bank in build_manifest.get('banks', []):
        for r in bank.get('residents', []):
            residents.append({
                'bank': bank['artifact'],
                'name': r['name'],
                'idstring': r.get('idstring', ''),
                'version': r.get('version'),
                'priority': r.get('priority'),
            })

    notices = {}
    for nf in ('AROS-LICENSE.txt', 'CDFS-NOTICE.txt', 'NCR-NOTICE.txt'):
        p = pkg / nf
        notices[nf] = {
            'present': p.exists(),
            'bytes': p.stat().st_size if p.exists() else 0,
            'sha256': hashlib.sha256(p.read_bytes()).hexdigest() if p.exists() else None,
        }

    cdvdfs_present = any('cdrom' in r['name'].lower() or 'cdvdfs' in r['name'].lower() for r in residents)
    inventory = {
        'source_revision': build_manifest.get('source_revision'),
        'patches_applied': build_manifest.get('patches', []),
        'cdvdfs_excluded': not cdvdfs_present,
        'notices': notices,
        'resident_count': len(residents),
        'residents': residents,
        'linked_objects_count': len(linked_objs),
        'linked_objects': linked_objs,
        'cdfs_sources': build_manifest.get('cdfs_sources', []),
        'ncr_sources': build_manifest.get('ncr_sources', []),
    }
    (pkg / 'LICENSE-INVENTORY.json').write_text(json.dumps(inventory, indent=2) + '\n', encoding='utf-8')
    print(f'Wrote {pkg / "LICENSE-INVENTORY.json"} ({len(residents)} residents, {len(linked_objs)} linked objects, cdvdfs_excluded={not cdvdfs_present})')


if __name__ == '__main__':
    main()
