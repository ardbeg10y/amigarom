"""Kill at acknowledged save/recovery checkpoints, then boot the resulting HDF."""
from concurrent.futures import ThreadPoolExecutor,as_completed
from pathlib import Path
import argparse,hashlib,json,os,subprocess
from prepare_recovery_media import ROOT,CACHE
def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--output',type=Path,default=ROOT/'analysis/emulator/recovery-r22-copy-final')
    p.add_argument('--only',default='');p.add_argument('--jobs',type=int,default=3,choices=range(1,5))
    args=p.parse_args()
    if os.geteuid()!=0:p.error('Run in WSL as root')
    output=args.output.resolve();output.mkdir(parents=True,exist_ok=False)
    fixtures=json.loads((ROOT/'analysis/prefs-recovery-media.json').read_text())['fixtures']
    if args.only:fixtures=[f for f in fixtures if f['name'] in args.only.split(',')]
    def launch(f,phase,image):
        name=f['name']+'-'+phase;directory=output/name;wd=f['profile'].startswith('a3000');bank=ROOT/'artifacts/prefs-r21'
        command=['bash',str(ROOT/'tools/run_emulator_wsl.sh'),f['profile'],'--rom',str(bank/'aros-amiga-m68k-rom.bin'),'--ext',str(bank/'aros-amiga-m68k-ext.bin'),
            '--emulator',str(CACHE/'fs-uae-deadline-source/fs-uae'),'--hardfile',str(image),'--controller','scsi0' if wd else 'scsi0_a4000t',
            '--extra-hardfile',('scsi2' if wd else 'scsi2_a4000t')+'='+f['image'],'--serial-results','--seconds','50' if phase=='warm' else '20' if phase=='cut' else '12','--output',str(directory)]
        if f.get('unit')==10:command+=['--extra-hardfile','scsi0@1='+f['image']]
        if phase=='cut':command+=['--powercut','--powercut-marker','PREFS_CRASH_READY '+f['point']]
        with (output/(name+'-launcher.log')).open('wb') as log:cp=subprocess.run(command,stdout=log,stderr=subprocess.STDOUT)
        run=json.loads((directory/'run.json').read_text())
        record=dict(name=name,fixture=f['name'],phase=phase,command=command,launcher_returncode=cp.returncode,input_sha256=sha(image),output_sha256=sha(directory/'native-test.hdf'),
            guest_pass=run.get('guest_smoke_pass',False),cut=run['simulated_powercut'],checks=run.get('guest_checks_passed'),failed=run.get('guest_checks_failed'))
        print(json.dumps(record|{'command':'recorded'}),flush=True)
        return record
    def case(f):
        first=launch(f,'warm' if f['mode']=='persist' else 'edges' if f['mode']=='edges' else 'cut',Path(f['image']));records=[first]
        if first['cut'] or (f['mode']=='persist' and first['guest_pass']):
            records.append(launch(f,'cold' if f['mode']=='persist' else 'restore',output/first['name']/'native-test.hdf'))
        return records
    records=[]
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for future in as_completed([pool.submit(case,f) for f in fixtures]):
            records+=future.result();(output/'execution.json').write_text(json.dumps(records,indent=2))
if __name__=='__main__':main()
