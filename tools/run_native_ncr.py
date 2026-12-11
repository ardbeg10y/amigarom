"""Repeat native NCR boot and four-target regressions on selected ROM banks."""
from concurrent.futures import ThreadPoolExecutor,as_completed
from pathlib import Path
import argparse
import json
import os
import subprocess
from run_classic_matrix import ROOT,CACHE

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,default=ROOT/'analysis/emulator')
    parser.add_argument('--prefix',default='cancel-ncr')
    parser.add_argument('--artifacts',type=Path,default=ROOT/'artifacts/cancel-r18')
    parser.add_argument('--emulator',type=Path,default=CACHE/'fs-uae-cancel-source/fs-uae')
    parser.add_argument('--case',action='append',choices=('boot','boot-nommu','id6','multi','multi-nommu'))
    parser.add_argument('--jobs',type=int,default=2,choices=range(1,5))
    args=parser.parse_args()
    if os.geteuid()!=0: parser.error('Run through WSL as root')
    output=args.output.resolve();output.mkdir(parents=True,exist_ok=True)
    definitions=[('boot','a4000t',False,0),('boot-nommu','a4000t-nommu',False,0),('id6','a4000t',False,6),
                 ('multi','a4000t',True,0),('multi-nommu','a4000t-nommu',True,0)]
    if args.case: definitions=[c for c in definitions if c[0] in args.case]
    def run(case):
        suffix,profile,multi,target=case
        out=output/(args.prefix+'-'+suffix)
        if out.exists(): raise FileExistsError(out)
        image=CACHE/('ncr-media/target-0/native-test.hdf' if multi else 'native-media-rdb16/native-test.hdf')
        artifacts=args.artifacts.resolve()
        command=['bash',str(ROOT/'tools/run_emulator_wsl.sh'),profile,'--rom',str(artifacts/'aros-amiga-m68k-rom.bin'),
                 '--ext',str(artifacts/'aros-amiga-m68k-ext.bin'),'--emulator',str(args.emulator),'--hardfile',str(image),
                 '--controller',f'scsi{target}_a4000t','--seconds','50','--output',str(out)]
        if multi:
            command+=['--serial-results']
            for peer in (2,5,6): command+=['--extra-hardfile',f'scsi{peer}_a4000t='+str(CACHE/f'ncr-media/target-{peer}/native-test.hdf')]
        with (output/(out.name+'-launcher.log')).open('wb') as log:
            result=subprocess.run(command,stdout=log,stderr=subprocess.STDOUT)
        record=dict(name=out.name,command=command,launcher_returncode=result.returncode)
        print(json.dumps(record),flush=True);return record
    records=[]
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for future in as_completed([pool.submit(run,c) for c in definitions]):
            records.append(future.result());(output/(args.prefix+'-execution.json')).write_text(json.dumps(records,indent=2))

if __name__=='__main__': main()
