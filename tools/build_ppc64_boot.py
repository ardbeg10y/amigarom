"""Link a native Power Mac PPC64 boot image using the workspace's MACPPC SDK build."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import re
import shutil
import signal
import statistics
import struct
import subprocess
import tarfile
import time

ROOT = Path(__file__).resolve().parent.parent
BASE = Path.home()/'aros-g5-sdk-validation-20261117'
CACHE = Path.home()/'.cache/amigarom'
FAT_START = 2048 * 512
RECOVERY_CUTS = ('recover-start', 'recover-quarantine', 'copy-opened', 'recover-copied',
                 'recover-restored', 'recover-temp-removed', 'recover-backup-removed')


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def capture(*command):
    return subprocess.check_output(command, text=True)


def wait_for_clean_fat(disk):
    """Wait for the guest FAT handler to commit both clean-shutdown flags."""
    with disk.open('rb') as stream:
        stream.seek(FAT_START)
        boot = stream.read(512)
    reserved = struct.unpack_from('<H', boot, 14)[0]
    sectors_per_fat = struct.unpack_from('<H', boot, 22)[0]
    if boot[16] != 2 or not reserved or not sectors_per_fat:
        raise RuntimeError('Expected the two-FAT fixture created by mkfs.fat')
    offsets = [FAT_START + (reserved + index * sectors_per_fat) * 512 + 2 for index in range(2)]
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        with disk.open('rb', buffering=0) as stream:
            flags = []
            for offset in offsets:
                stream.seek(offset)
                flags.append(struct.unpack('<H', stream.read(2))[0])
        if all(flag & 0x8000 for flag in flags):
            return
        time.sleep(0.2)
    raise RuntimeError(f'Guest did not clear the FAT dirty flag on {disk}')


def boot(image, firmware, log_path, commands, disk=None, write_disk=False, cut_at=None):
    command = ['qemu-system-ppc64', '-M', 'mac99,via=pmu', '-cpu', '970fx', '-m', '1024',
               '-bios', str(firmware), '-kernel', str(image), '-display', 'none', '-serial', 'stdio',
               '-monitor', 'none', '-no-reboot', '-nic', 'none']
    options = 'econsole nofbcon nogfx netdebug=off'
    if disk:
        command += ['-device', 'sii3112,id=sata', '-drive', f'file={disk},format=raw,if=none,id=disk,cache=writeback',
                    '-device', 'ide-hd,drive=disk,bus=sata.0']
        options += ' k2sata-test-sii3112'
        if write_disk:
            options += ' k2sata-write=on'
    command += ['-append', options]
    input_hash = sha(disk) if disk else None
    with log_path.open('wb') as log:
        proc = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=log, stderr=subprocess.STDOUT)

        def wait_for(marker, offset=0):
            deadline = time.monotonic() + 40
            while time.monotonic() < deadline and proc.poll() is None:
                seen = log_path.read_bytes()[offset:]
                if re.search(marker, seen):
                    return seen
                if re.search(rb'^FAIL |PPC64_PREFS_FAIL|Software Failure|Kernel panic', seen, re.M):
                    raise RuntimeError(f'Guest failed in {log_path}')
                time.sleep(0.15)
            raise RuntimeError(f'Missing guest marker {marker!r} in {log_path}')

        try:
            wait_for(rb'\r?\n1> ')
            for index, (line, marker) in enumerate(commands):
                start = log_path.stat().st_size
                proc.stdin.write(line.encode() + b'\r')
                proc.stdin.flush()
                wait_for(marker, start)
                if cut_at and index == len(commands) - 1:
                    proc.kill()
                    if proc.wait(timeout=5) != -signal.SIGKILL:
                        raise RuntimeError(f'Expected SIGKILL at {cut_at}')
                else:
                    wait_for(rb'\r?\n1> ', start)
            if write_disk and not cut_at:
                wait_for_clean_fat(disk)
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
            proc.stdin.close()
    console = log_path.read_bytes()
    status = re.search(rb'\[KRN\] Running in real mode, MSR=([0-9a-fA-F]{16})', console)
    if not status or not int(status[1], 16) & (1 << 63) or not all(
        marker in console for marker in (b'[exec] AROS for Power Mac G5, 64-bit', b'0 failed')
    ):
        raise RuntimeError(f'Missing architecture or bootfile evidence in {log_path}')
    if re.search(rb'^FAIL |PPC64_PREFS_FAIL|Software Failure|Kernel panic', console, re.M):
        raise RuntimeError(f'Guest failed in {log_path}')
    if cut_at and console.splitlines().count(f'PREFS_CRASH_READY {cut_at}'.encode()) != 1:
        raise RuntimeError(f'Missing unique cut marker at {cut_at}')
    return dict(command=command, log=str(log_path), sha256=sha(log_path), exit_code=proc.returncode,
                cut_at=cut_at, disk_input_sha256=input_hash,
                checks=len(re.findall(rb'^PASS ', console, re.M)), disk_sha256=sha(disk) if disk else None)


def audit_fat(disk, output, name):
    partition = output/(name + '-partition.img')
    with disk.open('rb') as source, partition.open('wb') as target:
        source.seek(FAT_START)
        shutil.copyfileobj(source, target)
    audit_log = output/(name + '-filesystem-audit.log')
    command = ['fsck.fat', '-vn', str(partition)]
    with audit_log.open('wb') as log:
        subprocess.run(command, check=True, stdout=log, stderr=subprocess.STDOUT)
    return dict(command=command, log=str(audit_log), sha256=sha(audit_log), exit_code=0)


def test_interrupted_recovery(image, firmware, output, seed_disk, assign):
    marker_pass = rb'\r?\nPPC64_PREFS_PASS\r?\n'

    def exercise(case):
        source, point = case
        name = f'{source}-{point}'
        cut_disk = output/f'{name}-cut.img'
        repaired_disk = output/f'{name}-repaired.img'
        shutil.copyfile(seed_disk, cut_disk)
        marker_cut = rb'\r?\nPREFS_CRASH_READY ' + re.escape(point.encode()) + rb'\r?\n'
        cut = boot(image, firmware, output/f'{name}-cut.log',
                   [assign, (f'RAM:C/PPC64PrefsTest cut-{source} {point}', marker_cut)],
                   cut_disk, write_disk=True, cut_at=point)
        if cut['checks'] != 1 or cut['disk_sha256'] == cut['disk_input_sha256']:
            raise RuntimeError(f'Missing flushed fixture before cut {name}')
        shutil.copyfile(cut_disk, repaired_disk)
        retry = boot(image, firmware, output/f'{name}-retry.log',
                     [assign, (f'RAM:C/PPC64PrefsTest resume-{source}', marker_pass)], repaired_disk, write_disk=True)
        if retry['checks'] != 5 or cut['disk_sha256'] != retry['disk_input_sha256']:
            raise RuntimeError(f'Retry did not verify the interrupted disk {name}')
        cold = boot(image, firmware, output/f'{name}-cold.log',
                    [assign, (f'RAM:C/PPC64PrefsTest verify-{source}', marker_pass)], repaired_disk)
        if cold['checks'] != 4 or retry['disk_sha256'] != cold['disk_input_sha256'] or cold['disk_sha256'] != cold['disk_input_sha256']:
            raise RuntimeError(f'Fresh read-only verification did not preserve {name}')
        return dict(source=source, checkpoint=point, cut_image=str(cut_disk), final_image=str(repaired_disk),
                    cut=cut, retry=retry, cold=cold, fat_audit=audit_fat(repaired_disk, output, name))

    cases = [('backup', point) for point in RECOVERY_CUTS] + [('temp', 'copy-opened'), ('temp', 'recover-copied')]
    with ThreadPoolExecutor(max_workers=3) as pool:
        return list(pool.map(exercise, cases))


def benchmark_prefs(image, firmware, output, assign):
    iterations = 4000
    pairs = 5
    commands = [assign]
    for executable in ('PrefsR3Bench', 'PrefsPPC64Bench'):
        commands.append((f'RAM:C/{executable} corpus', rb'\r?\nPREFS_CORPUS_PASS 17\r?\n'))
    for trial in range(pairs):
        options = [('PrefsR3Bench', 'r3'), ('PrefsPPC64Bench', 'optimized')]
        if trial % 2:
            options.reverse()
        for operation in ('check', 'recover'):
            for executable, version in options:
                marker = rb'\r?\nPREFS_BENCH ' + f'{version} {operation} {iterations} '.encode() + rb'\d+ \d+\r?\n'
                commands.append((f'RAM:C/{executable} {operation} {iterations}', marker))
    log = output / 'benchmark-serial.log'
    run = boot(image, firmware, log, commands)
    serial = log.read_bytes()
    if serial.splitlines().count(b'PREFS_CORPUS_PASS 17') != 2:
        raise RuntimeError('Expected identical parser corpus results from both variants')
    measurements = {}
    for version, operation, count, hz, ticks in re.findall(rb'^PREFS_BENCH (\S+) (\S+) (\d+) (\d+) (\d+)\r?$', serial, re.M):
        variants = measurements.setdefault(operation.decode(), {})
        variants.setdefault(version.decode(), []).append(1_000_000 * int(ticks) / (int(count) * int(hz)))
    for operation in ('check', 'recover'):
        variants = measurements[operation]
        if len(variants['r3']) != pairs or len(variants['optimized']) != pairs:
            raise RuntimeError(f'Incomplete performance samples for {operation}')
        old = statistics.median(variants['r3'])
        new = statistics.median(variants['optimized'])
        variants['median_us'] = {'r3': old, 'optimized': new}
        variants['speedup'] = old / new
        print(f'{operation}: {old:.2f} us -> {new:.2f} us ({old / new:.2f}x)', flush=True)
    return dict(run=run, iterations=iterations, pairs=pairs, corpus_cases=17, results=measurements)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--package', type=Path, help='Copy the tested release to a fresh package directory')
    parser.add_argument('--sdk', type=Path, default=BASE/'sdk-final/aros-ppc64-sdk-20261117')
    parser.add_argument('--core', type=Path, default=BASE/'core')
    parser.add_argument('--source', type=Path, default=BASE/'kaffeine')
    parser.add_argument('--link-receipt', type=Path, default=CACHE/'scr-ppc64-qemu-20261118/kernel-inputs.json')
    parser.add_argument('--firmware', type=Path, default=Path.home()/'.cache/macppc-pr49/openbios-ppc')
    parser.add_argument('--accept-updated-inputs', action='store_true',
                        help='Record locally rebuilt objects that differ from the old link receipt and boot-test the new image')
    args = parser.parse_args()
    out = args.output.resolve()
    out.mkdir(parents=True)
    tools = args.sdk/'bin'
    gcc = tools/'ppc64-aros-gcc'
    system = args.core/'bin/powermac-ppc64/AROS'
    receipt = json.loads(args.link_receipt.read_text())
    link = receipt['link_command']
    bootfiles = [i for i, value in enumerate(link) if Path(value).name == 'bootfiles.o']
    if len(bootfiles) != 1:
        raise RuntimeError('Expected a single bootfile archive in the link receipt')
    known = receipt['unchanged_sdk_kernel_inputs']
    inputs = {}
    updated_inputs = {}
    outputs = {link[link.index(flag) + 1] for flag in ('-o', '-Map')} | {link[bootfiles[0]]}
    for value in link[1:]:
        if value.startswith('/') and value not in outputs:
            inputs[value] = sha(Path(value))
            if value in known and inputs[value] != known[value]:
                updated_inputs[value] = {'previous': known[value], 'current': inputs[value]}
    if updated_inputs and not args.accept_updated_inputs:
        raise RuntimeError(f'PPC64 link inputs changed since the boot receipt: {list(updated_inputs)}')
    with (out/'build.log').open('w') as log:

        def build(*command):
            subprocess.run(command, check=True, stdout=log, stderr=subprocess.STDOUT)

        flags = ['-O2', '-Wall', '-Wno-pointer-sign', '-Wno-volatile-register-var', '-static']
        utility = out/'SCSIPrefs'
        guest = out/'PPC64PrefsTest'
        injected = out/'SCSIPrefsTest'
        benchmark_source = ROOT/'tools/guest_ppc64_prefs_bench.c'
        baseline_source = ROOT/'artifacts/powermac-ppc64-r3/sources/scsi_prefs.c'
        benchmarks = {'PrefsR3Bench': (baseline_source, 'r3'), 'PrefsPPC64Bench': (ROOT/'tools/scsi_prefs.c', 'optimized')}
        build(gcc, *flags, '-DSCSIPREFS_OFFLINE', ROOT/'tools/scsi_prefs.c', '-o', utility)
        build(gcc, *flags, '-DSCSIPREFS_OFFLINE', '-DSCSIPREFS_TEST', ROOT/'tools/scsi_prefs.c', '-o', injected)
        build(gcc, *flags, ROOT/'tools/guest_ppc64_prefs.c', '-o', guest)
        for name, (source, version) in benchmarks.items():
            build(gcc, *flags, '-DSCSIPREFS_OFFLINE', f'-DPREFS_SOURCE="{source}"', f'-DBENCH_NAME="{version}"',
                  benchmark_source, '-o', out/name)
        for program in (utility, guest, injected):
            header = program.read_bytes()[:64]
            if header[:9] != b'\x7fELF\x02\x02\x01\x0f\x01' or header[16:20] != b'\x00\x01\x00\x15' or header[48:52] != b'\x00\x00\x00\x01':
                raise RuntimeError(f'Expected AROS ELF64BE PPC64 ELFv1 program: {program}')

        def image(name, with_tests):
            directory = out/name
            directory.mkdir()
            files = {'C/SCSIPrefs': utility, 'C/Assign': system/'C/Assign'}
            for library in ('stdc', 'stdcio', 'posixc', 'locale'):
                files[f'Libs/{library}.library'] = system/'Libs'/f'{library}.library'
            if with_tests:
                files['C/PPC64PrefsTest'] = guest
                files['C/SCSIPrefsTest'] = injected
                files.update({f'C/{name}': out/name for name in benchmarks})
            archive = directory/'bootfiles.tar'
            with tarfile.open(archive, 'w', format=tarfile.USTAR_FORMAT) as tar:
                for member, path in sorted(files.items()):
                    item = tar.gettarinfo(path, member)
                    item.uid = item.gid = item.mtime = 0
                    item.uname = item.gname = ''
                    with path.open('rb') as stream:
                        tar.addfile(item, stream)
            asm = directory/'bootfiles.S'
            asm.write_text('.section .rodata.bootfiles,"a"\n.globl __bootfiles_start, __bootfiles_end\n'
                           '.balign 512\n__bootfiles_start:\n'
                           f'.incbin "{archive}"\n__bootfiles_end:\n')
            bootfile_object = directory/'bootfiles.o'
            native = directory/'kernel.elf64'
            qemu = directory/'kernel-qemu'
            command = [str(tools/'ppc64-aros-ld'), *link[1:]]
            command[command.index('-o') + 1] = str(native)
            command[command.index('-Map') + 1] = str(directory/'kernel.map')
            command[bootfiles[0]] = str(bootfile_object)
            build(gcc, '-c', asm, '-o', bootfile_object)
            build(*command)
            build(tools/'ppc64-aros-objcopy', '-O', 'elf32-powerpc', native, qemu)
            return qemu, dict(link_command=command, native_sha256=sha(native), qemu_sha256=sha(qemu),
                              bootfiles={member: sha(path) for member, path in files.items()})

        release, release_info = image('release', False)
        test, test_info = image('validation', True)

    firmware = args.firmware.resolve()
    assign = ('RAM:C/Assign LIBS: RAM:Libs', rb'\r?\n1> ')
    disk = out/'prefs-fat.img'
    with disk.open('wb') as stream:
        stream.truncate(9 * 1024 * 1024)
    subprocess.run(['sfdisk', '--quiet', str(disk)], input='label: dos\nstart=2048, type=06\n', text=True, check=True)
    subprocess.run(['mkfs.fat', '-F', '16', '-s', '1', '-n', 'AROSFAT', '--offset=2048', str(disk), '8192'], check=True)
    runs = [boot(release, firmware, out/'release-serial.log', [assign,
                ('RAM:C/SCSIPrefs', rb'\r?\nUsage: SCSIPrefs check\|recover FILE')])]
    for mode in ('ram', 'disk', 'fat-errors', 'restart'):
        runs.append(boot(test, firmware, out/f'{mode}-serial.log', [assign,
                         (f'RAM:C/PPC64PrefsTest {mode}', rb'\r?\nPPC64_PREFS_PASS\r?\n')],
                         disk if mode != 'ram' else None, write_disk=mode in ('disk', 'fat-errors')))
    if [run['checks'] for run in runs] != [0, 13, 4, 10, 5]:
        raise RuntimeError('Guest check count differs from the test suite')
    legacy_prefix = b'AMIGAROM-SCSI 1\nscsi_a3000.device 0 3000 800 1000\n'
    marker = f'PREFS_SHORT_WRITE recover-copy {len(legacy_prefix)}'.encode()
    for test_log in ('ram-serial.log', 'fat-errors-serial.log'):
        if (out/test_log).read_bytes().splitlines().count(marker) != 1:
            raise RuntimeError(f'The guest did not write the intended legacy prefix in {test_log}')
    failure_lines = (out/'fat-errors-serial.log').read_bytes().splitlines()
    if failure_lines.count(b'PPC64_FAT_FULL free=0 error=221') != 1 or failure_lines.count(
        b'SCSIPrefs: snapshot write failed at recover-copy (DOS error 221)'
    ) != 1:
        raise RuntimeError('The FAT volume did not report exhaustion through the production recovery path')
    if runs[-1]['disk_sha256'] != runs[-2]['disk_sha256']:
        raise RuntimeError('The read-only verification boot changed the disk image')
    fat_audit = audit_fat(disk, out, 'fat')
    benchmarks = benchmark_prefs(test, firmware, out, assign)
    interruptions = test_interrupted_recovery(test, firmware, out, disk, assign)
    manifest = dict(date='2026-11-23', target='powermac-ppc64, big-endian ELFv1', emulator=capture('qemu-system-ppc64', '--version').splitlines()[0],
                    firmware_sha256=sha(firmware), source_revision=capture('git', '-C', args.source, 'rev-parse', 'HEAD').strip(),
                    sdk_version=capture(gcc, '--version').splitlines()[0], sdk_compiler_sha256=sha(gcc), utility_sha256=sha(utility),
                    source_sha256={name: sha(ROOT/'tools'/name) for name in ('scsi_prefs.c', 'native_scsi_deadlines.h', 'guest_ppc64_prefs.c',
                                                                            'guest_ppc64_prefs_bench.c')},
                    base_link_inputs=inputs, updated_link_inputs=updated_inputs, release=release_info, validation=test_info, runs=runs,
                    fat_audit=fat_audit, interruptions=interruptions,
                    benchmarks=benchmarks | {'baseline_source_sha256': sha(baseline_source),
                                             'release_bytes': utility.stat().st_size,
                                             'baseline_release_bytes': (baseline_source.parent.parent/'SCSIPrefs').stat().st_size})
    (out/'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    if args.package:
        package = args.package.resolve()
        sources = package/'sources'
        evidence = package/'evidence'
        package.mkdir(parents=True)
        sources.mkdir()
        evidence.mkdir()
        for filename in ('kernel-qemu', 'kernel.elf64', 'bootfiles.tar'):
            shutil.copyfile(out/'release'/filename, package/filename)
        for filename in ('SCSIPrefs', 'manifest.json'):
            shutil.copyfile(out/filename, package/filename)
        shutil.copyfile(ROOT/'tools/run_ppc64_boot.sh', package/'boot-qemu.sh')
        for filename in manifest['source_sha256']:
            shutil.copyfile(ROOT/'tools'/filename, sources/filename)
        for filename in ('LICENSE', 'LICENSE.Author', 'LICENSE.GPL', 'LICENSE.LGPL', 'ACKNOWLEDGEMENTS'):
            shutil.copyfile(args.source/filename, package/('AROS-' + filename + '.txt'))
        shutil.copyfile(ROOT/'LICENSE', package/'AMIGAROM-LICENSE.txt')
        logs = runs + [fat_audit, benchmarks['run']]
        for case in interruptions:
            logs.extend(case[phase] for phase in ('cut', 'retry', 'cold', 'fat_audit'))
        for record in logs:
            path = Path(record['log'])
            shutil.copyfile(path, evidence/path.name)
        always = {'kernel-qemu': release_info['qemu_sha256'], 'kernel.elf64': release_info['native_sha256'],
                  'SCSIPrefs': manifest['utility_sha256']}
        for filename, expected in always.items():
            if sha(package/filename) != expected:
                raise RuntimeError(f'Packaged bytes changed: {filename}')
    print(f'Passed {sum(run["checks"] for run in runs)} native regression checks and '
          f'{len(interruptions)} interruption/recovery pairs.')


if __name__ == '__main__':
    main()
