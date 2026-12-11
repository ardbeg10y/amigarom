"""Run interrupt/watchdog/cancellation race cases and old synchronous-ROM controls in WSL."""
from concurrent.futures import ThreadPoolExecutor,as_completed
from pathlib import Path
import argparse
import json
import os
import subprocess
from run_classic_matrix import ROOT,CACHE

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,default=ROOT/'analysis/emulator/irq-r19-tests')
    parser.add_argument('--artifacts',type=Path,default=ROOT/'artifacts/irq-r19')
    parser.add_argument('--media',type=Path,default=CACHE/'irq-storage-media-v1')
    parser.add_argument('--emulator',type=Path,default=CACHE/'fs-uae-irq-source/fs-uae')
    parser.add_argument('--jobs',type=int,default=2,choices=range(1,5))
    parser.add_argument('--case',action='append',choices=('wd','wd-lun1','ncr','ncr-nommu','negative-wd-r18','negative-ncr-r18'))
    args=parser.parse_args()
    if os.geteuid()!=0: parser.error('Run in WSL as root; emulators run as jsopanen')
    out=args.output.resolve();out.mkdir(parents=True,exist_ok=False)
    cases=[('wd','a3000','wd','scsi0',False),('wd-lun1','a3000','wd-lun1','scsi0',False),
           ('ncr','a4000t','ncr','scsi0_a4000t',False),('ncr-nommu','a4000t-nommu','ncr','scsi0_a4000t',False),
           ('negative-wd-r18','a3000','wd-control','scsi0',True),('negative-ncr-r18','a4000t','ncr-control','scsi0_a4000t',True)]
    if args.case:cases=[c for c in cases if c[0] in args.case]
    def run(case):
        name,profile,fixture,controller,negative=case
        artifacts=ROOT/'artifacts/cancel-r18' if negative else args.artifacts.resolve()
        image=args.media/fixture/'rdb/native-test.hdf'
        command=['bash',str(ROOT/'tools/run_emulator_wsl.sh'),profile,'--rom',str(artifacts/'aros-amiga-m68k-rom.bin'),
                 '--ext',str(artifacts/'aros-amiga-m68k-ext.bin'),'--emulator',str(args.emulator),'--hardfile',str(image),
                 '--controller',controller,'--extra-hardfile',('scsi2_a4000t' if profile.startswith('a4000t') else 'scsi2')+'='+str(image),
                 '--irq-test','--serial-results','--seconds','30','--output',str(out/name)]
        if fixture=='wd-lun1': command+=['--extra-hardfile','scsi0@1='+str(image)]
        with (out/(name+'-launcher.log')).open('wb') as log:
            result=subprocess.run(command,stdout=log,stderr=subprocess.STDOUT)
        data=json.loads((out/name/'run.json').read_text())
        print(json.dumps(dict(name=name,launcher_returncode=result.returncode,checks_passed=data.get('guest_checks_passed'),checks_failed=data.get('guest_checks_failed'))),flush=True)
        return dict(name=name,profile=profile,fixture=fixture,negative=negative,command=command,launcher_returncode=result.returncode)
    records=[]
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for future in as_completed([pool.submit(run,case) for case in cases]):
            records.append(future.result());(out/'execution.json').write_text(json.dumps(records,indent=2))

if __name__=='__main__': main()
