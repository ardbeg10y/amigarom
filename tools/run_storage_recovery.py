"""Run native WD/NCR fault tests and old-ROM no-op-flush negative controls."""
from concurrent.futures import ThreadPoolExecutor,as_completed
from pathlib import Path
import argparse
import json
import os
import subprocess
from run_classic_matrix import ROOT,CACHE

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output',type=Path,default=ROOT/'analysis/emulator/cancel-r18-flush')
parser.add_argument('--artifacts',type=Path,default=ROOT/'artifacts/cancel-r18')
parser.add_argument('--media',type=Path,default=CACHE/'storage-recovery-media-v2')
parser.add_argument('--emulator',type=Path,default=CACHE/'fs-uae-cancel-source/fs-uae')
parser.add_argument('--jobs',type=int,default=2,choices=range(1,5))
args=parser.parse_args()
if os.geteuid()!=0: parser.error('Run in WSL as root; emulators run as jsopanen')
out=args.output.resolve();out.mkdir(parents=True,exist_ok=False)
engine=args.emulator.resolve()
cases=[('wd','a3000','wd','scsi0',False),('wd-lun1','a3000','wd-lun1','scsi0',False),
       ('ncr','a4000t','ncr','scsi0_a4000t',False),('ncr-nommu','a4000t-nommu','ncr','scsi0_a4000t',False),
       ('negative-wd-r16','a3000','wd-control','scsi0',True),('negative-ncr-r16','a4000t','ncr-control','scsi0_a4000t',True)]
def run(case):
    name,profile,fixture,controller,negative=case
    artifacts=ROOT/'artifacts/ncr-r16' if negative else args.artifacts.resolve()
    image=args.media/fixture/'rdb/native-test.hdf'
    command=['bash',str(ROOT/'tools/run_emulator_wsl.sh'),profile,'--rom',str(artifacts/'aros-amiga-m68k-rom.bin'),
             '--ext',str(artifacts/'aros-amiga-m68k-ext.bin'),'--emulator',str(engine),'--hardfile',str(image),
             '--controller',controller,'--extra-hardfile',('scsi2_a4000t' if profile.startswith('a4000t') else 'scsi2')+'='+str(image),
             '--storage-test','--powercut','--serial-results','--seconds','180','--output',str(out/name)]
    if fixture=='wd-lun1': command+=['--extra-hardfile','scsi0@1='+str(image)]
    with (out/(name+'-launcher.log')).open('wb') as log:
        result=subprocess.run(command,stdout=log,stderr=subprocess.STDOUT)
    print(json.dumps(dict(name=name,launcher_returncode=result.returncode)),flush=True)
    return dict(name=name,profile=profile,fixture=fixture,negative=negative,command=command,launcher_returncode=result.returncode)
records=[]
with ThreadPoolExecutor(max_workers=args.jobs) as pool:
    for future in as_completed([pool.submit(run,case) for case in cases]):
        records.append(future.result())
        (out/'execution.json').write_text(json.dumps(records,indent=2))
