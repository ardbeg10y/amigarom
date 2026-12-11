"""Compile release/instrumented SCSIPrefs and isolated crash fixtures (WSL)."""
from pathlib import Path
import argparse,hashlib,json,subprocess
ROOT=Path(__file__).resolve().parent.parent
CACHE=Path('/home/jsopanen/.cache/amigarom')
SAVE_POINTS=('before-temp','partial-temp','temp-closed','temp-flushed','backup-copied','backup-flushed','main-removed','main-copied','main-flushed','backup-removed','done')
RECOVERY_POINTS=('recover-quarantine','recover-copied','recover-restored','recover-temp-removed','recover-backup-removed')
def snapshot(device,new=False,unit=0):
    text=f'AMIGAROM-SCSI 2\n{device} {unit} '+('4000 900 1100' if new else '3000 800 1000')+f'\n{device} 2 6000 1100 1300\n'
    value=2166136261
    for b in text.encode():value=((value^b)*16777619)&0xffffffff
    return text+f'END 2 {value:08x}\n'
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,default=CACHE/'prefs-recovery-media-v5')
    args=parser.parse_args();out=args.output;out.mkdir(parents=True,exist_ok=False)
    sdk=CACHE/'aros-build/bin/linux-x86_64/tools'
    binaries={}
    for source,name,flags in [('scsi_prefs.c','SCSIPrefs',[]),('scsi_prefs.c','SCSIPrefsTest',['-DSCSIPREFS_TEST']),('guest_prefs_recovery.c','GuestPrefsRecovery',[]),('guest_scsi_persistence_r22.c','GuestPersistence',[])]:
        subprocess.run([str(sdk/'crosstools/m68k-aros-gcc'),'-Os','-Wall','-Wno-pointer-sign','-Wno-volatile-register-var','-m68000','-msoft-float','-static',*flags,str(ROOT/'tools'/source),'-o',str(out/(name+'.elf'))],check=True)
        subprocess.run([str(sdk/'elf2hunk'),str(out/(name+'.elf')),str(out/name)],check=True,stdout=subprocess.DEVNULL)
        binaries[name]=dict(path=str(out/name),sha256=hashlib.sha256((out/name).read_bytes()).hexdigest(),defines=flags)
    records=[]
    for machine,device,profile in [('wd','scsi_a3000.device','a3000-ntsc'),('ncr','scsi_a4000t.device','a4000t-ntsc')]:
        cases=[('save',point,'new' if point in ('main-flushed','backup-removed','done') else 'either' if point=='main-copied' else 'old') for point in SAVE_POINTS]
        cases += [('recover',point,'old') for point in RECOVERY_POINTS]+[('edges','edges','old')]
        for mode,point,expected in cases:
            name=f'{machine}-{mode}-{point}';disk=out/name/'disk';(disk/'C').mkdir(parents=True);(disk/'S').mkdir()
            for binary in binaries:(disk/'C'/binary).write_bytes((out/binary).read_bytes())
            (disk/'S/Startup-Sequence').write_text(f'Stack 32768\nC:GuestPrefsRecovery {device} {mode} {point} {expected}\n')
            prefs=disk/'S/SCSI.prefs'
            if mode=='save':prefs.write_text(snapshot(device))
            elif mode=='recover':
                (disk/'S/SCSI.prefs.bak').write_text(snapshot(device));(disk/'S/SCSI.prefs.tmp').write_text(snapshot(device,True))
                if point=='recover-quarantine':prefs.write_text('damaged main')
                elif point in ('recover-temp-removed','recover-backup-removed'):prefs.write_text(snapshot(device))
                if point in ('recover-copied','recover-restored'):(disk/'S/SCSI.prefs.tmp').unlink()
            subprocess.run(['python3',str(ROOT/'tools/prepare_native_disk.py'),'--disk-dir',str(disk),'--output',str(out/name/'rdb'),'--copytoafs',str(sdk/'copytoafs'),'--install-bootblock',str(CACHE/'install-bootblock')],check=True,stdout=subprocess.DEVNULL)
            image=out/name/'rdb/native-test.hdf'
            records.append(dict(name=name,device=device,profile=profile,mode=mode,point=point,expected=expected,image=str(image),sha256=hashlib.sha256(image.read_bytes()).hexdigest()))
    for name,profile,device,unit in [('wd-persist','a3000-ntsc','scsi_a3000.device',0),('wd-lun1-persist','a3000-ntsc','scsi_a3000.device',10),('ncr-persist','a4000t-ntsc','scsi_a4000t.device',0),('ncr-nommu-persist','a4000t-nommu-ntsc','scsi_a4000t.device',0)]:
        disk=out/name/'disk';(disk/'C').mkdir(parents=True);(disk/'S').mkdir()
        for binary in ('SCSIPrefs','GuestPersistence'):(disk/'C'/binary).write_bytes((out/binary).read_bytes())
        (disk/'S/Startup-Sequence').write_text(f'Stack 32768\nC:GuestPersistence {device} {unit}\n')
        subprocess.run(['python3',str(ROOT/'tools/prepare_native_disk.py'),'--disk-dir',str(disk),'--output',str(out/name/'rdb'),'--copytoafs',str(sdk/'copytoafs'),'--install-bootblock',str(CACHE/'install-bootblock')],check=True,stdout=subprocess.DEVNULL)
        image=out/name/'rdb/native-test.hdf'
        records.append(dict(name=name,device=device,profile=profile,unit=unit,mode='persist',point='reboot',expected='old',image=str(image),sha256=hashlib.sha256(image.read_bytes()).hexdigest()))
    metadata=dict(source_sha256={s:hashlib.sha256((ROOT/'tools'/s).read_bytes()).hexdigest() for s in ('scsi_prefs.c','guest_prefs_recovery.c','guest_scsi_persistence_r22.c','native_scsi_deadlines.h')},binaries=binaries,fixtures=records)
    (ROOT/'analysis/prefs-recovery-media.json').write_text(json.dumps(metadata,indent=2))
if __name__=='__main__':main()
