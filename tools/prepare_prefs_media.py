"""Build the SCSIPrefs executable and fresh native persistence test disks."""
from pathlib import Path
import argparse,hashlib,json,subprocess
ROOT=Path(__file__).resolve().parent.parent
CACHE=Path('/home/jsopanen/.cache/amigarom')
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output',type=Path,default=CACHE/'scsi-prefs-media-v4')
out=parser.parse_args().output;out.mkdir(parents=True,exist_ok=False)
tools=CACHE/'aros-build/bin/linux-x86_64/tools'
for source,name in [('scsi_prefs.c','SCSIPrefs'),('guest_scsi_persistence.c','GuestPersistence')]:
    subprocess.run([str(tools/'crosstools/m68k-aros-gcc'),'-Os','-Wall','-Wno-pointer-sign','-Wno-volatile-register-var','-m68000','-msoft-float','-static',str(ROOT/'tools'/source),'-o',str(out/(name+'.elf'))],check=True)
    subprocess.run([str(tools/'elf2hunk'),str(out/(name+'.elf')),str(out/name)],check=True,stdout=subprocess.DEVNULL)
records=[]
for name,device,unit in [('wd','scsi_a3000.device',0),('wd-lun1','scsi_a3000.device',10),('ncr','scsi_a4000t.device',0)]:
    disk=out/name/'disk';(disk/'C').mkdir(parents=True);(disk/'S').mkdir()
    for binary in ('SCSIPrefs','GuestPersistence'):(disk/'C'/binary).write_bytes((out/binary).read_bytes())
    (disk/'S/Startup-Sequence').write_text(f'Stack 32768\nC:GuestPersistence {device} {unit}\n')
    subprocess.run(['python3',str(ROOT/'tools/prepare_native_disk.py'),'--disk-dir',str(disk),'--output',str(out/name/'rdb'),'--copytoafs',str(tools/'copytoafs'),'--install-bootblock',str(CACHE/'install-bootblock')],check=True,stdout=subprocess.DEVNULL)
    image=out/name/'rdb/native-test.hdf'
    records.append(dict(name=name,device=device,unit=unit,image=str(image),sha256=hashlib.sha256(image.read_bytes()).hexdigest()))
metadata=dict(source_sha256={s:hashlib.sha256((ROOT/'tools'/s).read_bytes()).hexdigest() for s in ('scsi_prefs.c','guest_scsi_persistence.c','native_scsi_deadlines.h')},
    binaries={s:dict(path=str(out/s),sha256=hashlib.sha256((out/s).read_bytes()).hexdigest()) for s in ('SCSIPrefs','GuestPersistence')},fixtures=records)
(ROOT/'analysis/scsi-prefs-media.json').write_text(json.dumps(metadata,indent=2))
