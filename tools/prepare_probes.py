"""Copy selected reference ROMs to ignored local analysis storage, verifying identity."""
import json
from pathlib import Path
import shutil
from rom_catalog import archive_members, read_member, sha

root = Path(__file__).resolve().parent.parent
catalog = json.loads((root / 'analysis/catalog.json').read_text(encoding='utf-8'))
source = Path(catalog['source_root'])
dest = root / 'private/roms'
dest.mkdir(parents=True, exist_ok=True)
selectors = {
    'a4000t-40.70': '[ROM 017] KS ROM v3.1 r40.070 (A4000T).rom',
    'a1200-40.68': '[ROM 015] KS ROM v3.1 r40.068 (A1200).rom',
    'generic-40.63': '[ROM 014] KS ROM v3.1 r40.063 (A500-A600-A2000).rom',
    'generic-47.111': 'KS ROM v3.2.2 r47.111 (A500-A600-A2000-A1000-CDTV).rom',
    'a500-34.5': 'kick34005.A500',
    'a1000-bootstrap': '[ROM 024] Bootstrap ROM (A1000).rom',
}
manifest = []
for label, suffix in selectors.items():
    matches = [(i, o) for i in catalog['images'] for o in i['origins']
               if o['transform'] == 'identity' and (o['source'].split('::')[-1].split('\\')[-1] == suffix)]
    if not matches:
        raise RuntimeError('Missing selected image: ' + suffix)
    image, origin = matches[0]
    parts = origin['source'].split('::')
    if len(parts) == 1:
        data = (source / parts[0]).read_bytes()
    else:
        archive = source / parts[0]
        member = next(m for m in archive_members(shutil.which('7z'), archive) if m['name'] == parts[1])
        data = read_member(shutil.which('7z'), archive, member)
    if sha(data) != image['sha256']:
        raise RuntimeError('Selected source changed: ' + suffix)
    target = dest / (label + '.rom')
    target.write_bytes(data)
    base = '0xf80000' if image['size'] != 262144 else '0xfc0000'
    manifest.append({'label': label, 'path': str(target), 'base': base,
                     'sha256': image['sha256'], 'source': origin['source']})
(root / 'private/probe-manifest.json').write_text(json.dumps(manifest, indent=2), encoding='utf-8')
print(json.dumps(manifest, indent=2))
