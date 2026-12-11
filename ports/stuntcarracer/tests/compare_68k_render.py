"""Compare native rendering math with the recovered supplied 68k executable.

Requires machine68k==0.5.1 and a host shared library containing scr_render.c.
Uses the explicit caller-supplied HUNK/game data and never starts game hardware.
"""
import argparse
import ctypes
import hashlib
import json
import random
import struct
from pathlib import Path

from compare_68k_physics import BASES, CODE_BASE, GAME_BASE, SIZE, load_hunks, locate


class Vertex(ctypes.Structure):
    _fields_ = [(name, ctypes.c_uint16) for name in
                ('x', 'height', 'depth', 'camera_height', 'camera_yaw', 'viewport_center_y')]
    _fields_ += [('segment_config_loaded', ctypes.c_uint8)]


def unique(code, pattern):
    found = [i for i in range(len(code)) if code.startswith(pattern, i)]
    if len(found) != 1:
        raise ValueError(f'expected unique routine signature, found {found}')
    return CODE_BASE + found[0]


def main():
    from machine68k import CPUType, Machine
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('hunk', type=Path)
    parser.add_argument('game_data', type=Path)
    parser.add_argument('native_library', type=Path)
    parser.add_argument('--cases', type=int, default=1000)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if args.cases < 1:
        parser.error('--cases must be positive')
    hunk, game = args.hunk.read_bytes(), args.game_data.read_bytes()
    if len(game) != SIZE:
        raise ValueError('unexpected game data length')
    segments = load_hunks(hunk)
    code = segments[0]
    addresses = {
        'rotate': unique(code, bytes.fromhex('3a35100038341000302b0022c1c5e3804840')),
        'angle': locate(code, '207c', 0xe546),
        'magnitude': locate(code, '207c', 0xf546),
        'project_x': locate(code, '3039', 0xd4f6,
                            bytes.fromhex('3639') + struct.pack('>I', GAME_BASE + 0xd4f8) +
                            bytes.fromhex('4a39') + struct.pack('>I', GAME_BASE + 0xd48f)),
        'project_y': locate(code, '207c', 0xd770, bytes.fromhex('30301000')),
    }
    lib = ctypes.CDLL(str(args.native_library.resolve()))
    p16, p8 = ctypes.POINTER(ctypes.c_uint16), ctypes.POINTER(ctypes.c_uint8)
    lib.scr_render_rotate_vertex.argtypes = [ctypes.c_uint16] * 4 + [p16, p16]
    lib.scr_render_angle_magnitude.argtypes = [ctypes.c_uint16, ctypes.c_uint16,
                                             p8, ctypes.c_size_t, p8, ctypes.c_size_t, p16, p16]
    lib.scr_render_project_track.argtypes = [ctypes.POINTER(Vertex), p8, ctypes.c_size_t,
                                           p8, ctypes.c_size_t, p16, p16, p16]
    tables = (ctypes.c_uint8 * SIZE).from_buffer_copy(game)
    reciprocal = ctypes.cast(ctypes.byref(tables, 0xe546), p8)
    magnitude = ctypes.cast(ctypes.byref(tables, 0xf546), p8)
    machine = Machine(CPUType.M68000, 2048)
    mem, cpu = machine.mem, machine.cpu
    for base, segment in zip(BASES, segments):
        mem.w_block(base, bytes(segment))
    mem.w_block(GAME_BASE, game)
    mem.w32(0, 0x1f0000); mem.w32(4, CODE_BASE)
    cpu.execute(cpu.pulse_reset())
    end = machine.create_execute_end('render routine returned')
    trap = machine.traps.alloc(lambda opcode, pc: end)
    mem.w16(0x1000, 0xa000 | trap)

    def reset():
        for reg in range(16):
            cpu.w_reg(reg, 0)
        cpu.w_sr(0x2000)

    def call(address):
        cpu.w_sp(0x1f0000); mem.w32(0x1f0000, 0x1000)
        cpu.w_pc(address)
        execution = machine.execute(100000)
        if execution.result is not end:
            raise RuntimeError(f'rendering routine did not return: pc={cpu.r_pc():#x}')

    rng = random.Random(0x68000c64)
    completed = {}
    edge = (0, 1, 3, 0x7fff, 0x8000, 0xffff, 0x4000, 0xc000)
    try:
        rotation_cases = [(x, y, sine, cosine) for x in edge for y in edge
                          for sine in edge for cosine in edge]
        rotation_cases += [tuple(rng.randrange(65536) for _ in range(4)) for _ in range(args.cases)]
        ox, oy = ctypes.c_uint16(), ctypes.c_uint16()
        for index, (x, y, sine, cosine) in enumerate(rotation_cases):
            reset()
            cpu.w_reg(1, 0)
            cpu.w_reg(11, 0x100000)  # A3: roll matrix
            cpu.w_reg(12, 0x101000)  # A4: Y coordinates
            cpu.w_reg(13, 0x102000)  # A5: X coordinates
            mem.w16(0x100020, sine); mem.w16(0x100022, cosine)
            mem.w16(0x101000, y); mem.w16(0x102000, x)
            call(addresses['rotate'])
            status = lib.scr_render_rotate_vertex(x, y, sine, cosine, ctypes.byref(ox), ctypes.byref(oy))
            expected = (mem.r16(0x102000), mem.r16(0x101000))
            if status != 0 or (ox.value, oy.value) != expected:
                raise AssertionError(f'rotate {index}: input={(x,y,sine,cosine)} native={(ox.value,oy.value)} cpu={expected}')
        completed['projectVertexToScreen'] = len(rotation_cases)
        print(f'PASS rotation: {len(rotation_cases)} original-CPU/native pairs', flush=True)

        signed_edges = (0, 1, -1, 3, -3, 127, -127, 32767, -32767)
        angle_cases = [(x & 65535, y & 65535) for x in signed_edges for y in signed_edges]
        angle_cases += [(rng.randrange(-32767, 32768) & 65535,
                         rng.randrange(-32767, 32768) & 65535) for _ in range(args.cases)]
        for index, (x, y) in enumerate(angle_cases):
            reset(); cpu.w_reg(0, x); cpu.w_reg(3, y)
            call(addresses['angle'])
            expected_angle = cpu.r_reg(0) & 65535
            call(addresses['magnitude'])  # consumes D4, D5, D7 from calculateDivision
            expected_magnitude = cpu.r_reg(0) & 65535
            status = lib.scr_render_angle_magnitude(x, y, reciprocal, 4096, magnitude, 4096,
                                                    ctypes.byref(ox), ctypes.byref(oy))
            if status != 0 or (ox.value, oy.value) != (expected_angle, expected_magnitude):
                raise AssertionError(f'angle/magnitude {index}: input={(x,y)} native={(ox.value,oy.value)} cpu={(expected_angle,expected_magnitude)}')
        completed['calculateDivision+calculateVectorMagnitude'] = len(angle_cases)
        print(f'PASS angle/magnitude: {len(angle_cases)} original-CPU/native pairs', flush=True)

        passed, rejected = 0, 0
        for special in (0, 0x80):
            for index in range(args.cases):
                # Stay within representable signed-word angle inputs. Native
                # explicitly rejects -32768; original cannot safely ABS it.
                v = Vertex(*(rng.randrange(-30000, 30001) & 65535 for _ in range(6)), special)
                divisor = ctypes.c_uint16()
                status = lib.scr_render_project_track(ctypes.byref(v), reciprocal, 4096,
                                                       magnitude, 4096, ctypes.byref(ox),
                                                       ctypes.byref(oy), ctypes.byref(divisor))
                if status != 0:
                    rejected += 1
                    continue
                reset()
                mem.w16(GAME_BASE + 0xd4f6, v.x); mem.w16(GAME_BASE + 0xd4f8, v.depth)
                mem.w16(GAME_BASE + 0xd4fa, v.camera_height)
                mem.w16(GAME_BASE + 0xd52e, v.camera_yaw)
                mem.w16(GAME_BASE + 0xd542, v.viewport_center_y)
                mem.w16(GAME_BASE + 0xd770, v.height)
                mem.w8(GAME_BASE + 0xd48f, v.segment_config_loaded)
                cpu.w_reg(1, 0)
                call(addresses['project_x'])
                expected_x = mem.r16(GAME_BASE + 0xd8b0)
                expected_divisor = mem.r16(GAME_BASE + 0xd536)
                call(addresses['project_y'])
                expected_y = mem.r16(GAME_BASE + 0xd9f0)
                expected = (expected_x, expected_y, expected_divisor)
                if (ox.value, oy.value, divisor.value) != expected:
                    raise AssertionError(f'projection mode={special:#x} case={index}: native={(ox.value,oy.value,divisor.value)} cpu={expected}')
                passed += 1
        completed['projectTrackXToScreen+transformCoordinate'] = passed
        print(f'PASS track projection: {passed} original-CPU/native triples; {rejected} rejected domain cases', flush=True)
    finally:
        machine.traps.free(trap); machine.cleanup()

    report = {
        'oracle': 'machine68k 0.5.1 / Musashi 68000; supplied recovered HUNK',
        'hunk_sha256': hashlib.sha256(hunk).hexdigest(),
        'game_data_sha256': hashlib.sha256(game).hexdigest(),
        'native_library_sha256': hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
        'routine_addresses': {name: hex(address) for name, address in addresses.items()},
        'passed_cases': completed,
        'total_cases': sum(completed.values()),
        'rejected_native_domain_cases': rejected,
        'comparison': 'raw 16-bit coordinate, angle, magnitude and depth-divisor outputs',
        'limits': ['Isolated routine calls, no complete frame or game trace',
                   'Angle ABS domain excludes -32768; native safety rejection',
                   'No AROS or PPC64 execution',
                   'Raster/masked blit functions covered by separate native tests, not this CPU oracle'],
    }
    if args.output:
        args.output.write_text(json.dumps(report, indent=2) + '\n')


if __name__ == '__main__':
    main()
