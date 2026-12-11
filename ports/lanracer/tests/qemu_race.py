"""Run a complete LAN Racer race across two native PPC64 AROS guests."""

import argparse
from contextlib import ExitStack
import ipaddress
import json
from pathlib import Path
import re
import socket
import struct
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'stuntcarracer/tests'))
from tcp_ppc64_qemu import ADDRESSES, MACS, Guest, prepare, sha

FRAME = 24
PORT = 17765
SIGNATURE = b'LNR\x01'
RESULT = re.compile(rb'LANRACE_COMPLETE role=(HOST|GUEST) ticks=(\d+) finish=(\d+),(\d+) '
                    rb'distance=(\d+),(\d+) gates=(\d+),(\d+) winner=(\w+) digest=([0-9a-f]{8})')


class Monitor:
    def __init__(self, path, lifetime):
        client = lifetime.enter_context(socket.socket(socket.AF_UNIX))
        client.settimeout(5)
        client.connect(str(path))
        self.io = lifetime.enter_context(client.makefile('rwb'))
        if 'QMP' not in json.loads(self.io.readline()):
            raise RuntimeError('Missing QEMU monitor greeting')
        self.call('qmp_capabilities')

    def call(self, name, **arguments):
        self.io.write(json.dumps({'execute': name, 'arguments': arguments}).encode() + b'\n')
        self.io.flush()
        while line := self.io.readline():
            response = json.loads(line)
            if 'error' in response:
                raise RuntimeError(response['error'])
            if 'return' in response:
                return
        raise RuntimeError('QEMU monitor disconnected')

    def keys(self, keys):
        for key in keys:
            self.call('human-monitor-command', **{'command-line': 'sendkey ' + key + ' 60'})
            time.sleep(0.12)

    def capture(self, directory, name):
        ppm = directory / (name + '.ppm')
        self.call('screendump', filename=str(ppm))
        with ppm.open('rb') as source, (directory / (name + '.png')).open('wb') as output:
            subprocess.run(['pnmtopng'], stdin=source, stdout=output, check=True)


def packet_streams(path, port):
    data = path.read_bytes()
    order = {b'\xd4\xc3\xb2\xa1': '<', b'\xa1\xb2\xc3\xd4': '>'}.get(data[:4])
    if not order or len(data) < 24 or struct.unpack_from(order + 'I', data, 20)[0] != 1:
        raise RuntimeError('Expected an Ethernet packet capture')
    host_ip, guest_ip = (ipaddress.IPv4Address(a).packed for a in ADDRESSES)
    host_mac, guest_mac = (bytes.fromhex(m.replace(':', '')) for m in MACS)
    connections = {}
    position = 24
    while position < len(data):
        if len(data) - position < 16:
            raise RuntimeError('Truncated packet capture record')
        _, _, size, _ = struct.unpack_from(order + 'IIII', data, position)
        frame = data[position + 16:position + 16 + size]
        position += 16 + size
        if len(frame) != size:
            raise RuntimeError('Truncated Ethernet packet')
        ip = frame[14:]
        if frame[12:14] != b'\x08\x00' or len(ip) < 20 or ip[9] != 6:
            continue
        ip_end = struct.unpack_from('!H', ip, 2)[0]
        tcp = ip[(ip[0] & 15) * 4:ip_end]
        if len(tcp) < 20 or ip_end > len(ip):
            continue
        source, destination, sequence = struct.unpack_from('!HHI', tcp)
        if ip[12:20] == host_ip + guest_ip and source == port and frame[:12] == guest_mac + host_mac:
            direction, client_port = 'host', destination
        elif ip[12:20] == guest_ip + host_ip and destination == port and frame[:12] == host_mac + guest_mac:
            direction, client_port = 'guest', source
        else:
            continue
        source_sequences, segments = connections.setdefault(client_port, ({}, {'host': {}, 'guest': {}}))
        if tcp[13] & 2:
            source_sequences.setdefault(direction, sequence)
        payload = tcp[(tcp[12] >> 4) * 4:]
        if payload:
            if direction not in source_sequences:
                raise RuntimeError(f'Capture is missing the {direction} TCP handshake')
            offset = (sequence - source_sequences[direction] - 1) & 0xffffffff
            if offset + len(payload) > FRAME * 902:
                raise RuntimeError('TCP sequence outside the race stream')
            for i, value in enumerate(payload, offset):
                if segments[direction].setdefault(i, value) != value:
                    raise RuntimeError('Conflicting TCP retransmission data')
    streams = []
    for _, segments in connections.values():
        if not any(segments.values()):
            continue
        for direction, payload in segments.items():
            if not payload or len(payload) != max(payload) + 1:
                raise RuntimeError(f'Capture is missing {direction} stream bytes')
        streams.append({side: bytes(payload[i] for i in range(len(payload))) for side, payload in segments.items()})
    return streams


