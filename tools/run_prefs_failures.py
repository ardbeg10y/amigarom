"""Run isolated first-save cuts, flush failures and fresh-process verification."""
from concurrent.futures import ThreadPoolExecutor,as_completed
from pathlib import Path
import argparse,json,os,subprocess
from prepare_prefs_failure_media import ROOT,CACHE,sha
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--output',type=Path,default=ROOT/'analysis/emulator/prefs-r23-accepted-final');p.add_argument('--only',default='');p.add_argument('--jobs',type=int,default=4,choices=range(1,9));args=p.parse_args()
    if os.geteuid()!=0:p.error('Run in WSL as root')
    output=args.output.resolve();output.mkdir(parents=True,exist_ok=False)
    fixtures=json.loads((ROOT/'analysis/prefs-failure-media.json').read_text())['fixtures']
    if args.only:fixtures=[f for f in fixtures if f['name'] in args.only.split(',')]
    def launch(f,phase,image):
        name=f['name']+'-'+phase;directory=output/name;wd=f['profile'].startswith('a3000');bank=ROOT/'artifacts/recovery-r22'
        cmd=['bash',str(ROOT/'tools/run_emulator_wsl.sh'),f['profile'],'--rom',str(bank/'aros-amiga-m68k-rom.bin'),'--ext',str(bank/'aros-amiga-m68k-ext.bin'),'--emulator',str(CACHE/'fs-uae-deadline-source/fs-uae'),
            '--hardfile',str(image),'--controller','scsi0' if wd else 'scsi0_a4000t','--extra-hardfile',('scsi2' if wd else 'scsi2_a4000t')+'='+f['image'],'--serial-results','--seconds','50' if phase=='warm' else '18','--output',str(directory)]
        if f.get('unit')==10:cmd+=['--extra-hardfile','scsi0@1='+f['image']]
        if f['kind']=='drive':cmd+=['--storage-test']
        if phase=='cut':cmd+=['--powercut','--powercut-marker','PREFS_CRASH_READY '+f['point']]
        with (output/(name+'-launcher.log')).open('wb') as log:cp=subprocess.run(cmd,stdout=log,stderr=subprocess.STDOUT)
        if cp.returncode or not (directory/'run.json').exists():raise RuntimeError(f'{name}: incomplete emulator run; inspect {name}-launcher.log')
        # Evidence images are mostly unused sectors. Compress after the emulator
        # closes them; NTFS compression preserves bytes and all recorded hashes.
        compact=Path('/mnt/c/Windows/System32/compact.exe')
        if compact.exists() and str(directory).startswith('/mnt/c/'):
            files=list(directory.glob('*.hdf'))+[directory/'partition.ofs']
            names=['C:\\'+str(p)[7:].replace('/','\\') for p in files if p.exists()]
            subprocess.run([str(compact),'/C','/F','/I','/Q',*names],check=True,stdout=subprocess.DEVNULL)
        run=json.loads((directory/'run.json').read_text());r=dict(name=name,fixture=f['name'],phase=phase,command=cmd,launcher_returncode=cp.returncode,input_sha256=sha(image),output_sha256=sha(directory/'native-test.hdf'),guest_pass=run.get('guest_smoke_pass'),cut=run['simulated_powercut'],checks=run['guest_checks_passed'],failed=run['guest_checks_failed'])
        print(json.dumps(r|{'command':'recorded'}),flush=True);return r
    def case(f):
        first=launch(f,'warm' if f['mode']=='persist' else 'cut' if f['mode']=='first' else 'failure',Path(f['image']));records=[first]
        if f['mode']=='first' and first['cut']:records.append(launch(f,'restore',output/first['name']/'native-test.hdf'))
        if f['mode']!='first' and first['guest_pass']:records.append(launch(f,'cold',output/first['name']/'native-test.hdf'))
        if f['mode']=='first' and len(records)>1 and records[-1]['guest_pass']:records.append(launch(f,'cold',output/records[-1]['name']/'native-test.hdf'))
        return records
    records=[]
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for future in as_completed([pool.submit(case,f) for f in fixtures]):
            records+=future.result();(output/'execution.json').write_text(json.dumps(records,indent=2))
if __name__=='__main__':main()
