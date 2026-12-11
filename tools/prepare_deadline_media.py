"""Compile original guest tests and create fresh reserved-sector IRQ fixtures."""
from pathlib import Path
import argparse
import subprocess
import hashlib
import json
ROOT=Path(__file__).resolve().parent.parent
CACHE=Path('/home/jsopanen/.cache/amigarom')
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output',type=Path,default=CACHE/'deadline-stress-media-v2')
out=parser.parse_args().output.resolve()
out.mkdir(parents=True,exist_ok=False)
tools=CACHE/'aros-build/bin/linux-x86_64/tools'
source=ROOT/'tools/guest_deadline_stress.c'
subprocess.run([str(tools/'crosstools/m68k-aros-gcc'),'-Os','-m68000','-msoft-float','-static',str(source),'-o',str(out/'guest.elf')],check=True)
records=[]
for name,device,unit,control in [('wd','scsi_a3000.device',0,False),('wd-lun1','scsi_a3000.device',10,False),('ncr','scsi_a4000t.device',0,False),('wd-control','scsi_a3000.device',0,True),('ncr-control','scsi_a4000t.device',0,True)]:
    disk=out/name/'disk'
    (disk/'C').mkdir(parents=True);(disk/'S').mkdir()
    hunk=disk/'C/GuestDeadline'
    subprocess.run([str(tools/'elf2hunk'),str(out/'guest.elf'),str(hunk)],check=True,stdout=subprocess.DEVNULL)
    (disk/'S/Startup-Sequence').write_text(f'Stack 32768\nC:GuestDeadline {device} {unit}'+(' control' if control else '')+'\n')
    directory=out/name/'rdb'
    subprocess.run(['python3',str(ROOT/'tools/prepare_native_disk.py'),'--disk-dir',str(disk),'--output',str(directory),'--copytoafs',str(tools/'copytoafs'),'--install-bootblock',str(CACHE/'install-bootblock')],check=True,stdout=subprocess.DEVNULL)
    image=directory/'native-test.hdf'
    records.append(dict(name=name,device=device,unit=unit,control=control,image=str(image),sha256=hashlib.sha256(image.read_bytes()).hexdigest(),hunk_sha256=hashlib.sha256(hunk.read_bytes()).hexdigest()))
metadata=dict(source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),fixtures=records)
(ROOT/'analysis/deadline-stress-media.json').write_text(json.dumps(metadata,indent=2))
print(json.dumps(metadata,indent=2))
