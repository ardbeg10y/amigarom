"""Run the open-CDFS ROM on native classic Amiga boot transports (WSL root)."""
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path
import argparse
import hashlib
import json
import os
import subprocess
import time
from clean_build_regression import check_emulator_faults
from package_kickstart import CDTV_ROM, GENERAL_ROM

ROOT=Path(__file__).resolve().parent.parent
CACHE=Path('/home/jsopanen/.cache/amigarom')

def cases(combined=False):
    result=[]
    def add(name,profile,transport,checks=22,seconds=50,**extra):
        result.append(dict(name=name,profile=profile,transport=transport,checks=checks,seconds=seconds,**extra))
    for profile in ('a500-stock','a500-expanded','a500plus-stock','a500plus','a1000-expanded','a2000'):
        add(profile,profile,'floppy',seconds=65)
    add('a500-reboot','a500-stock','directory',seconds=65,warm_reset=True)
    for profile in ('a600-stock','a600','a1200','a4000','a4000-mmu','a4000t'):
        add(profile,profile,'ide')
    add('a3000','a3000','scsi')
    for profile in ('cd32','cdtv-stock','cdtv-expanded'):
        add(profile,profile,'cd',checks=23)
    for profile in ('cd32','cdtv-stock'):
        add(profile+'-filesystem',profile,'cdfs',checks=29)
        add(profile+'-audio',profile,'audio',checks=23,seconds=65)
    add('a3000-multi-lun','a3000','multi-lun',checks=30)
    add('a3000-lun7-boot','a3000','lun7')
    if combined:
        add('a4000t-ncr','a4000t','ncr')
        add('a4000t-ncr-nommu','a4000t-nommu','ncr')
        add('a4000t-ncr-id6','a4000t','ncr',target=6)
        add('a4000t-ncr-multi','a4000t','ncr-multi',checks=57)
        for profile in ('a500-010','a1200-020','a1200-030','a4000-060','a4000-060-nommu','a4000-z3'):
            add(profile,profile,'directory',seconds=35)
    return result

