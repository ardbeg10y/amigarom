"""Compile PAL/NTSC timing fixtures; no reference ROM bytes are used."""
from pathlib import Path
import subprocess,json,hashlib,argparse
ROOT=Path(__file__).resolve().parent.parent
CACHE=Path('/home/jsopanen/.cache/amigarom')
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output',type=Path,default=CACHE/'ntsc-timing-media-v2')
out=parser.parse_args().output;out.mkdir(parents=True,exist_ok=False)
tools=CACHE/'aros-build/bin/linux-x86_64/tools';source=ROOT/'tools/guest_ntsc_deadlines.c'
subprocess.run([str(tools/'crosstools/m68k-aros-gcc'),'-Os','-m68000','-msoft-float','-static',str(source),'-o',str(out/'guest.elf')],check=True)
records=[]
for name,device,unit,hz in [('wd','scsi_a3000.device',0,60),('ncr','scsi_a4000t.device',0,60),('wd-pal','scsi_a3000.device',0,50),('ncr-pal','scsi_a4000t.device',0,50),('wd-lun1','scsi_a3000.device',10,60)]:
    disk=out/name/'disk';(disk/'C').mkdir(parents=True);(disk/'S').mkdir()
    hunk=disk/'C/GuestTiming';subprocess.run([str(tools/'elf2hunk'),str(out/'guest.elf'),str(hunk)],check=True,stdout=subprocess.DEVNULL)
    (disk/'S/Startup-Sequence').write_text(f'Stack 32768\nC:GuestTiming {device} {unit} {hz}\n')
    subprocess.run(['python3',str(ROOT/'tools/prepare_native_disk.py'),'--disk-dir',str(disk),'--output',str(out/name/'rdb'),'--copytoafs',str(tools/'copytoafs'),'--install-bootblock',str(CACHE/'install-bootblock')],check=True,stdout=subprocess.DEVNULL)
    image=out/name/'rdb/native-test.hdf';records.append(dict(name=name,device=device,unit=unit,hz=hz,image=str(image),sha256=hashlib.sha256(image.read_bytes()).hexdigest(),hunk_sha256=hashlib.sha256(hunk.read_bytes()).hexdigest()))
(ROOT/'analysis/ntsc-timing-media.json').write_text(json.dumps(dict(source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),fixtures=records),indent=2))
