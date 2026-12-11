"""Boot two native PPC64 AROS guests and exercise scr_tcp over Ethernet."""

import argparse
from contextlib import ExitStack
import hashlib
import ipaddress
import json
from pathlib import Path
import shutil
import struct
import subprocess
import tarfile
import tempfile
import time


ADDRESSES = ('192.168.77.1', '192.168.77.2')
MACS = ('52:54:00:77:00:01', '52:54:00:77:00:02')
PORT = 17764
PAYLOAD = 8193


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def prepare(args, role, address, program='scr-tcp-test', extra_libraries=(), extra_files=()):
    directory = args.output / role
    files = directory / 'files'
    tcpip = files / 'TCPIP'
    database = tcpip / 'db'
    for folder in (database, tcpip / 'C', files / 'C', files / 'Libs'):
        folder.mkdir(parents=True)
    aros = args.build / 'bin/powermac-ppc64/AROS'
    stack = aros / 'System/Network/AROSTCP/C/AROSTCP'
    shutil.copy2(stack, tcpip / 'C/AROSTCP')
    shutil.copy2(args.probe, files / 'C' / program)
    for name in ('Assign', 'ifconfig'):
        shutil.copy2(aros / 'C' / name, files / 'C' / name)
    # NETTRACE needs Rexx and Commodities before AROSTCP publishes the API.
    for name in ('stdc', 'stdcio', 'posixc', 'locale', 'iffparse', 'rexxsyslib', 'commodities'):
        library = name + '.library'
        shutil.copy2(aros / 'Libs' / library, files / 'Libs' / library)
    for library in extra_libraries:
        shutil.copy2(library, files / 'Libs' / library.name)
    for source_file, relative_path in extra_files:
        target_file = files / relative_path
        target_file.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source_file, target_file)
    source = args.source / 'workbench/network/stacks/AROSTCP/Env/db'
    for name in ('group', 'hosts', 'inet.access', 'inetd.conf', 'netdb',
                 'networks', 'passwd', 'protocols', 'services'):
        shutil.copy2(source / name, database / name)
    (database / 'interfaces').write_text(
        f'eth DEV=gmac.device UNIT=0 IP={address} NETMASK=255.255.255.0 UP\n')
    (database / 'static-routes').write_text('')
    (database / 'netdb-myhost').write_text(f'HOST {address} {role}\nHOST 127.0.0.1 localhost\n')
    (database / 'general.config').write_text(
        f'USELOOPBACK=YES\nDEBUGSANA=NO\nUSENS=SECOND\nGATEWAY=NO\nHOSTNAME={role}\n'
        'LOG FILTERFILE=5\nOPENGUI=NO\n')
    with tarfile.open(directory / 'bootfiles.tar', 'w', format=tarfile.USTAR_FORMAT) as archive:
        for path in sorted(files.rglob('*')):
            archive.add(path, path.relative_to(files), recursive=False)
    asm = directory / 'bootfiles.S'
    asm.write_text('.section .rodata.bootfiles,"a"\n.globl __bootfiles_start, __bootfiles_end\n'
                   '.balign 512\n__bootfiles_start:\n'
                   f'.incbin "{directory / "bootfiles.tar"}"\n__bootfiles_end:\n')
    sdk_bin = args.sdk / 'bin'
    boot = directory / 'bootfiles.o'
    elf = directory / 'kernel.elf64'
    kernel = directory / 'kernel-qemu'
    command = json.loads(args.kernel_inputs.read_text())['link_command']
    # Reuse the known-good PPC64 ROM link inputs and replace only the boot
    # archive object and output locations in the two new test builds.
    command[0] = str(sdk_bin / 'ppc64-aros-ld')
    command[command.index('-o') + 1] = str(elf)
    command[command.index('-Map') + 1] = str(directory / 'kernel.map')
    matches = [i for i, value in enumerate(command) if Path(value).name == 'bootfiles.o']
    if len(matches) != 1:
        raise RuntimeError('Expected exactly one kernel bootfiles object')
    command[matches[0]] = str(boot)
    with (directory / 'build.log').open('wb') as log:
        subprocess.run([sdk_bin / 'ppc64-aros-gcc', '-c', asm, '-o', boot],
                       stdout=log, stderr=subprocess.STDOUT, check=True)
        subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, check=True)
        subprocess.run([sdk_bin / 'ppc64-aros-objcopy', '-O', 'elf32-powerpc', elf, kernel],
                       stdout=log, stderr=subprocess.STDOUT, check=True)


