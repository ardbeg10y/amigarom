"""Audit the combined Kickstart matrix and write machine-readable evidence."""

import argparse
import json
from pathlib import Path

from analyze_audio import analyze as analyze_audio
from emulator_smoke import PROFILES, combined_rom_loaded, digest
from package_kickstart import BANK_SIZE, CDTV_ROM, GENERAL_ROM
from run_classic_matrix import ROOT, cases


def read(path):
    return json.loads(path.read_text(encoding='utf-8'))


def audit_case(directory, images, engine, case):
    name = case['name']
    profile = case['profile']
    transport = case['transport']
    path = directory / name
    run = read(path / 'run.json')
    log = (path / 'emulator-stdout.log').read_text(errors='replace')
    serial = (path / 'guest-serial.log').read_text(errors='replace')
    image_name = CDTV_ROM if profile.startswith('cdtv') else GENERAL_ROM
    image = images[image_name]
    snapshot = path / 'input-kickstart.rom'
    assert run['profile'] == profile and run['exit_code'] == 0, name
    assert run['emulator_sha256'] == engine, name
    assert digest(snapshot) == run['combined_rom_sha256'] == image['sha256'], name
    assert [run['ext_sha256'], run['rom_sha256']] == [bank['sha256'] for bank in image['banks']], name
    assert 'kickstart_ext_file' not in run['config'] and str(snapshot) == run['config']['kickstart_file'], name
    assert run['explicit_rom_load_verified'] and combined_rom_loaded(
        log, snapshot, snapshot.read_bytes(), profile.startswith('cdtv')), name
    assert not any(message in serial for message in (
        'Software Failure!', 'Bus Error!', 'controller completion timeout', '[CD32] data read failed')), name
    assert profile == 'a3000' or '[A3000SCSI]' not in serial, name
    assert profile.startswith('a4000t') or '[A4000TSCSI]' not in serial, name
    assert run['guest_smoke_pass'] and run['guest_checks_failed'] == 0, name
    assert run['guest_checks_passed'] == case['checks'], name

    config = run['config']
    for key, value in PROFILES[profile].items():
        assert config[key] == value, (name, key)
    cpu = {'68000': '68000', '68010': '68010', '68020': '68020', '68EC020': '68020',
           '68030': '68030', '68040': '68040', '68040-NOMMU': '68040',
           '68060': '68060', '68060-NOMMU': '68060'}[config['cpu']]
    mmu = cpu if config['cpu'] in ('68030', '68040', '68060') else '0'
    assert any(f'CPU={cpu},' in line and f'MMU={mmu},' in line and line in log
               for line in run['effective_cpu_log']), name
    if 'uae_chipset_compatible' in config:
        assert f'set option "chipset_compatible" to "{config["uae_chipset_compatible"]}" (result: 1)' in log, name
    debug = (path / 'fsuae/Cache/Logs/debug.uae').read_text()
    prefs = dict(line.split('=', 1) for line in debug.splitlines() if '=' in line)
    assert int(prefs['chipmem_size']) * 512 == config['chip_memory'], name
    assert int(prefs['bogomem_size']) * 256 == config['slow_memory'], name
    assert int(prefs['fastmem_size']) * 1024 == config['fast_memory'], name
    fast_keys = ('fastmem_size', 'fastmem2_size', 'mem25bit_size', 'a3000mem_size', 'mbresmem_size',
                 'z3mem_size', 'z3mem2_size')
    fast_kib = 1024 * sum(int(prefs.get(key, 0)) for key in fast_keys)
    if profile in ('a1000-stock', 'a500-stock', 'a500plus-stock', 'a600-stock', 'cd32', 'cdtv-stock'):
        assert fast_kib == 0, name

    if transport == 'directory':
        assert run['startup_sequence_executions'] == 2, name
    if transport == 'lun7':
        assert run['native_controller'] == 'scsi6@7' and '[A3000SCSI] target 6 LUN 7 unit 76:' in serial, name
        assert 'hard_drive_1' not in config, name
    if transport == 'ncr':
        target = case.get('target', 0)
        assert run['native_controller'] == f'scsi{target}_a4000t', name
        assert f'[A4000TSCSI] target {target} LUN 0 unit {target}:' in serial, name
        assert 'hard_drive_1' not in config, name
    if transport in ('multi-lun', 'ncr-multi'):
        ncr = transport == 'ncr-multi'
        tag = 'three-sector cross-target' if ncr else 'cross-LUN'
        assert serial.count(f'PASS {tag} read-back isolation') == 4, name
        for disk in run['extra_hardfiles']:
            assert disk['input_sha256'] == disk['output_sha256'], (name, disk['controller'])
        assert run['hardfile_input_sha256'] == run['hardfile_output_sha256'], name
    if transport == 'audio':
        pcm = analyze_audio(path)
        assert pcm['capture_sha256'] == run['audio_capture_sha256'], name
        assert pcm['disc_A_stereo_verified'] and pcm['disc_B_stereo_verified'] and pcm['pause_silence_verified'], name
        assert any('insert ""' in event for event in run['disc_change_events']), name
        assert any('disc-B.cue' in event for event in run['disc_change_events']), name
    return dict(profile=profile, transport=transport, rom=image_name, checks=case['checks'],
                cpu=cpu, mmu=mmu, chip_kib=config['chip_memory'], fast_total_kib=fast_kib,
                evidence=str((path / 'run.json').relative_to(ROOT)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    parser.add_argument('--probes', type=Path, help='A1000 stock and unpatched FS-UAE cross-checks')
    args = parser.parse_args()
    directory = args.directory.resolve()
    plan = read(directory / 'matrix-plan.json')
    assert plan['combined_roms']
    package = Path(plan['artifacts'])
    images = read(package / 'manifest.json')['images']
    for name, image in images.items():
        path = package / name
        assert path.stat().st_size == image['bytes'] == 2 * BANK_SIZE
        assert digest(path) == image['sha256'], name
    rows = [audit_case(directory, images, plan['emulator_sha256'], case) for case in cases(combined=True)]
    points = sum(row['checks'] for row in rows)
    summary = dict(date=plan['date'], images=images, emulator_sha256=plan['emulator_sha256'], runs=len(rows),
                   guest_checks=points, cases=rows)
    if args.probes:
        probes = args.probes.resolve()
        stock_engine = digest(Path('/usr/bin/fs-uae'))
        stock_a1000 = dict(name='a1000-stock', profile='a1000-stock', transport='floppy', checks=22)
        stock_cases = [case for case in cases() if case['name'] in ('a500-stock', 'cd32', 'cdtv-stock')]
        extra = [audit_case(probes, images, plan['emulator_sha256'], stock_a1000)]
        extra.extend(audit_case(probes, images, stock_engine, case) for case in stock_cases)
        summary['supplemental'] = dict(stock_emulator_sha256=stock_engine, runs=len(extra),
                                       guest_checks=sum(row['checks'] for row in extra), cases=extra)
    (directory / 'compatibility.json').write_text(json.dumps(summary, indent=2) + '\n', encoding='utf-8')
    print(f'{len(rows)} combined-ROM runs passed {points} guest checks.')


if __name__ == '__main__':
    main()
