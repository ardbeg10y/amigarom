"""Prepare separate disposable RDB images with per-target native SCSI markers."""
from pathlib import Path
import subprocess
import shutil
import hashlib
import json

root=Path(__file__).resolve().parent.parent
cache=Path('/home/jsopanen/.cache/amigarom')
build=cache/'aros-build/bin/linux-x86_64/tools'
out=cache/'multi-scsi-media'
disk=out/'disk'
(disk/'C').mkdir(parents=True,exist_ok=True)
(disk/'S').mkdir(exist_ok=True)
subprocess.run([str(build/'crosstools/m68k-aros-gcc'),'-Os','-m68000','-msoft-float','-static',str(root/'tools/guest_scsi_multi.c'),'-o',str(out/'guest.elf')],check=True)
subprocess.run([str(build/'elf2hunk'),str(out/'guest.elf'),str(disk/'C/GuestSCSIMulti')],check=True)
(disk/'S/Startup-Sequence').write_text('Stack 32768\nC:GuestSCSIMulti\n')
base=out/'base'
subprocess.run(['python3',str(root/'tools/prepare_native_disk.py'),'--disk-dir',str(disk),'--output',str(base),'--copytoafs',str(build/'copytoafs'),'--install-bootblock',str(cache/'install-bootblock')],check=True)
records=[]
for target in (0,2,5,6):
    path=out/f'target-{target}.hdf'
    shutil.copyfile(base/'native-test.hdf',path)
    with path.open('r+b') as stream:
        stream.seek(8*512)
        stream.write(f'AMIGAROM_SCSI_{target}'.encode().ljust(512,b'\0'))
    records.append({'target':target,'image':str(path),'sha256':hashlib.sha256(path.read_bytes()).hexdigest()})
(root/'analysis/scsi-media.json').write_text(json.dumps(records,indent=2))
print(json.dumps(records,indent=2))
