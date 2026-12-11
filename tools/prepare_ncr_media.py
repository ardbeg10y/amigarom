"""Create independently sized RDB disks for the native A4000T NCR workload."""
from pathlib import Path
import argparse
import hashlib
import json
import subprocess
ROOT=Path(__file__).resolve().parent.parent
CACHE=Path('/home/jsopanen/.cache/amigarom')
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output',type=Path,default=CACHE/'ncr-media')
out=parser.parse_args().output.resolve()
out.mkdir(parents=True,exist_ok=False)
tools=CACHE/'aros-build/bin/linux-x86_64/tools'
disk=out/'disk'
(disk/'C').mkdir(parents=True)
(disk/'S').mkdir()
source=ROOT/'tools/guest_ncr_multi.c'
subprocess.run([str(tools/'crosstools/m68k-aros-gcc'),'-Os','-m68000','-msoft-float','-static',str(source),'-o',str(out/'guest.elf')],check=True)
subprocess.run([str(tools/'elf2hunk'),str(out/'guest.elf'),str(disk/'C/GuestNCR')],check=True)
(disk/'S/Startup-Sequence').write_text('Stack 32768\nC:GuestNCR\n')
records=[]
for target,cylinders in ((0,256),(2,384),(5,512),(6,640)):
    directory=out/f'target-{target}'
    subprocess.run(['python3',str(ROOT/'tools/prepare_native_disk.py'),'--disk-dir',str(disk),'--output',str(directory),'--copytoafs',str(tools/'copytoafs'),'--install-bootblock',str(CACHE/'install-bootblock'),'--cylinders',str(cylinders)],check=True,stdout=subprocess.DEVNULL)
    image=directory/'native-test.hdf'
    with image.open('r+b') as stream:
        stream.seek(8*512)
        stream.write(f'AMIGAROM_NCR_{target}'.encode().ljust(512,b'\0'))
    records.append(dict(target=target,sectors=cylinders*128,image=str(image),sha256=hashlib.sha256(image.read_bytes()).hexdigest()))
metadata={'guest_source_sha256':hashlib.sha256(source.read_bytes()).hexdigest(),
          'guest_hunk_sha256':hashlib.sha256((disk/'C/GuestNCR').read_bytes()).hexdigest(),'disks':records}
(ROOT/'analysis/ncr-media.json').write_text(json.dumps(metadata,indent=2))
print(json.dumps(metadata,indent=2))