def command(case,artifacts,engine,out,combined=False):
    cdtv=case['profile'].startswith('cdtv')
    args=['bash',str(ROOT/'tools/run_emulator_wsl.sh'),case['profile'],
          '--emulator',str(engine),'--output',str(out),'--seconds',str(case['seconds'])]
    if combined:
        args+=['--rom', str(artifacts / (CDTV_ROM if cdtv else GENERAL_ROM))]
    else:
        prefix=artifacts/'cdtv/aros-cdtv' if cdtv else artifacts/'aros-amiga-m68k'
        args+=['--rom',str(prefix)+'-rom.bin','--ext',str(prefix)+'-ext.bin']
    transport=case['transport']
    if transport=='floppy': args+=['--floppy',str(ROOT/'artifacts/a500-test.adf')]
    elif transport=='directory': args+=['--disk',str(ROOT/'artifacts/test-disk'),'--warm-reset']
    elif transport in ('ide','scsi','lun7'):
        args+=['--hardfile',str(CACHE/'native-media-rdb16/native-test.hdf'),
               '--controller',{'ide':'ide0','scsi':'scsi0','lun7':'scsi6@7'}[transport]]
    elif transport=='cd': args+=['--cd',str(CACHE/'native-cd.iso')]
    elif transport=='cdfs': args+=['--cd',str(CACHE/'cdfs-media-v2/cdfs.iso')]
    elif transport=='audio':
        args+=['--cd',str(CACHE/'audio-media-v4/disc-A.cue'),'--cd-swap',str(CACHE/'audio-media-v4/disc-B.cue'),'--capture-audio']
    elif transport=='multi-lun':
        media=CACHE/'lun-media'
        args+=['--hardfile',str(media/'target-0-lun-0/native-test.hdf'),'--controller','scsi0','--serial-results']
        for target,lun in ((0,1),(2,3),(6,7)):
            args+=['--extra-hardfile',f'scsi{target}@{lun}='+str(media/f'target-{target}-lun-{lun}/native-test.hdf')]
    elif transport=='ncr':
        args+=['--hardfile',str(CACHE/'native-media-rdb16/native-test.hdf'),
               '--controller',f'scsi{case.get("target", 0)}_a4000t']
    elif transport=='ncr-multi':
        media=CACHE/'ncr-media'
        args+=['--hardfile',str(media/'target-0/native-test.hdf'),
               '--controller','scsi0_a4000t','--serial-results']
        for target in (2,5,6):
            args+=['--extra-hardfile',f'scsi{target}_a4000t='+str(media/f'target-{target}/native-test.hdf')]
    else: raise ValueError(transport)
    return args

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True,help='Evidence output directory')
    parser.add_argument('--artifacts',type=Path,default=ROOT/'artifacts/universal-kickstart-r6',help='Packaged ROM directory')
    parser.add_argument('--emulator',type=Path,default=CACHE/'fs-uae-source/fs-uae')
    parser.add_argument('--combined-roms',action='store_true',help='Load the two combined Kickstart images from --artifacts')
    parser.add_argument('--cases',nargs='+',help='Optional subset of case names to run')
    parser.add_argument('--jobs',type=int,default=4,choices=range(1,9))
    args=parser.parse_args()
    if os.geteuid()!=0: parser.error('Run through WSL as root; isolated emulators run as jsopanen')
    out=args.output.resolve()
    out.mkdir(parents=True,exist_ok=False)
    combined=args.combined_roms or (args.artifacts.resolve()/GENERAL_ROM).is_file()
    plan=cases(combined)
    if args.cases:
        wanted=set(args.cases)
        plan=[c for c in plan if c['name'] in wanted]
    record={'date':time.strftime('%Y-%m-%d'),'artifacts':str(args.artifacts.resolve()),'emulator':str(args.emulator.resolve()),
            'emulator_sha256':hashlib.sha256(args.emulator.read_bytes()).hexdigest(),'cases':plan,'jobs':args.jobs,'combined_roms':combined}
    for case in plan: case['command']=command(case,args.artifacts.resolve(),args.emulator.resolve(),out/case['name'],combined)
    (out/'matrix-plan.json').write_text(json.dumps(record,indent=2))
    started=time.monotonic()
    def run(case):
        with (out/(case['name']+'-launcher.log')).open('wb') as log:
            completed=subprocess.run(case['command'],stdout=log,stderr=subprocess.STDOUT)
        path=out/case['name']/'run.json'
        data=json.loads(path.read_text()) if path.exists() else {}
        okay=completed.returncode==0 and data.get('exit_code')==0 and data.get('explicit_rom_load_verified') and data.get('guest_smoke_pass') and data.get('guest_checks_passed')==case['checks'] and data.get('guest_checks_failed')==0
        serial=(out/case['name']/'guest-serial.log').read_text(errors='replace') if path.exists() else ''
        faults=[s for s in ('Software Failure!','Bus Error!','controller completion timeout','[CD32] data read failed') if s in serial]
        faults.extend(check_emulator_faults(out/case['name']))
        okay=okay and not faults
        if case.get('warm_reset'): okay=okay and data.get('startup_sequence_executions')==2
        status=dict(name=case['name'],returncode=completed.returncode,passed=bool(okay),
                    checks_passed=data.get('guest_checks_passed'),checks_failed=data.get('guest_checks_failed'),
                    cpu_accel_pass=data.get('cpu_accel_pass'),actual_memory_banks=data.get('actual_memory_banks'),faults=faults)
        print(json.dumps(status),flush=True)
        return status
    statuses=[]
    # Exercise the models affected by the SCSI detection fix first.
    schedule=sorted(plan,key=lambda c:0 if c['profile'] in ('a4000','a4000-mmu','a4000t','a3000') else 1)
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for future in as_completed([pool.submit(run,case) for case in schedule]):
            statuses.append(future.result())
            (out/'execution.json').write_text(json.dumps({'completed':len(statuses),'planned':len(plan),'results':statuses},indent=2))
    print(json.dumps({'completed':len(statuses),'all_passed':all(s['passed'] for s in statuses),'seconds':round(time.monotonic()-started,2)}),flush=True)
    if combined and not all(status['passed'] for status in statuses):
        raise SystemExit(1)

if __name__=='__main__': main()