def check_race(streams, result, keyboard):
    ticks, red, blue = map(int, result[1:4])
    if not (1 <= red <= ticks and 1 <= blue <= ticks and max(red, blue) == ticks):
        raise RuntimeError('Both drivers must complete the course')
    if result[4:8] != (b'9500', b'9500', b'8', b'8'):
        raise RuntimeError('A driver skipped part of the course')
    winner = b'RED' if red < blue else b'BLUE' if blue < red else b'TIE'
    if winner != result[8]:
        raise RuntimeError('Winner does not match the finish times')
    records = {}
    for direction, stream in streams.items():
        if len(stream) != (ticks + 2) * FRAME:
            raise RuntimeError(f'Unexpected {direction} message count')
        records[direction] = [stream[i:i + FRAME] for i in range(0, len(stream), FRAME)]
    digest = 2166136261
    for tick, (host, guest) in enumerate(zip(records['host'], records['guest'])):
        if tick == 0:
            expected = (1, 2, 0)
        elif tick == ticks + 1:
            expected = (6, 5, ticks)
        else:
            expected = (4, 3, tick)
            if host[23] != guest[22]:
                raise RuntimeError(f'Host state did not incorporate guest input at tick {tick}')
            for byte in host:
                digest = ((digest ^ byte) * 16777619) & 0xffffffff
        if (host[:4], guest[:4]) != (SIGNATURE, SIGNATURE) or (host[4], guest[4],
            int.from_bytes(host[6:8]), int.from_bytes(guest[6:8])) != (*expected, expected[2]):
            raise RuntimeError(f'Invalid frame sequence at message {tick}')
    final = records['host'][-2]
    if struct.unpack_from('!HHHH', final, 8) != (9500, 9500, red, blue) or final[20:22] != b'\x08\x08':
        raise RuntimeError('Wire finish differs from the serial logs')
    if f'{digest:08x}'.encode() != result[9]:
        raise RuntimeError('Wire race digest differs from the serial logs')
    if keyboard:
        red_input = {frame[22] for frame in records['host'][1:-1]}
        blue_input = {frame[22] for frame in records['guest'][1:-1]}
        if 5 not in red_input or not {1, 2, 9}.issubset(blue_input):
            raise RuntimeError('AROS throttle, brake and lane inputs were not all observed')
    return {'ticks': ticks, 'finish_ticks': [red, blue], 'winner': winner.decode(),
            'digest': result[9].decode(), 'messages_each_direction': ticks + 2}


