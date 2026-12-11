"""Capture game and demo checkpoints in an isolated FS-UAE display."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time
import zlib

from emulator_smoke import digest, media_identity


def verified_rom(log, rom, data, extension=None, cdtv=False):
    bank_size = 512 * 1024
    if len(data) == 2 * bank_size:
        extension = data if cdtv else data[:bank_size]
        data = data[bank_size:]
    crcs = [f'{zlib.crc32(data):08x}']
    if len(data) == bank_size // 2:
        crcs.append(f'{zlib.crc32(data * 2):08x}')
    main = rf'^00F80000\s+.*\bKickstart ROM \((?:{"|".join(crcs)})\)$'
    if not re.search(main, log, re.M | re.I) or f'read_rom_name {rom}' not in log:
        return False
    if extension:
        address = '00F00000' if cdtv else '00E00000'
        ext_crc = zlib.crc32(extension)
        mapped = rf'^{address}\s+.*Extended Kickstart ROM \({ext_crc:08x}\)$'
        return bool(re.search(mapped, log, re.M | re.I))
    return True


def run_case(case, output, emulator, work):
    output.mkdir(parents=True)
    rom = Path(case['rom'])
    rom_bytes = rom.read_bytes()
    config = {
        'base_dir': output / 'fsuae',
        'state_dir': output / 'state',
        'kickstart_file': rom,
        'fullscreen': 0,
        'window_width': 640,
        'window_height': 512,
        'initial_input_grab': 0,
        'automatic_input_grab': 0,
        'video_sync': 'off',
        'sound': 'on',
        'joystick_port_1': 'keyboard',
        'writable_floppy_images': 0,
        'uae_floppy_speed': 100,
        'uae_cycle_exact': 'true',
    } | case['config']
    debugger = any(isinstance(event, dict) and 'debugger' in event for _, event in case['events'])
    if debugger:
        config['console_debugger'] = 1
    media = []
    for index, source in enumerate(map(Path, case.get('floppies', []))):
        config[f'floppy_drive_{index}'] = source
        media.append((source, digest(source)))
    if 'floppy_swap' in case:
        for index, source in enumerate(map(Path, case['floppy_swap'])):
            config[f'floppy_image_{index}'] = source
            media.append((source, digest(source)))
    if 'disk' in case:
        disk = Path(case['disk'])
        media.extend((file, digest(file)) for file in sorted(disk.rglob('*')) if file.is_file())
        work_disk = work / 'disk'
        shutil.copytree(disk, work_disk)
        config.update(hard_drive_0=work_disk, hard_drive_0_label='TEST', hard_drive_0_priority=10)
    if 'cd' in case:
        cd = Path(case['cd'])
        config['cdrom_drive_0'] = cd
        media.extend((Path(item['path']), item['sha256']) for item in media_identity(cd))
    ext_id = None
    if 'kickstart_ext_file' in config:
        ext = Path(config['kickstart_ext_file'])
        ext_id = digest(ext)
    config_file = output / 'machine.fs-uae'
    config_file.write_text('[fs-uae]\n' + ''.join(f'{key} = {value}\n' for key, value in config.items()))
    wave_setup = output / 'alsoft.conf'
    wave_setup.write_text(f'[general]\nchannels=stereo\nsample-type=int16\n[wave]\nfile={output / "audio.wav"}\n')
    env = os.environ | {'LIBGL_ALWAYS_SOFTWARE': '1', 'FS_DEBUG_FLUSH': '1', 'ALSOFT_DRIVERS': 'wave',
                        'ALSOFT_CONF': str(wave_setup), 'SDL_AUDIODRIVER': 'dummy'}
    read_fd, write_fd = os.pipe()
    with (output / 'xvfb.log').open('wb') as xvfb_log:
        xvfb = subprocess.Popen(['Xvfb', '-displayfd', str(write_fd), '-screen', '0',
                                 '800x600x24', '-nolisten', 'tcp'],
                                pass_fds=(write_fd,), stdout=subprocess.DEVNULL, stderr=xvfb_log)
        os.close(write_fd)
        try:
            with os.fdopen(read_fd) as stream:
                display = stream.readline().strip()
            if not display:
                raise RuntimeError('Xvfb could not assign a display')
            env['DISPLAY'] = ':' + display
            with (output / 'emulator.log').open('wb') as log:
                emulator_proc = subprocess.Popen([str(emulator), str(config_file), '--stdout'], env=env,
                                                 stdin=subprocess.PIPE if debugger else None,
                                                 stdout=log, stderr=subprocess.STDOUT)
                try:
                    window = subprocess.check_output(['xdotool', 'search', '--sync', '--onlyvisible',
                                                      '--name', 'FS-UAE'], env=env, text=True, timeout=15)
                    window = window.splitlines()[0]
                    subprocess.run(['xdotool', 'windowfocus', window, 'mousemove', '799', '599'],
                                   env=env, check=True, timeout=5)
                    start = time.monotonic()
                    frames = []
                    for second, event in sorted(case['events'], key=lambda item: item[0]):
                        time.sleep(max(0, start + second - time.monotonic()))
                        if emulator_proc.poll() is not None:
                            raise RuntimeError('FS-UAE exited during capture')
                        if isinstance(event, list):
                            keys = [window if arg == '{window}' else arg for arg in event]
                            subprocess.run(['xdotool', *keys], env=env, check=True, timeout=10)
                        elif isinstance(event, dict):
                            commands = event['debugger']
                            transcript = '\n'.join([*commands, 'g', ''])
                            subprocess.run(['xdotool', 'key', 'alt+d'], env=env, check=True, timeout=5)
                            emulator_proc.stdin.write(transcript.encode('ascii'))
                            emulator_proc.stdin.flush()
                        else:
                            frame = output / f'{second:05.1f}-{event}.png'
                            subprocess.run(['import', '-window', window, str(frame)], env=env,
                                           check=True, timeout=10)
                            frames.append({'file': frame.name, 'sha256': digest(frame)})
                    subprocess.run(['xdotool', 'key', 'alt+F4'], env=env, check=True, timeout=5)
                    emulator_proc.wait(timeout=8)
                finally:
                    if emulator_proc.poll() is None:
                        emulator_proc.terminate()
                        emulator_proc.wait(timeout=8)
        finally:
            xvfb.terminate()
            xvfb.wait(timeout=8)
    log = (output / 'emulator.log').read_text(errors='replace')
    loaded = verified_rom(log, rom, rom_bytes, ext.read_bytes() if ext_id else None,
                          config['amiga_model'] == 'CDTV')
    assert digest(rom) == hashlib.sha256(rom_bytes).hexdigest()
    assert all(digest(path) == sha for path, sha in media)
    run = dict(case=case, rom_sha256=digest(rom), extension_sha256=ext_id, explicit_rom_loaded=loaded,
               media_sha256={str(path): sha for path, sha in media}, frames=frames,
               emulator=str(emulator), emulator_sha256=digest(emulator), exit_code=emulator_proc.returncode,
               log_sha256=digest(output / 'emulator.log'),
               cpu=[line for line in log.splitlines() if 'CPU=' in line],
               alerts=re.findall(r'^.*(?:Software Failure|Bus Error|Illegal instruction).*$', log, re.M | re.I)[:12])
    audio = output / 'audio.wav'
    if audio.is_file():
        run['audio_sha256'] = digest(audio)
    (output / 'run.json').write_text(json.dumps(run, indent=2) + '\n')
    print(json.dumps(dict(run=output.name, emulator_exit=emulator_proc.returncode, loaded=loaded)), flush=True)
    if not loaded or emulator_proc.returncode:
        raise SystemExit(1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('plan', type=Path)
    parser.add_argument('case')
    parser.add_argument('output', type=Path)
    parser.add_argument('--emulator', type=Path, default=Path('/usr/bin/fs-uae'))
    args = parser.parse_args()
    case = json.loads(args.plan.read_text(encoding='utf-8'))[args.case]
    with tempfile.TemporaryDirectory(prefix='amigarom-titles-') as work:
        run_case(case, args.output.resolve(), args.emulator.resolve(), Path(work))


if __name__ == '__main__':
    main()