class Guest:
    def __init__(self, args, role, mac, local, remote, lifetime, qemu_options=()):
        self.directory = args.output / role
        self.log = self.directory / 'serial.log'
        stdout = lifetime.enter_context(self.log.open('wb'))
        self.command = [
            'qemu-system-ppc64', '-M', 'mac99,via=pmu', '-cpu', '970fx', '-m', '1024',
            '-bios', str(args.firmware), '-kernel', str(self.directory / 'kernel-qemu'),
            '-append', 'econsole netdebug=off', '-display', 'none',
            '-monitor', 'none', '-serial', 'stdio', '-no-reboot',
            '-netdev', f'dgram,id=lan,local.type=unix,local.path={local},'
                       f'remote.type=unix,remote.path={remote}',
            '-device', f'sungem,netdev=lan,mac={mac}',
            '-object', f'filter-dump,id=cap,netdev=lan,file={self.directory / "network.pcap"}',
            *qemu_options,
        ]
        self.proc = subprocess.Popen(self.command, stdin=subprocess.PIPE,
                                     stdout=stdout, stderr=subprocess.STDOUT)
        lifetime.callback(self.close)

    def close(self):
        if self.proc.poll() is None:
            self.proc.terminate()
            try:
                self.proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait()
        self.proc.stdin.close()

    def wait(self, marker, after=0, timeout=45):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            output = self.log.read_bytes()[after:]
            if marker in output:
                return
            if self.proc.poll() is not None or any(error in output for error in (
                b'TCP check failed', b'TCP unavailable:', b'LANRACE_ERROR',
                b'Guru Meditation', b'PendAlert',
            )):
                break
            time.sleep(0.1)
        raise RuntimeError(f'Missing {marker!r} in {self.log}')

    def send(self, command):
        start = self.log.stat().st_size
        self.proc.stdin.write(command.encode('ascii') + b'\r')
        self.proc.stdin.flush()
        return start