def launch_menu_race(server, client, host_monitor, guest_monitor, command, port):
    for guest in (server, client):
        guest.wait(b'Race menu: ready', guest.send(command))
    host_monitor.capture(server.directory, 'menu')
    host_monitor.keys(('down', 'ret'))
    server.wait(b'TCP menu: host setup')
    address = tuple('dot' if ch == '.' else ch for ch in ADDRESSES[0])
    port_keys = ('tab', 'delete', *str(port))
    host_monitor.keys(('delete', *address, *port_keys))
    host_monitor.capture(server.directory, 'host-setup')
    host_monitor.keys(('ret',))
    server.wait(b'LANRACE_READY')
    # Cancel once before connecting. The same address and port must be usable again.
    host_monitor.keys(('esc',))
    server.wait(b'TCP menu: race cancelled')
    after = server.log.stat().st_size
    host_monitor.keys(('ret',))
    server.wait(b'LANRACE_READY', after)
    guest_monitor.keys(('down', 'down', 'ret'))
    client.wait(b'TCP menu: join setup')
    guest_monitor.keys(('ret',))
    client.wait(b'TCP menu: invalid endpoint')
    guest_monitor.keys((*address, *port_keys))
    guest_monitor.capture(client.directory, 'join-setup')
    guest_monitor.keys(('ret',))
    client.wait(f'TCP menu: start join {ADDRESSES[0]} {port}'.encode())


