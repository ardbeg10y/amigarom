"""Build first-save crash and flush-error media; never overwrite r22 evidence."""
from pathlib import Path
import argparse,hashlib,json,subprocess
from prepare_recovery_media import ROOT,CACHE,SAVE_POINTS,snapshot
SAVE_FLUSH=('save-temp','save-backup','save-main','save-cleanup')
RECOVER_FLUSH=('recover-source','recover-quarantine','recover-restored','recover-main','recover-cleanup')
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--output',type=Path,default=CACHE/'prefs-failure-media-v5');args=p.parse_args()
    out=args.output;out.mkdir(parents=True,exist_ok=False);sdk=CACHE/'aros-build/bin/linux-x86_64/tools';binaries={}
    for source,name,flags in [('scsi_prefs.c','SCSIPrefs',[]),('scsi_prefs.c','SCSIPrefsTest',['-DSCSIPREFS_TEST']),('guest_prefs_failures.c','GuestPrefsFailures',[]),('guest_scsi_persistence_r22.c','GuestPersistence',[])]:
        subprocess.run([str(sdk/'crosstools/m68k-aros-gcc'),'-Os','-Wall','-Wno-pointer-sign','-Wno-volatile-register-var','-m68000','-msoft-float','-static',*flags,str(ROOT/'tools'/source),'-o',str(out/(name+'.elf'))],check=True)
        subprocess.run([str(sdk/'elf2hunk'),str(out/(name+'.elf')),str(out/name)],check=True,stdout=subprocess.DEVNULL)
        binaries[name]=dict(path=str(out/name),sha256=sha(out/name),defines=flags)
    records=[]
    for machine,device,profile in [('wd','scsi_a3000.device','a3000-ntsc'),('ncr','scsi_a4000t.device','a4000t-ntsc')]:
        cases=[('first',point,'none' if point in ('before-temp','partial-temp') else 'either' if point=='temp-closed' else 'new') for point in SAVE_POINTS]
        cases += [(mode,point,kind) for mode,points in [('save',SAVE_FLUSH),('recover',RECOVER_FLUSH)] for point in points for kind in ('before','after','drive')]
        for mode,point,kind in cases:
            name=f'{machine}-{mode}-{point}-{kind}';disk=out/name/'disk';(disk/'C').mkdir(parents=True);(disk/'S').mkdir()
            for binary in binaries:(disk/'C'/binary).write_bytes((out/binary).read_bytes())
            (disk/'S/Startup-Sequence').write_text(f'Stack 32768\nC:GuestPrefsFailures {device} {mode} {point} {kind}\n')
            if mode=='save':(disk/'S/SCSI.prefs').write_text(snapshot(device))
            if mode=='recover':
                (disk/'S/SCSI.prefs.bak').write_text(snapshot(device));(disk/'S/SCSI.prefs.tmp').write_text(snapshot(device,True))
                if point=='recover-quarantine':(disk/'S/SCSI.prefs').write_text('damaged main')
                if point=='recover-main':(disk/'S/SCSI.prefs').write_text(snapshot(device))
            subprocess.run(['python3',str(ROOT/'tools/prepare_native_disk.py'),'--disk-dir',str(disk),'--output',str(out/name/'rdb'),'--copytoafs',str(sdk/'copytoafs'),'--install-bootblock',str(CACHE/'install-bootblock')],check=True,stdout=subprocess.DEVNULL)
            image=out/name/'rdb/native-test.hdf'
            records.append(dict(name=name,device=device,profile=profile,mode=mode,point=point,kind=kind,image=str(image),sha256=sha(image)))
    for name,profile,device,unit in [('wd-persist','a3000-ntsc','scsi_a3000.device',0),('wd-lun1-persist','a3000-ntsc','scsi_a3000.device',10),('ncr-persist','a4000t-ntsc','scsi_a4000t.device',0),('ncr-nommu-persist','a4000t-nommu-ntsc','scsi_a4000t.device',0)]:
        disk=out/name/'disk';(disk/'C').mkdir(parents=True);(disk/'S').mkdir()
        for binary in ('SCSIPrefs','GuestPersistence'):(disk/'C'/binary).write_bytes((out/binary).read_bytes())
        (disk/'S/Startup-Sequence').write_text(f'Stack 32768\nC:GuestPersistence {device} {unit}\n')
        subprocess.run(['python3',str(ROOT/'tools/prepare_native_disk.py'),'--disk-dir',str(disk),'--output',str(out/name/'rdb'),'--copytoafs',str(sdk/'copytoafs'),'--install-bootblock',str(CACHE/'install-bootblock')],check=True,stdout=subprocess.DEVNULL)
        image=out/name/'rdb/native-test.hdf';records.append(dict(name=name,device=device,profile=profile,unit=unit,mode='persist',point='reboot',kind='normal',image=str(image),sha256=sha(image)))
    (ROOT/'analysis/prefs-failure-media.json').write_text(json.dumps(dict(date='2026-11-21',source_sha256={name:sha(ROOT/'tools'/name) for name in ('scsi_prefs.c','guest_prefs_failures.c','guest_scsi_persistence_r22.c','native_scsi_deadlines.h')},binaries=binaries,fixtures=records),indent=2))
if __name__=='__main__':main()
