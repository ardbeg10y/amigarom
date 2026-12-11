"""Run an isolated FS-UAE smoke test under Xvfb (Linux/WSL only).

Never fall back to an emulator-bundled ROM. Output records execution evidence,
not an automatic compatibility verdict. Inspect the screenshots and guest log.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import os
from pathlib import Path
import socket
import shutil
import subprocess
import threading
import time
import zlib
import re

PROFILES = {
    'a500-stock': {'amiga_model': 'A500', 'cpu': '68000', 'chip_memory': 512, 'slow_memory': 512, 'fast_memory': 0},
    'a500-expanded': {'amiga_model': 'A500', 'cpu': '68000', 'chip_memory': 512, 'slow_memory': 512, 'fast_memory': 8192},
    'a500plus': {'amiga_model': 'A500+', 'cpu': '68000', 'chip_memory': 1024, 'slow_memory': 0, 'fast_memory': 8192},
    'a500plus-stock': {'amiga_model': 'A500+', 'cpu': '68000', 'chip_memory': 1024, 'slow_memory': 0, 'fast_memory': 0},
    'a600': {'amiga_model': 'A600', 'cpu': '68000', 'chip_memory': 1024, 'slow_memory': 0, 'fast_memory': 8192},
    'a600-stock': {'amiga_model': 'A600', 'cpu': '68000', 'chip_memory': 1024, 'slow_memory': 0, 'fast_memory': 0},
    'a2000': {'amiga_model': 'A500', 'uae_chipset_compatible': 'A2000', 'cpu': '68000', 'chip_memory': 512, 'slow_memory': 0, 'fast_memory': 8192},
    'a1200': {'amiga_model': 'A1200', 'cpu': '68EC020', 'chip_memory': 2048, 'slow_memory': 0, 'fast_memory': 8192},
    'a3000': {'amiga_model': 'A3000', 'cpu': '68030', 'chip_memory': 2048, 'slow_memory': 0, 'fast_memory': 8192},
    'a4000': {'amiga_model': 'A4000/040', 'cpu': '68040-NOMMU', 'chip_memory': 2048, 'slow_memory': 0, 'fast_memory': 8192},
    'a4000-mmu': {'amiga_model': 'A4000/040', 'cpu': '68040', 'chip_memory': 2048, 'slow_memory': 0, 'fast_memory': 8192},
    'a4000t': {'amiga_model': 'A4000/040', 'uae_chipset_compatible': 'A4000T', 'cpu': '68040', 'chip_memory': 2048, 'slow_memory': 0, 'fast_memory': 8192},
    'a4000t-nommu': {'amiga_model': 'A4000/040', 'uae_chipset_compatible': 'A4000T', 'cpu': '68040-NOMMU', 'chip_memory': 2048, 'slow_memory': 0, 'fast_memory': 8192},
    'cd32': {'amiga_model': 'CD32', 'cpu': '68EC020', 'chip_memory': 2048, 'slow_memory': 0, 'fast_memory': 0},
    'cdtv-stock': {'amiga_model': 'CDTV', 'cpu': '68000', 'chip_memory': 1024, 'slow_memory': 0, 'fast_memory': 0},
    'cdtv-expanded': {'amiga_model': 'CDTV', 'cpu': '68000', 'chip_memory': 1024, 'slow_memory': 0, 'fast_memory': 8192},
    'a1000-expanded': {'amiga_model': 'A1000', 'cpu': '68000', 'chip_memory': 512, 'slow_memory': 0, 'fast_memory': 8192},
    'a1000-stock': {'amiga_model': 'A1000', 'cpu': '68000', 'chip_memory': 512, 'slow_memory': 0, 'fast_memory': 0},
    'a500-010': {'amiga_model': 'A500', 'cpu': '68010', 'chip_memory': 512, 'slow_memory': 512, 'fast_memory': 0},
    'a1200-020': {'amiga_model': 'A1200', 'cpu': '68020', 'chip_memory': 2048, 'slow_memory': 0, 'fast_memory': 8192},
    'a1200-030': {'amiga_model': 'A1200', 'cpu': '68030', 'chip_memory': 2048, 'slow_memory': 0, 'fast_memory': 8192},
    'a4000-060': {'amiga_model': 'A4000/040', 'cpu': '68060', 'chip_memory': 2048, 'slow_memory': 0, 'fast_memory': 8192, 'zorro_iii_memory': 16384},
    'a4000-060-nommu': {'amiga_model': 'A4000/040', 'cpu': '68060-NOMMU', 'chip_memory': 2048, 'slow_memory': 0, 'fast_memory': 8192, 'zorro_iii_memory': 16384},
    'a4000-z3': {'amiga_model': 'A4000/040', 'cpu': '68040', 'chip_memory': 2048, 'slow_memory': 0, 'fast_memory': 4096, 'zorro_iii_memory': 16384},
}
for _native_profile in ('a3000','a4000t','a4000t-nommu'):
    PROFILES[_native_profile+'-ntsc']=dict(PROFILES[_native_profile],ntsc_mode=1)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def media_identity(path):
    path = path.resolve()
    paths = [path]
    if path.suffix.lower() == '.cue':
        paths += [(path.parent / name).resolve() for name in re.findall(r'^FILE\s+"([^"]+)"', path.read_text(), re.MULTILINE | re.IGNORECASE)]
    return [{'path':str(p),'sha256':digest(p),'size':p.stat().st_size} for p in paths]


def parse_emulator_memory_banks(log_text):
    """Extract autoconfig cards and actual mapped RAM banks from FS-UAE stdout."""
    cards = re.findall(r'^Card\s+\d+:.*$', log_text, re.M)
    banks = []
    marker = 'Memory map after autoconfig:'
    pos = log_text.rfind(marker)
    if pos != -1:
        for line in log_text[pos + len(marker):].splitlines()[1:]:
            m = re.match(r'^([0-9A-Fa-f]{8})\s+(\d+[KM]/\d+)\s*=\s*(\d+[KM])\s+(.+)$', line.strip())
            if not m:
                if line.strip():
                    break
                continue
            desc = m.group(4).strip()
            if any(tok in desc for tok in ('Chip memory', 'Fast memory', 'Slow memory', 'Z3', 'RAM', 'MB')):
                banks.append({
                    'base': '0x' + m.group(1).upper(),
                    'span': m.group(2),
                    'size': m.group(3),
                    'description': desc,
                })
    return cards, banks


def combined_rom_loaded(log, path, data, cdtv):
    """Check the named file, loaded main bank and runtime extension mapping."""
    bank_size = 512 * 1024
    main_crc = zlib.crc32(data[bank_size:])
    # CDTV maps the entire 1 MiB image across F0 through FF. Other profiles
    # map only the first 512 KiB at E0 and load the second half at F8.
    address = '00F00000' if cdtv else '00E00000'
    size = 1024 if cdtv else 512
    ext_crc = zlib.crc32(data if cdtv else data[:bank_size])
    mapping = rf'^{address}\s+{size}K/1 =\s+{size}K Extended Kickstart ROM \({ext_crc:08x}\)$'
    return (f"Unknown ROM '{path}' loaded" in log
            and f'UAE: KS ROM {main_crc:08x} ({bank_size} bytes)' in log
            and re.search(mapping, log, re.M | re.I) is not None)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('profile', choices=PROFILES)
    parser.add_argument('--rom', required=True, type=Path, help='Main bank, or combined 1 MiB ROM')
    parser.add_argument('--ext', type=Path, help='Explicit extension bank for a split ROM')
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--disk', type=Path, help='Optional directory boot disk (writable guest test filesystem)')
    parser.add_argument('--floppy', type=Path, help='Optional bootable ADF; copied for this run')
    parser.add_argument('--floppy-swap', type=Path, help='Replacement DF0 image for a guest-requested disk swap')
    parser.add_argument('--hardfile', type=Path, help='Native-controller RDB HDF; copied for this run')
    parser.add_argument('--extra-hardfile', action='append', default=[], help='Additional native disk CONTROLLER=PATH, e.g. scsi2=/path/disk.hdf')
    parser.add_argument('--emulator', type=Path, default=Path('/usr/bin/fs-uae'), help='Explicit emulator binary')
    parser.add_argument('--serial-results', action='store_true', help='Read suite results from native serial output')
    parser.add_argument('--controller', default='ide0', help='FS-UAE native disk controller, e.g. ide0 or scsi0')
    parser.add_argument('--cd', type=Path, help='Native model CD image, with no directory drive')
    parser.add_argument('--cd-swap', type=Path, help='Replacement disc available in the emulator media menu')
    parser.add_argument('--capture-audio', action='store_true', help='Capture OpenAL PCM through its wave backend')
    parser.add_argument('--manual-disc-change', action='store_true', help='Only process input-keys.txt; do not schedule media menu actions')
    parser.add_argument('--seconds', type=int, default=60)
    parser.add_argument('--warm-reset', action='store_true')
    parser.add_argument('--reset-count', type=int, default=0)
    parser.add_argument('--storage-test', action='store_true', help='Enable opt-in volatile-cache/fault fixture in the test emulator')
    parser.add_argument('--dma-test', action='store_true', help='Enable post-256-byte active DMA faults in the test emulator')
    parser.add_argument('--irq-test', action='store_true', help='Enable native controller IRQ-wire suppress/delay tests')
    parser.add_argument('--stress-test', action='store_true', help='Enable slow status publication with independent shared PORTS storms')
    parser.add_argument('--powercut', action='store_true', help='Kill emulator after guest STORAGE_POWERCUT_READY marker')
    parser.add_argument('--powercut-marker', default='STORAGE_POWERCUT_READY', help='Exact serial line acknowledging a crash checkpoint')
    args = parser.parse_args()
    if sum(bool(v) for v in (args.disk, args.floppy, args.hardfile, args.cd)) > 1:
        parser.error('Choose one boot transport per test')
    if args.floppy_swap and not args.floppy:
        parser.error('--floppy-swap requires --floppy')
    rom, out = args.rom.resolve(), args.output.resolve()
    combined = args.ext is None
    bank_size = 512 * 1024
    boot_media = media_identity(args.cd) if args.cd else None
    replacement_media = media_identity(args.cd_swap) if args.cd_swap else None
    inputs = [(rom, 2 * bank_size if combined else bank_size)]
    if not combined:
        inputs.append((args.ext.resolve(), bank_size))
    rom_data = []
    for path, size in inputs:
        if not path.is_file():
            parser.error(f'Explicit ROM input is missing: {path}')
        data = path.read_bytes()
        if len(data) != size:
            parser.error(f'Expected an explicit {size // 1024} KiB ROM input: {path}')
        rom_data.append(data)
    out.mkdir(parents=True, exist_ok=False)
    # Freeze the exact banks before launching; a concurrent build must not
    # change the input or make end-of-run hashes describe a different ROM.
    if combined:
        bank_inputs = {'combined': str(rom)}
        ext_data, main_data = rom_data[0][:bank_size], rom_data[0][bank_size:]
        rom = out / 'input-kickstart.rom'
        rom.write_bytes(rom_data[0])
    else:
        bank_inputs = {'main': str(rom), 'extension': str(inputs[1][0])}
        main_data, ext_data = rom_data
        rom, ext = out / 'input-main.bin', out / 'input-extension.bin'
        rom.write_bytes(main_data)
        ext.write_bytes(ext_data)
    if args.cd_swap and not args.cd:
        parser.error('--cd-swap requires --cd')
    if args.extra_hardfile and not args.hardfile:
        parser.error('--extra-hardfile requires --hardfile')
    env = os.environ.copy()
    env.update({'LIBGL_ALWAYS_SOFTWARE': '1', 'SDL_AUDIODRIVER': 'dummy', 'FS_DEBUG_FLUSH': '1', 'FS_DEBUG_FILESYS': '1'})
    env.pop('AMIGAROM_STORAGE_TEST',None)
    if args.storage_test: env['AMIGAROM_STORAGE_TEST']='1'
    env.pop('AMIGAROM_DMA_TEST',None)
    if args.dma_test: env['AMIGAROM_DMA_TEST']='1'
    env.pop('AMIGAROM_IRQ_TEST',None)
    if args.irq_test: env['AMIGAROM_IRQ_TEST']='1'
    env.pop('AMIGAROM_STRESS_TEST',None)
    if args.stress_test: env['AMIGAROM_STRESS_TEST']='1'
    if args.capture_audio:
        audio_config = out / 'alsoft.conf'
        audio_config.write_text('[general]\nchannels=stereo\nsample-type=int16\nfrequency=44100\nhrtf=false\n[wave]\nfile=' + str(out / 'audio.wav') + '\n')
        env.update({'ALSOFT_DRIVERS': 'wave', 'ALSOFT_CONF': str(audio_config)})
    read_fd, write_fd = os.pipe()
    xvfb_log = (out / 'xvfb.log').open('wb')
    xvfb = subprocess.Popen(['Xvfb', '-displayfd', str(write_fd), '-screen', '0', '1024x768x24', '-nolisten', 'tcp'], pass_fds=(write_fd,), stdout=subprocess.DEVNULL, stderr=xvfb_log)
    os.close(write_fd)
    with os.fdopen(read_fd) as stream:
        display = stream.readline().strip()
    if not display:
        xvfb.wait(timeout=5)
        xvfb_log.close()
        raise RuntimeError('Xvfb failed to start; see xvfb.log')
    env['DISPLAY'] = ':' + display
    # /wait ensures that guest serial output starts only after our collector connects.
    with socket.socket() as selector:
        selector.bind(('127.0.0.1', 0))
        port = selector.getsockname()[1]
    config = dict(PROFILES[args.profile])
    config.update({'kickstart_file': str(rom),
                   'base_dir': str(out / 'fsuae'), 'state_dir': str(out / 'state'),
                   'screenshots_output_dir': str(out), 'fullscreen': 0,
                   'window_width': 800, 'window_height': 600,
                   'initial_input_grab': 0, 'automatic_input_grab': 0,
                   'joystick_port_1': 'none', 'sound': 'off',
                   'video_sync': 'off',
                   'serial_port': f'tcp://127.0.0.1:{port}/wait'})
    if not combined:
        config['kickstart_ext_file'] = str(ext)
    disk_dir = None
    floppy_image = None
    replacement_floppy = None
    hardfile_image = None
    if args.hardfile:
        hardfile_image = out / 'native-test.hdf'
        shutil.copyfile(args.hardfile.resolve(), hardfile_image)
        config.update({'hard_drive_0': str(hardfile_image), 'hard_drive_0_controller': args.controller,
                       'hard_drive_0_type': 'rdb', 'uae_boot_rom_uae': 'automatic' if args.controller == 'uae' else 'disabled'})
    for index, spec in enumerate(args.extra_hardfile, 1):
        controller, name = spec.split('=',1)
        image = Path(name).resolve()
        destination = out / f'extra-{controller}.hdf'
        shutil.copyfile(image, destination)
        config.update({f'hard_drive_{index}':str(destination), f'hard_drive_{index}_controller':controller,
                       f'hard_drive_{index}_type':'rdb'})
    if args.cd:
        config.update({'cdrom_drive_0': str(args.cd.resolve()), 'uae_boot_rom_uae': 'disabled'})
    if args.capture_audio:
        config['sound'] = 'on'
    if args.cd_swap:
        config['cdrom_image_0'] = str(args.cd.resolve())
        config['cdrom_image_1'] = str(args.cd_swap.resolve())
    if args.floppy:
        floppy_image = out / 'test-floppy.adf'
        shutil.copyfile(args.floppy.resolve(), floppy_image)
        config['floppy_drive_0'] = str(floppy_image)
        config['writable_floppy_images'] = 1
        if args.floppy_swap:
            replacement_floppy = out / 'replacement-floppy.adf'
            shutil.copyfile(args.floppy_swap.resolve(), replacement_floppy)
            config.update(floppy_image_0=str(floppy_image), floppy_image_1=str(replacement_floppy))
    if args.disk:
        if not args.disk.is_dir():
            parser.error('Directory boot disk is missing')
        disk_dir = out / 'disk'
        shutil.copytree(args.disk.resolve(), disk_dir)
        reset_target = args.reset_count if args.reset_count > 0 else (1 if args.warm_reset else 0)
        if reset_target > 0:
            (disk_dir / 'reboot-target.txt').write_text(f'{reset_target}\n', encoding='utf-8')
            with (disk_dir / 'S/Startup-Sequence').open('a') as script:
                script.write('\nSYS:C/GuestReboot\n')
        config.update({'hard_drive_0': str(disk_dir), 'hard_drive_0_label': 'AROSTest',
                       'hard_drive_0_priority': 10})
    config_path = out / 'machine.fs-uae'
    config_path.write_text('[fs-uae]\n' + ''.join(f'{k} = {v}\n' for k, v in config.items()), encoding='utf-8')
    started = time.monotonic()
    observations = []
    controls = []
    media_stage = 0
    ejected_at = 0
    serial = None
    collector = None
    proc = None
    serial_events = []
    serial_chunks = []
    powercut_ready = threading.Event()
    powercut_performed=False
    def collect():
        partial = ''
        with (out / 'guest-serial.log').open('wb') as stream:
            while True:
                try:
                    data = serial.recv(65536)
                    if not data:
                        break
                    stream.write(data)
                    stream.flush()
                    decoded=data.decode('ascii', errors='replace')
                    serial_chunks.append(decoded)
                    partial += decoded
                    while '\n' in partial:
                        line, partial = partial.split('\n', 1)
                        if line.strip()==args.powercut_marker: powercut_ready.set()
                        if line.startswith(('AUDIO_STAGE ', 'MEDIA_STAGE ', 'PASS ', 'FAIL ', 'AMIGAROM_GUEST_TEST_')):
                            serial_events.append({'seconds':round(time.monotonic()-started,3),'line':line.strip()})
                except socket.timeout:
                    if proc.poll() is not None:
                        break
                except OSError:
                    break
    try:
        with (out / 'emulator-stdout.log').open('wb') as log:
            proc = subprocess.Popen([str(args.emulator), str(config_path), '--stdout'], env=env, stdout=log, stderr=subprocess.STDOUT)
            deadline = time.monotonic() + 60
            while time.monotonic() < deadline and proc.poll() is None:
                try:
                    serial = socket.create_connection(('127.0.0.1', port), timeout=0.2)
                    serial.settimeout(0.5)
                    break
                except OSError:
                    time.sleep(0.2)
            if serial is None:
                raise RuntimeError('Emulator serial listener unavailable; inspect emulator-stdout.log')
            collector = threading.Thread(target=collect, daemon=True)
            collector.start()
            windows = []
            for _ in range(50):
                cp = subprocess.run(['xdotool', 'search', '--onlyvisible', '--class', 'fs-uae'], env=env, capture_output=True, text=True)
                windows = cp.stdout.split()
                if windows:
                    break
                time.sleep(0.1)
            if not windows:
                raise RuntimeError('No emulator display window')
            window = windows[0]
            subprocess.run(['xdotool', 'windowfocus', window], env=env, check=True)
            observation_started=time.monotonic()
            def input_keys(keys, event):
                subprocess.run(['xdotool', 'key', '--clearmodifiers', '--delay', '180', *keys], env=env, check=True)
                time.sleep(0.5)
                controls.append({'seconds':round(time.monotonic()-started,2), 'event':event, 'keys':keys})
                subprocess.run(['import','-display',env['DISPLAY'],'-window',window,str(out / f'control-{len(controls):02d}.png')],check=True)
            # Capture at ~5s, half-time and end; the shell process remains interruptible.
            checkpoints = sorted({min(5, args.seconds), args.seconds // 2, args.seconds})
            for elapsed in checkpoints:
                while time.monotonic() - observation_started < elapsed and proc.poll() is None:
                    if args.powercut and powercut_ready.is_set():
                        screenshot=out/'before-powercut.png'
                        subprocess.run(['import','-display',env['DISPLAY'],'-window',window,str(screenshot)],check=True)
                        observations.append({'event':'guest acknowledged crash checkpoint: '+args.powercut_marker,'screenshot':screenshot.name,'sha256':digest(screenshot)})
                        proc.kill();proc.wait(timeout=5)
                        powercut_performed=True
                        break
                    if (args.cd_swap or args.floppy_swap) and not args.manual_disc_change:
                        current_serial = ''.join(serial_chunks)
                        now = time.monotonic() - started
                        if media_stage == 0 and now >= 20 and 'MEDIA_STAGE wait_eject' in current_serial:
                            input_keys(['F12'] + ['Down'] * 7 + ['Return','Up','Return'],
                                       'eject DF0' if args.floppy_swap else 'eject CD0')
                            ejected_at = time.monotonic() - started
                            media_stage = 1
                        elif media_stage == 1 and now > ejected_at + 5 and 'MEDIA_STAGE wait_insert_B' in current_serial:
                            input_keys(['F12','Return','Down','Down','Return'],
                                       'insert disk B in DF0' if args.floppy_swap else 'insert disc B')
                            media_stage = 2
                        elif args.cd_swap and media_stage == 2 and 'MEDIA_STAGE wait_eject_B' in current_serial:
                            input_keys(['F12','Return','Up','Up','Return'], 'eject disc B')
                            ejected_at = time.monotonic() - started
                            media_stage = 3
                        elif (args.cd_swap and media_stage == 3 and now > ejected_at + 5
                              and 'MEDIA_STAGE wait_reinsert_A' in current_serial):
                            input_keys(['F12','Return','Down','Return'], 'reinsert disc A')
                            media_stage = 4
                    key_file = out / 'input-keys.txt'
                    if key_file.exists():
                        keys = key_file.read_text().split()
                        key_file.unlink()
                        if not all(k.replace('_','').replace('+','').isalnum() for k in keys):
                            raise ValueError('Invalid emulator input key')
                        input_keys(keys, 'manual input')
                    time.sleep(0.02 if args.powercut else 0.2)
                if powercut_performed: break
                if proc.poll() is not None:
                    raise RuntimeError('Emulator exited before observation checkpoints')
                screenshot = out / f'frame-{elapsed:03d}s.png'
                subprocess.run(['import', '-display', env['DISPLAY'], '-window', window, str(screenshot)], check=True)
                observations.append({'seconds_since_launch': round(time.monotonic() - started, 2), 'screenshot': screenshot.name, 'sha256': digest(screenshot)})
            if args.warm_reset:
                screenshot = out / 'after-warm-reset.png'
                subprocess.run(['import', '-display', env['DISPLAY'], '-window', window, str(screenshot)], check=True)
                observations.append({'event': 'GuestReboot invokes Exec ColdReboot once; verify two startup markers', 'screenshot': screenshot.name, 'sha256': digest(screenshot)})
            if not powercut_performed:
                subprocess.run(['xdotool', 'key', '--clearmodifiers', 'alt+F4'], env=env, check=True)
            try:
                proc.wait(timeout=8)
            except subprocess.TimeoutExpired:
                proc.terminate()
                proc.wait(timeout=5)
        result = {'profile': args.profile, 'config': config, 'bank_inputs': bank_inputs,
                  'rom_sha256': hashlib.sha256(main_data).hexdigest(), 'ext_sha256': hashlib.sha256(ext_data).hexdigest(),
                  'emulator_version': subprocess.check_output([str(args.emulator), '--version'], text=True).strip(),
                  'emulator_binary':str(args.emulator.resolve()), 'emulator_sha256':digest(args.emulator.resolve()),
                  'duration_seconds': round(time.monotonic() - started, 2), 'exit_code': proc.returncode,
                  'observations': observations, 'verdict': 'execution-recorded; requires guest-output and screenshot review'}
        result['storage_test_enabled']=args.storage_test
        result['dma_test_enabled']=args.dma_test
        result['irq_test_enabled']=args.irq_test
        result['stress_test_enabled']=args.stress_test
        result['simulated_powercut']=powercut_performed
        if args.powercut: result['powercut_marker']=args.powercut_marker
        emulator_log = (out / 'emulator-stdout.log').read_text(errors='replace')
        result['rom_crc32'] = f'{zlib.crc32(main_data):08x}'
        result['ext_crc32'] = f'{zlib.crc32(ext_data):08x}'
        if combined:
            result['combined_rom_sha256'] = digest(rom)
            result['explicit_rom_load_verified'] = combined_rom_loaded(
                emulator_log, rom, rom_data[0], args.profile.startswith('cdtv'))
        else:
            result['explicit_rom_load_verified'] = (str(rom) in emulator_log and str(ext) in emulator_log
                and result['rom_crc32'] in emulator_log.lower() and result['ext_crc32'] in emulator_log.lower())
        result['effective_cpu_log'] = [line for line in emulator_log.splitlines() if 'CPU=' in line]
        cards, banks = parse_emulator_memory_banks(emulator_log)
        result['actual_autoconfig_cards'] = cards
        result['actual_memory_banks'] = banks
        if disk_dir:
            guest_result = disk_dir / 'smoke-results.txt'
            guest_text = guest_result.read_text(errors='replace') if guest_result.exists() else ''
            result['guest_checks_passed'] = sum(line.startswith('PASS ') for line in guest_text.splitlines())
            result['guest_checks_failed'] = sum(line.startswith('FAIL ') for line in guest_text.splitlines())
            result['guest_smoke_pass'] = 'AMIGAROM_GUEST_TEST_PASS' in guest_text and not result['guest_checks_failed']
            count_path = disk_dir / 'boot-count.txt'
            result['startup_sequence_executions'] = count_path.read_text(errors='replace').count('AMIGAROM_BOOT') if count_path.exists() else 0
            cpu_accel_path = disk_dir / 'cpu-accel-results.txt'
            if cpu_accel_path.exists():
                cpu_text = cpu_accel_path.read_text(errors='replace')
                result['cpu_accel_checks_passed'] = sum(line.startswith('PASS ') for line in cpu_text.splitlines())
                result['cpu_accel_checks_failed'] = sum(line.startswith('FAIL ') for line in cpu_text.splitlines())
                result['cpu_accel_pass'] = 'AMIGAROM_CPU_ACCEL_PASS' in cpu_text and not result['cpu_accel_checks_failed']
                result['cpu_accel_info'] = [line for line in cpu_text.splitlines() if line.startswith(('INFO ', 'MEM '))]
        if floppy_image:
            extracted = out / 'floppy-extracted'
            extracted.mkdir()
            with (out / 'unadf.log').open('wb') as log:
                subprocess.run(['unadf', str(floppy_image), '-d', str(extracted)], stdout=log, stderr=subprocess.STDOUT, check=True)
            guest_result = extracted / 'smoke-results.txt'
            guest_text = guest_result.read_text(errors='replace') if guest_result.exists() else ''
            result['guest_checks_passed'] = sum(line.startswith('PASS ') for line in guest_text.splitlines())
            result['guest_checks_failed'] = sum(line.startswith('FAIL ') for line in guest_text.splitlines())
            result['guest_smoke_pass'] = 'AMIGAROM_GUEST_TEST_PASS' in guest_text and not result['guest_checks_failed']
            result['floppy_output_sha256'] = digest(floppy_image)
            result['floppy_input_sha256'] = digest(args.floppy.resolve())
            if replacement_floppy:
                result['replacement_floppy_input_sha256'] = digest(args.floppy_swap.resolve())
                result['replacement_floppy_output_sha256'] = digest(replacement_floppy)
        if hardfile_image:
            extracted = out / 'partition-extracted'
            extracted.mkdir()
            partition = out / 'partition.ofs'
            with hardfile_image.open('rb') as stream:
                stream.seek(65536)
                partition.write_bytes(stream.read())
            with (out / 'unadf.log').open('wb') as log:
                subprocess.run(['unadf', str(partition), '-d', str(extracted)], stdout=log, stderr=subprocess.STDOUT, check=True)
            guest_result = extracted / 'smoke-results.txt'
            guest_text = guest_result.read_text(errors='replace') if guest_result.exists() else ''
            result['guest_checks_passed'] = sum(line.startswith('PASS ') for line in guest_text.splitlines())
            result['guest_checks_failed'] = sum(line.startswith('FAIL ') for line in guest_text.splitlines())
            result['guest_smoke_pass'] = 'AMIGAROM_GUEST_TEST_PASS' in guest_text and not result['guest_checks_failed']
            result['hardfile_input_sha256'] = digest(args.hardfile.resolve())
            result['hardfile_output_sha256'] = digest(hardfile_image)
            result['native_controller'] = args.controller
            result['extra_hardfiles'] = []
            for spec in args.extra_hardfile:
                controller, name = spec.split('=',1)
                result['extra_hardfiles'].append({'controller':controller,'input_sha256':digest(Path(name)),
                    'output_sha256':digest(out / f'extra-{controller}.hdf')})
        if args.cd or args.serial_results:
            if serial:
                serial.close()
                collector.join(timeout=2)
            guest_text = (out / 'guest-serial.log').read_text(errors='replace')
            result['guest_checks_passed'] = sum(line.startswith('PASS ') for line in guest_text.splitlines())
            result['guest_checks_failed'] = sum(line.startswith('FAIL ') for line in guest_text.splitlines())
            result['guest_smoke_pass'] = 'AMIGAROM_GUEST_TEST_PASS' in guest_text and not result['guest_checks_failed']
            if args.cd:
                result['cd_image_sha256'] = digest(args.cd.resolve())
                assert media_identity(args.cd) == boot_media, 'Boot disc files changed during test'
                result['boot_media'] = boot_media
        if args.cd_swap:
            assert media_identity(args.cd_swap) == replacement_media, 'Replacement disc files changed during test'
            result['replacement_media'] = replacement_media
            result['replacement_cd_sha256'] = digest(args.cd_swap.resolve())
            result['disc_change_events'] = [line for line in emulator_log.splitlines() if 'CD-ROM: eject' in line or 'CD-ROM: insert' in line]
        if args.cd_swap or args.floppy_swap:
            result['input_controls'] = controls
        if args.capture_audio and (out / 'audio.wav').exists():
            result['audio_capture_sha256'] = digest(out / 'audio.wav')
            result['serial_events'] = serial_events
        (out / 'run.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
        print(json.dumps({k: result[k] for k in ('profile', 'duration_seconds', 'exit_code', 'verdict')}, indent=2), flush=True)
    finally:
        if proc and proc.poll() is None:
            proc.terminate()
            try: proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill();proc.wait(timeout=5)
        if serial:
            serial.close()
        if collector:
            collector.join(timeout=2)
        xvfb.terminate()
        xvfb.wait(timeout=5)
        xvfb_log.close()


if __name__ == '__main__':
    main()