def drive_window_race(server, client, host_monitor, guest_monitor, mesa, after, suffix):
    if mesa:
        for guest, start in zip((server, client), after):
            guest.wait(b'SWITCHYARD_VIEW 3D', start, timeout=5)
        if not suffix:
            host_monitor.capture(server.directory, 'starting-grid')
            guest_monitor.capture(client.directory, 'starting-grid')
    host_monitor.keys(('w', '2'))
    guest_monitor.keys(('w', '1'))
    if mesa:
        if not suffix:
            start = server.log.stat().st_size
            host_monitor.keys(('v',))
            server.wait(b'SWITCHYARD_VIEW OVERHEAD', start, timeout=5)
            host_monitor.capture(server.directory, 'overhead')
            start = server.log.stat().st_size
            host_monitor.keys(('v',))
            server.wait(b'SWITCHYARD_VIEW 3D', start, timeout=5)
    input_delay = 2.0 if mesa else 0.8
    time.sleep(input_delay)
    guest_monitor.keys(('s',))
    time.sleep(input_delay)
    guest_monitor.keys(('w', '3'))
    time.sleep(1)
    for guest, monitor in zip((server, client), (host_monitor, guest_monitor)):
        monitor.capture(guest.directory, 'racing' + suffix)
    if mesa and not suffix:
        time.sleep(2.2)
        for guest, monitor in zip((server, client), (host_monitor, guest_monitor)):
            monitor.capture(guest.directory, 'mid-race')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ('source', 'build', 'sdk', 'firmware', 'kernel-inputs', 'probe', 'output'):
        parser.add_argument('--' + argument, type=lambda value: Path(value).resolve(), required=True)
    parser.add_argument('--keyboard', action='store_true')
    parser.add_argument('--scr-game', action='store_true', help='launch through scr-game-aros TCP')
    parser.add_argument('--menu', action='store_true', help='start scr-game-aros without arguments and use its menu')
    parser.add_argument('--rematch', action='store_true', help='start a second menu race using the same TCP port')
    parser.add_argument('--cybergraphics', type=lambda value: Path(value).resolve(),
                        help='enable real AROS windows and USB key injection with this library')
    parser.add_argument('--mesa-system', type=lambda value: Path(value).resolve(),
                        help='stage OpenGL runtime files from the MACPPC kit system directory')
    args = parser.parse_args()
    if args.cybergraphics and not (args.scr_game and args.keyboard):
        parser.error('--cybergraphics requires --scr-game and --keyboard')
    if args.menu and not args.cybergraphics:
        parser.error('--menu requires --cybergraphics')
    if args.rematch and not args.menu:
        parser.error('--rematch requires --menu')
    if args.mesa_system and not args.cybergraphics:
        parser.error('--mesa-system requires --cybergraphics')
    port = PORT + 1 if args.menu else PORT
    args.output.mkdir()
    program = 'scr-game-aros' if args.scr_game else 'lanracer'
    libraries = (args.cybergraphics,) if args.cybergraphics else ()
    mesa_files = ()
    if args.mesa_system:
        library_names = ('gl', 'mesa3dgl26-0', 'gallium', 'asl', 'icon', 'workbench', 'diskfont',
                         'gadtools', 'datatypes', 'z1', 'mathffp', 'mathieeedoubbas',
                         'mathieeedoubtrans', 'mathieeesingbas')
        paths = [f'Libs/{name}.library' for name in library_names]
        paths += ['Devs/Drivers/gallium.hidd', 'Devs/Drivers/softpipe.hidd', 'Prefs/Env-Archive/SYS/GL.default']
        mesa_files = tuple((args.mesa_system / path, path) for path in paths)
    for role, address in zip(('server', 'client'), ADDRESSES):
        prepare(args, role, address, program, libraries, mesa_files)
    with tempfile.TemporaryDirectory(prefix='lanracer-qemu-') as sockets, ExitStack() as lifetime:
        first, second = Path(sockets) / 's', Path(sockets) / 'c'
        monitors = [Path(sockets) / path for path in ('server.qmp', 'client.qmp')]
        def options(index):
            if not args.cybergraphics:
                return ()
            return ('-g', '800x600x32', '-device', 'usb-kbd', '-device', 'usb-mouse',
                    '-qmp', f'unix:{monitors[index]},server=on,wait=off')
        server = Guest(args, 'server', MACS[0], first, second, lifetime, options(0))
        client = Guest(args, 'client', MACS[1], second, first, lifetime, options(1))
        for guest, address in zip((server, client), ADDRESSES):
            guest.wait(b'1> ')
            for assignment in ('RAM:C/Assign LIBS: RAM:Libs', 'RAM:C/Assign T: RAM:'):
                guest.wait(b'1> ', guest.send(assignment))
            if args.mesa_system:
                for assignment in ('RAM:C/Assign ENV: RAM:Prefs/Env-Archive',
                                   'RAM:C/Assign LIBS: RAM:Devs/Drivers ADD'):
                    guest.wait(b'1> ', guest.send(assignment))
            guest.send('Run RAM:TCPIP/C/AROSTCP')
            guest.wait(b'eth0 is now online.')
            guest.wait(address.encode(), guest.send('RAM:C/ifconfig -a'))
        mode = '' if args.keyboard else ' AUTO'
        command = 'RAM:C/' + program + (' TCP' if args.scr_game and not args.menu else '')
        if args.scr_game and not args.cybergraphics:
            mode += ' CONSOLE'
        if args.cybergraphics:
            host_monitor, guest_monitor = (Monitor(path, lifetime) for path in monitors)
        if args.menu:
            launch_menu_race(server, client, host_monitor, guest_monitor, command, port)
        else:
            server.wait(b'LANRACE_READY', server.send(f'{command} host {ADDRESSES[0]} {port}{mode}'))
            client.send(f'{command} join {ADDRESSES[0]} {port}{mode}')
        if args.cybergraphics:
            after = (0, 0)
            pairs = ((server, host_monitor), (client, guest_monitor))
            for suffix in ('', '-rematch') if args.rematch else ('',):
                if suffix:
                    after = tuple(guest.log.stat().st_size for guest, _ in pairs)
                    host_monitor.keys(('ret', 'ret'))
                    server.wait(b'LANRACE_READY', after[0], timeout=10)
                    guest_monitor.keys(('ret', 'ret'))
                for (guest, _), start in zip(pairs, after):
                    guest.wait(b'LANRACE_START', start)
                drive_window_race(server, client, host_monitor, guest_monitor, args.mesa_system, after, suffix)
                for (guest, monitor), start in zip(pairs, after):
                    # Softpipe renders the larger native viewport in software under QEMU.
                    # Two TCG guests also run Mesa's software rasterizer on the host CPU.
                    guest.wait(b'LANRACE_COMPLETE', start, timeout=240 if args.mesa_system else 60)
                    monitor.capture(guest.directory, 'finish' + suffix)
                    returned = guest.log.stat().st_size
                    monitor.keys(('esc',))
                    if args.menu:
                        guest.wait(b'TCP menu: returned from race', returned)
                        monitor.capture(guest.directory, 'returned-menu' + suffix)
                        if not args.rematch or suffix:
                            monitor.keys(('esc',))
                    if not args.rematch or suffix:
                        guest.wait(b'1> ', returned)
        else:
            if args.keyboard:
                for guest in (server, client):
                    guest.wait(b'LANRACE_START')
                for guest, keys in ((server, b'w2'), (client, b'w1')):
                    guest.proc.stdin.write(keys)
                    guest.proc.stdin.flush()
                for keys in (b's', b'w3'):
                    time.sleep(0.8)
                    client.proc.stdin.write(keys)
                    client.proc.stdin.flush()
            client.wait(b'LANRACE_COMPLETE role=GUEST', timeout=60)
            server.wait(b'LANRACE_COMPLETE role=HOST', timeout=10)
        time.sleep(0.5)
    reports = [RESULT.findall(g.log.read_bytes()) for g in (server, client)]
    expected_count = 2 if args.rematch else 1
    if any(len(results) != expected_count for results in reports) or any(
        host[1:] != guest[1:] for host, guest in zip(*reports)
    ):
        raise RuntimeError('The two guests disagree about the race result')
    captures = [packet_streams(g.directory / 'network.pcap', port) for g in (server, client)]
    if len(captures[0]) != expected_count or captures[0] != captures[1]:
        raise RuntimeError('The captured TCP race streams are incomplete or differ between interfaces')
    races = [check_race(stream, result, args.keyboard) for stream, result in zip(captures[0], reports[0])]
    report = races[0]
    if args.rematch:
        report['rematch'] = races[1]
    report['input'] = ('AROS Intuition USB keyboard' if args.cybergraphics else
                       'AROS raw console keyboard' if args.keyboard else 'automatic drivers')
    report['entry'] = command
    report['port'] = port
    if args.cybergraphics:
        for guest in (server, client):
            if b'SWITCHYARD_WINDOW 720x567' not in guest.log.read_bytes():
                raise RuntimeError(f'{guest.directory.name} did not open a 720x567 game window')
        report['window_size'] = [720, 567]
    if args.mesa_system:
        report['opengl'] = {}
        for guest in (server, client):
            log = guest.log.read_bytes()
            renderer = re.search(rb'SWITCHYARD_MESA frame renderer=([^\r\n]+)', log)
            if not renderer or b'SWITCHYARD_MESA fallback' in log or b'SWITCHYARD_MESA viewport=702x482' not in log:
                raise RuntimeError(f'{guest.directory.name} did not render the race with the 702x482 Mesa viewport')
            report['opengl'][guest.directory.name] = renderer[1].decode()
        report['mesa_viewport_size'] = [702, 482]
    if args.menu:
        report['menu'] = {'host_and_join_selected_by_keyboard': True, 'launch_arguments': [],
                          'bind_address_and_port_edited': True, 'host_cancelled_and_retried': True,
                          'invalid_join_rejected': True, 'returned_to_menu_after_finish': True}
    report['binary_sha256'] = sha(args.probe)
    report['firmware_sha256'] = sha(args.firmware)
    report['qemu_version'] = subprocess.check_output(['qemu-system-ppc64', '--version'], text=True).splitlines()[0]
    report['guests'] = {g.directory.name: {'serial_sha256': sha(g.log),
        'pcap_sha256': sha(g.directory / 'network.pcap'), 'kernel_sha256': sha(g.directory / 'kernel-qemu'),
        'address': address, 'mac': mac, 'qemu_command': g.command}
        for g, address, mac in zip((server, client), ADDRESSES, MACS)}
    (args.output / 'results.json').write_text(json.dumps(report, indent=2) + '\n')
    for index, race in enumerate(races, 1):
        print(f'PASS two AROS guests completed race {index} in {race["ticks"]} ticks. Winner {race["winner"]}.')


if __name__ == '__main__':
    main()