def verify_capture(path):
    data = path.read_bytes()
    order = {b'\xd4\xc3\xb2\xa1': '<', b'\xa1\xb2\xc3\xd4': '>'}.get(data[:4])
    if not order or len(data) < 24 or struct.unpack_from(order + 'I', data, 20)[0] != 1:
        raise RuntimeError(f'Invalid PCAP header in {path}')
    position = 24
    directions = {direction: {'segments': 0, 'bytes': 0, 'flags': 0} for direction in ('c2s', 's2c')}
    initial_sequence = {}
    verified = {direction: bytearray(PAYLOAD) for direction in directions}
    server_ip, client_ip = (ipaddress.IPv4Address(a).packed for a in ADDRESSES)
    server_mac, client_mac = (bytes.fromhex(a.replace(':', '')) for a in MACS)
    while position < len(data):
        _, _, size, _ = struct.unpack_from(order + 'IIII', data, position)
        frame = data[position + 16:position + 16 + size]
        position += 16 + size
        if len(frame) != size:
            raise RuntimeError(f'Truncated frame in {path}')
        ip = frame[14:]
        if frame[12:14] != b'\x08\x00' or len(ip) < 20 or ip[9] != 6:
            continue
        ip_to_tcp = (ip[0] & 15) * 4
        ip_length = struct.unpack_from('!H', ip, 2)[0]
        tcp = ip[ip_to_tcp:ip_length]
        if len(tcp) < 20 or ip_length > len(ip):
            continue
        src, dst = struct.unpack_from('!HH', tcp)
        if ip[12:20] == client_ip + server_ip and dst == PORT:
            direction, tag, ethernet = 'c2s', 129, server_mac + client_mac
        elif ip[12:20] == server_ip + client_ip and src == PORT:
            direction, tag, ethernet = 's2c', 203, client_mac + server_mac
        else:
            continue
        if frame[:12] != ethernet:
            raise RuntimeError(f'Unexpected Ethernet addresses in {path}')
        tcp_to_data = (tcp[12] >> 4) * 4
        if ip_to_tcp < 20 or not 20 <= tcp_to_data <= len(tcp):
            raise RuntimeError(f'Invalid header length in {path}')
        sequence = struct.unpack_from('!I', tcp, 4)[0]
        if tcp[13] & 2:
            initial_sequence.setdefault(direction, sequence)
        payload = tcp[tcp_to_data:]
        if payload:
            offset = (sequence - initial_sequence[direction] - 1) & 0xffffffff
            if offset + len(payload) > PAYLOAD:
                raise RuntimeError(f'Unexpected TCP sequence in {path}')
            for index, byte in enumerate(payload, offset):
                if byte != (index * 37 + (index >> 8) * 19 + tag) & 255:
                    raise RuntimeError(f'TCP payload mismatch in {path} at {index}')
                verified[direction][index] = 1
        flow = directions[direction]
        flow['segments'] += 1
        flow['bytes'] += len(payload)
        flow['flags'] |= tcp[13]
    for direction, flow in directions.items():
        flow['unique_verified_bytes'] = sum(verified[direction])
        if flow['unique_verified_bytes'] != PAYLOAD or flow['flags'] & 0x13 != 0x13:
            raise RuntimeError(f'Incomplete TCP flow in {path}: {directions}')
    return directions


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ('source', 'build', 'sdk', 'firmware', 'kernel-inputs', 'probe', 'output'):
        parser.add_argument('--' + argument, type=lambda value: Path(value).resolve(), required=True)
    args = parser.parse_args()
    args.output.mkdir()
    for role, address in zip(('server', 'client'), ADDRESSES):
        prepare(args, role, address)
    with tempfile.TemporaryDirectory(prefix='scr-qemu-lan-') as sockets, ExitStack() as lifetime:
        s_sock, c_sock = Path(sockets) / 's', Path(sockets) / 'c'
        server = Guest(args, 'server', MACS[0], s_sock, c_sock, lifetime)
        client = Guest(args, 'client', MACS[1], c_sock, s_sock, lifetime)
        for guest in (server, client):
            guest.wait(b'1> ')
            for assignment in ('RAM:C/Assign LIBS: RAM:Libs', 'RAM:C/Assign T: RAM:'):
                guest.wait(b'1> ', guest.send(assignment))
            guest.send('Run RAM:TCPIP/C/AROSTCP')
        for guest, address in zip((server, client), ADDRESSES):
            guest.wait(b'eth0 is now online.', timeout=90)
            guest.wait(address.encode('ascii'), guest.send('RAM:C/ifconfig -a'))
            guest.wait(b'TCP loopback passed:', guest.send('RAM:C/scr-tcp-test'))
        server.wait(b'TCP peer READY', server.send(f'RAM:C/scr-tcp-test listen {ADDRESSES[0]} {PORT}'))
        client.wait(b'TCP peer PASS client', client.send(f'RAM:C/scr-tcp-test connect {ADDRESSES[0]} {PORT}'))
        server.wait(b'TCP peer PASS server')
        # The stream payload and EOF checks above must also appear on the
        # two emulated Ethernet interfaces, rather than in host sockets.
        time.sleep(0.5)
    report = {'bytes_verified_each_direction': PAYLOAD, 'peer_eof': True,
              'firmware_sha256': sha(args.firmware), 'probe_sha256': sha(args.probe),
              'qemu_version': subprocess.check_output(['qemu-system-ppc64', '--version'], text=True).splitlines()[0],
              'guests': {}}
    for guest, address, mac in zip((server, client), ADDRESSES, MACS):
        report['guests'][guest.directory.name] = {
            'address': address, 'mac': mac, 'command': guest.command,
            'kernel_sha256': sha(guest.directory / 'kernel-qemu'),
            'arostcp_sha256': sha(guest.directory / 'files/TCPIP/C/AROSTCP'),
            'capture': verify_capture(guest.directory / 'network.pcap'),
        }
    (args.output / 'results.json').write_text(json.dumps(report, indent=2) + '\n')
    print(f'PASS: two PPC64 AROS guests verified {PAYLOAD} bytes each way and peer EOF')


if __name__ == '__main__':
    main()
