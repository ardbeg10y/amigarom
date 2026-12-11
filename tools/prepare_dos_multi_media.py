"""Create 4 uniquely named RDB disks for simultaneous AmigaDOS volume testing."""
from pathlib import Path
import argparse
import hashlib
import json
import shutil
import subprocess

ROOT = Path(__file__).resolve().parent.parent
CACHE = Path('/home/jsopanen/.cache/amigarom')

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=CACHE / 'dos-multi-media')
    args = parser.parse_args()
    out = args.output.resolve()
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    tools = CACHE / 'aros-build/bin/linux-x86_64/tools'
    src = ROOT / 'tools/guest_dos_multi.c'
    elf = out / 'guest_dos_multi.elf'
    hunk = out / 'GuestDosMulti'
    subprocess.run([str(tools / 'crosstools/m68k-aros-gcc'), '-Os', '-m68000', '-msoft-float', '-static', str(src), '-o', str(elf)], check=True)
    subprocess.run([str(tools / 'elf2hunk'), str(elf), str(hunk)], check=True)

    records = []
    for idx, cylinders in enumerate((256, 384, 512, 640)):
        d = out / f'disk-{idx}-src'
        (d / 'C').mkdir(parents=True)
        (d / 'S').mkdir()
        (d / 'marker.txt').write_text(f'AMIGAROM_DVOL_{idx}\n')
        if idx == 0:
            shutil.copyfile(hunk, d / 'C/GuestDosMulti')
            (d / 'S/Startup-Sequence').write_text('Stack 32768\nC:GuestDosMulti\n')
        vol_dir = out / f'vol-{idx}'
        cmd = [
            'python3', str(ROOT / 'tools/prepare_native_disk.py'),
            '--disk-dir', str(d),
            '--output', str(vol_dir),
            '--copytoafs', str(tools / 'copytoafs'),
            '--install-bootblock', str(CACHE / 'install-bootblock'),
            '--cylinders', str(cylinders),
            '--volume-name', f'VOL{idx}',
            '--dos-name', f'DH{idx}',
        ]
        if idx != 0:
            cmd.append('--no-bootable')
        subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
        img = vol_dir / 'native-test.hdf'
        records.append({'index': idx, 'volume': f'VOL{idx}', 'dos': f'DH{idx}', 'image': str(img), 'sha256': hashlib.sha256(img.read_bytes()).hexdigest()})
    (out / 'manifest.json').write_text(json.dumps({'disks': records}, indent=2) + '\n')
    print(json.dumps({'disks': len(records), 'out': str(out)}))

if __name__ == '__main__':
    main()
