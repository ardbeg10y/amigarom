"""Test PAL/NTSC timing and settings across guest reset plus a fresh emulator."""
from concurrent.futures import ThreadPoolExecutor,as_completed
from pathlib import Path
import argparse,json,os,subprocess
from run_classic_matrix import ROOT,CACHE

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,default=ROOT/'analysis/emulator/prefs-r21-new-final')
    parser.add_argument('--artifacts',type=Path,default=ROOT/'artifacts/prefs-r21')
    parser.add_argument('--timing-media',type=Path,default=CACHE/'ntsc-timing-media-v2')
    parser.add_argument('--prefs-media',type=Path,default=CACHE/'scsi-prefs-media-v4')
    parser.add_argument('--jobs',type=int,default=2,choices=range(1,5))
    args=parser.parse_args()
    if os.geteuid()!=0:parser.error('Run in WSL as root')
    output=args.output.resolve();output.mkdir(parents=True,exist_ok=False)
    engine=CACHE/'fs-uae-deadline-source/fs-uae'
    definitions=[('timing-wd','a3000-ntsc','wd',True),('timing-wd-lun1','a3000-ntsc','wd-lun1',True),
        ('timing-ncr','a4000t-ntsc','ncr',True),('timing-ncr-nommu','a4000t-nommu-ntsc','ncr',True),
        ('timing-wd-pal','a3000','wd-pal',True),('timing-ncr-pal','a4000t','ncr-pal',True),
        ('persist-wd','a3000-ntsc','wd',False),('persist-wd-lun1','a3000-ntsc','wd-lun1',False),
        ('persist-ncr','a4000t-ntsc','ncr',False),('persist-ncr-nommu','a4000t-nommu-ntsc','ncr',False)]
    def launch(name,profile,fixture,timing,phase,input_image):
        directory=output/name
        controller='scsi0' if profile.startswith('a3000') else 'scsi0_a4000t'
        artifacts=args.artifacts.resolve()
        command=['bash',str(ROOT/'tools/run_emulator_wsl.sh'),profile,
            '--rom',str(artifacts/'aros-amiga-m68k-rom.bin'),'--ext',str(artifacts/'aros-amiga-m68k-ext.bin'),
            '--emulator',str(engine),'--hardfile',str(input_image),'--controller',controller,
            '--serial-results','--seconds','20' if timing or phase=='cold' else '50','--output',str(directory)]
        fixture_image=(args.timing_media if timing else args.prefs_media)/fixture/'rdb/native-test.hdf'
        if timing:command+=['--stress-test']
        else:command+=['--extra-hardfile',('scsi2' if profile.startswith('a3000') else 'scsi2_a4000t')+'='+str(fixture_image)]
        if fixture=='wd-lun1':command+=['--extra-hardfile','scsi0@1='+str(fixture_image)]
        with (output/(name+'-launcher.log')).open('wb') as log:
            completed=subprocess.run(command,stdout=log,stderr=subprocess.STDOUT)
        data=json.loads((directory/'run.json').read_text())
        print(json.dumps(dict(name=name,checks=data.get('guest_checks_passed'),failed=data.get('guest_checks_failed'))),flush=True)
        return dict(name=name,profile=profile,fixture=fixture,timing=timing,phase=phase,command=command,
            launcher_returncode=completed.returncode,guest_pass=data.get('guest_smoke_pass'))
    def run(case):
        name,profile,fixture,timing=case
        image=(args.timing_media if timing else args.prefs_media)/fixture/'rdb/native-test.hdf'
        first=launch(name,profile,fixture,timing,'timing' if timing else 'guest-reset',image)
        records=[first]
        if not timing and first['guest_pass']:
            records.append(launch(name+'-cold',profile,fixture,False,'cold',output/name/'native-test.hdf'))
        return records
    records=[]
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for future in as_completed([pool.submit(run,c) for c in definitions]):
            records+=future.result();(output/'execution.json').write_text(json.dumps(records,indent=2))

if __name__=='__main__':main()
