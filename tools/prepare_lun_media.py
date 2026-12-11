"""Make separate, differently sized native RDB disks for real multi-LUN tests."""
from pathlib import Path
import argparse
import subprocess
import hashlib
import json

root=Path(__file__).resolve().parent.parent
cache=Path('/home/jsopanen/.cache/amigarom')
tools=cache/'aros-build/bin/linux-x86_64/tools'
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output',type=Path,default=cache/'lun-media')
out=parser.parse_args().output.resolve()
out.mkdir(parents=True,exist_ok=False)
disk=out/'disk'
(disk/'C').mkdir(parents=True)
(disk/'S').mkdir()
subprocess.run([str(tools/'crosstools/m68k-aros-gcc'),'-Os','-m68000','-msoft-float','-static',str(root/'tools/guest_scsi_luns.c'),'-o',str(out/'guest.elf')],check=True)
subprocess.run([str(tools/'elf2hunk'),str(out/'guest.elf'),str(disk/'C/GuestSCSILuns')],check=True)
(disk/'S/Startup-Sequence').write_text('Stack 32768\nC:GuestSCSILuns\n')
records=[]
for target,lun,cylinders in [(0,0,256),(0,1,384),(2,3,512),(6,7,640)]:
    directory=out/f'target-{target}-lun-{lun}'
    subprocess.run(['python3',str(root/'tools/prepare_native_disk.py'),'--disk-dir',str(disk),'--output',str(directory),
        '--copytoafs',str(tools/'copytoafs'),'--install-bootblock',str(cache/'install-bootblock'),'--cylinders',str(cylinders)],check=True,stdout=subprocess.DEVNULL)
    image=directory/'native-test.hdf'
    with image.open('r+b') as stream:
        stream.seek(8*512)
        stream.write(f'AMIGAROM_LUN_{target}{lun}'.encode().ljust(512,b'\0'))
    records.append({'target':target,'lun':lun,'unit':target+10*lun,'controller':f'scsi{target}' if not lun else f'scsi{target}@{lun}',
        'sectors':cylinders*128,'image':str(image),'sha256':hashlib.sha256(image.read_bytes()).hexdigest()})
(root/'analysis/lun-media.json').write_text(json.dumps(records,indent=2))
print(json.dumps(records,indent=2))
