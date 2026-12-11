"""Build and exercise isolated OFS space and partial-write fixtures in WSL."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import subprocess

from prepare_prefs_failure_media import ROOT, CACHE, sha
from prepare_recovery_media import snapshot

CASES = {
    'first': ['0', '1', '2', 'temp-header', 'temp-body', 'main-copy'],
    'replace': ['0', '3', 'temp-body', 'backup-copy', 'main-copy'],
    'recover-bad': ['0', '1', 'recover-copy'],
    'recover-temp': ['recover-copy'],
    'recover-legacy': ['recover-copy'],
}
MACHINES = [('wd', 'scsi_a3000.device', 'a3000-ntsc', 'scsi0', 'scsi2'),
            ('ncr', 'scsi_a4000t.device', 'a4000t-ntsc', 'scsi0_a4000t', 'scsi2_a4000t')]
SOURCES = {'SCSIPrefs': 'scsi_prefs.c', 'SCSIPrefsTest': 'scsi_prefs.c',
           'GuestPrefsSpace': 'guest_prefs_space.c'}


def prepare(out, media, only):
    sdk = CACHE / 'aros-build/bin/linux-x86_64/tools'
    media.mkdir(parents=True)
    for binary, source in SOURCES.items():
        elf = media / (binary + '.elf')
        flags = ['-DSCSIPREFS_TEST'] if binary == 'SCSIPrefsTest' else []
        subprocess.run([str(sdk/'crosstools/m68k-aros-gcc'), '-Os', '-Wall', '-Wno-pointer-sign',
                        '-Wno-volatile-register-var', '-m68000', '-msoft-float', '-static', *flags,
                        str(ROOT/'tools'/source), '-o', str(elf)], check=True)
        subprocess.run([str(sdk/'elf2hunk'), str(elf), str(media/binary)], check=True, stdout=subprocess.DEVNULL)
    fixtures = []
    for machine, device, profile, primary, peer in MACHINES:
        for scenario, faults in CASES.items():
            for fault in faults:
                name = f'{machine}-{scenario}-{fault}'
                if only and name not in only:
                    continue
                disk = media/name/'disk'
                (disk/'C').mkdir(parents=True)
                (disk/'S').mkdir()
                for binary in SOURCES:
                    (disk/'C'/binary).write_bytes((media/binary).read_bytes())
                folder = disk/'S'
                (folder/'Startup-Sequence').write_text(f'Stack 32768\nC:GuestPrefsSpace {device} {scenario} {fault}\n')
                if scenario == 'replace':
                    (folder/'SCSI.prefs').write_text(snapshot(device))
                if scenario == 'recover-bad':
                    (folder/'SCSI.prefs').write_text('damaged main\n')
                    (folder/'SCSI.prefs.bak').write_text(snapshot(device))
                if scenario == 'recover-temp':
                    (folder/'SCSI.prefs.tmp').write_text(snapshot(device, True))
                if scenario == 'recover-legacy':
                    (folder/'SCSI.prefs.bak').write_text(snapshot(device).replace('SCSI 2', 'SCSI 1').split('END ')[0])
                if fault in ('1', '2', '3'):
                    (folder/'reserve').write_bytes(bytes({'1': 0, '2': 1, '3': 489}[fault]))
                if fault.isdigit():
                    (folder/'filler').write_bytes(bytes(488 * 7400))
                rdb = media/name/'rdb'
                subprocess.run(['python3', str(ROOT/'tools/prepare_native_disk.py'), '--disk-dir', str(disk),
                                '--output', str(rdb), '--copytoafs', str(sdk/'copytoafs'), '--install-bootblock',
                                str(CACHE/'install-bootblock'), '--cylinders', '64'], check=True, stdout=subprocess.DEVNULL)
                image = rdb/'native-test.hdf'
                subprocess.run(['unadf', '-l', str(rdb/'partition.ofs')], check=True, stdout=subprocess.DEVNULL)
                fixtures.append(dict(name=name, device=device, scenario=scenario, fault=fault, profile=profile,
                                     controller=primary, peer=peer, image=str(image), sha256=sha(image)))
    metadata = dict(binaries={name: dict(path=str(media/name), sha256=sha(media/name)) for name in SOURCES},
                    source_sha256={name: sha(ROOT/'tools'/name) for name in set(SOURCES.values()) | {'native_scsi_deadlines.h'}},
                    fixtures=fixtures)
    (out/'media.json').write_text(json.dumps(metadata, indent=2))
    return fixtures


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', default='prefs-r24-audited')
    parser.add_argument('--only', nargs='*')
    parser.add_argument('--jobs', type=int, default=6)
    args = parser.parse_args()
    if os.geteuid() != 0:
        parser.error('Run in WSL as root')
    out = ROOT/'analysis/emulator'/args.output
    out.mkdir(parents=True)
    fixtures = prepare(out, CACHE/args.output, args.only)
    banks = ROOT/'artifacts/prefs-r23'
    engine = CACHE/'fs-uae-deadline-source/fs-uae'

    def launch(fixture, phase, image):
        name = fixture['name'] + '-' + phase
        directory = out/name
        command = ['bash', str(ROOT/'tools/run_emulator_wsl.sh'), fixture['profile'],
                   '--rom', str(banks/'aros-amiga-m68k-rom.bin'), '--ext', str(banks/'aros-amiga-m68k-ext.bin'),
                   '--emulator', str(engine), '--hardfile', str(image), '--controller', fixture['controller'],
                   '--extra-hardfile', fixture['peer']+'='+fixture['image'], '--serial-results', '--seconds',
                   '35' if fixture['fault'].isdigit() and phase == 'test' else '12', '--output', str(directory)]
        with (out/(name+'-launcher.log')).open('wb') as log:
            subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, check=True)
        record = json.loads((directory/'run.json').read_text())
        print(name, record['guest_checks_passed'], record['guest_checks_failed'], record['guest_smoke_pass'], flush=True)
        return dict(fixture=fixture['name'], name=name, phase=phase, command=command, **record)

    def run(fixture):
        initial = launch(fixture, 'test', fixture['image'])
        records = [initial]
        if initial['guest_smoke_pass']:
            records.append(launch(fixture, 'restart', out/initial['name']/'native-test.hdf'))
        return records

    records = []
    with ThreadPoolExecutor(max_workers=args.jobs) as executor:
        for result in executor.map(run, fixtures):
            records.extend(result)
            (out/'execution.json').write_text(json.dumps(records, indent=2))
    return 0 if records and all(r['guest_smoke_pass'] for r in records) else 1


if __name__ == '__main__':
    raise SystemExit(main())
