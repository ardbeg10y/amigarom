"""Execute supplied contact routines on a 68000 and compare native state bytes.

Requires machine68k==0.5.1 and a host shared library containing scr_contact.c,
scr_track.c and scr_physics.c. Inputs are caller-supplied recovered game files.
The eight track preconditions are expanded with the native track module; this
test compares contact behavior given identical expanded track/state bytes.
"""
import argparse
import ctypes
import hashlib
import json
import random
import struct
from pathlib import Path

from compare_68k_physics import BASES, CODE_BASE, GAME_BASE, SIZE, Physics, load_hunks, locate


class Track(ctypes.Structure):
    _fields_ = [('data', ctypes.POINTER(ctypes.c_uint8)), ('size', ctypes.c_size_t),
                ('geometry_base', ctypes.c_uint32), ('track_offsets_offset', ctypes.c_uint32),
                ('fault', ctypes.c_int)]


class ContactEvent(ctypes.Structure):
    _fields_ = [('kind', ctypes.c_uint8), ('value', ctypes.c_uint8),
                ('x', ctypes.c_uint16), ('y', ctypes.c_uint16)]


class ContactEvents(ctypes.Structure):
    _fields_ = [('command', ContactEvent * 65), ('count', ctypes.c_uint8)]


def put16(data, offset, value):
    struct.pack_into('>H', data, offset, value & 65535)


def put32(data, offset, value):
    struct.pack_into('>I', data, offset, value & 0xffffffff)


def main():
    from machine68k import CPUType, Machine
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('hunk', type=Path)
    parser.add_argument('game_data', type=Path)
    parser.add_argument('native_library', type=Path)
    parser.add_argument('--cases', type=int, default=1000)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if not 1 <= args.cases <= 100000:
        parser.error('--cases must be 1..100000')
    hunk = args.hunk.read_bytes()
    game = args.game_data.read_bytes()
    if len(game) != SIZE:
        raise ValueError('unexpected recovered game-data length')
    segments = load_hunks(hunk)
    code = segments[0]
    operations = {
        'wheel_speed': locate(code, '3039', 0xd630,
                              after=(12, bytes.fromhex('33c0') + struct.pack('>I', GAME_BASE + 0xd65c))),
        'bilinear': locate(code, '1639', 0xd54d, bytes.fromhex('024300ff')),
        'suspension_graphics': locate(code, '123c0000363c0030247c', 0x5ba6c),
        'lateral_bounce': locate(code, '3039', 0xd522),
        'camera_transform': locate(code, '3039', 0xd5e6, bytes.fromhex('064020000240c000')),
        'road_boundaries': locate(code, '13fc0000', 0xd4d1),
        'camera_lateral_offset': locate(code, '323c0008343c0004267c', 0xd5d8),
    }
    heights_address = locate(code, '1239', 0xd41c,
                             bytes.fromhex('13c1') + struct.pack('>I', GAME_BASE + 0xd485),
                             after=(18, bytes.fromhex('13fc0000') + struct.pack('>I', GAME_BASE + 0xd49a)))
    geometry_address = locate(code, '1239', 0xd485,
                              after=(12, bytes.fromhex('3039') + struct.pack('>I', GAME_BASE + 0xd5bc)))
    collision_addresses = {
        'ground_collision': locate(code, '13fc0006', 0xc60),
        'edge_collision': locate(code, '13fc0001', 0xc60),
        'chain_animation': locate(code, '1039', 0xd4df,
                                  after=(10, bytes.fromhex('1039') + struct.pack('>I', GAME_BASE + 0xd4ea))),
    }
    def raw_pattern(pattern):
        pattern = bytes.fromhex(pattern)
        positions = [i for i in range(len(code)) if code.startswith(pattern, i)]
        if len(positions) != 1:
            raise ValueError(f'expected one leaf routine pattern {pattern.hex()}, found {positions}')
        return CODE_BASE + positions[0]
    leaf_addresses = {
        'play_sample': locate(code, '48e798c002400007e94041f9', 0xcfca),
        'set_pixel_color': raw_pattern('4880eb48544033c0'),
        'plot_pixel': raw_pattern('10043f013239'),
        'graphic_at_position': locate(code, '3f013f02024000ffe540227c', 0x5bdac),
        'masked_object': locate(code, '2f053f0148e7000e024000ff3a00e540227c', 0x5bdac),
    }
    lib = ctypes.CDLL(str(args.native_library.resolve()))
    lib.scr_physics_init.argtypes = [ctypes.POINTER(Physics), ctypes.POINTER(ctypes.c_uint8),
                                    ctypes.c_size_t, ctypes.c_int]
    lib.scr_contact_run.argtypes = [ctypes.POINTER(Physics), ctypes.c_int]
    lib.scr_contact_update_heights.argtypes = [ctypes.POINTER(Track)]
    lib.scr_contact_apply_geometry.argtypes = [ctypes.POINTER(Track)]
    lib.scr_contact_collision_run.argtypes = [ctypes.POINTER(Physics), ctypes.c_int,
                                             ctypes.POINTER(ContactEvents)]
    lib.scr_contact_chain.argtypes = [ctypes.POINTER(Physics), ctypes.POINTER(ContactEvents)]
    lib.scr_track_init.argtypes = [ctypes.POINTER(Track), ctypes.POINTER(ctypes.c_uint8), ctypes.c_size_t]
    lib.scr_track_expand.argtypes = [ctypes.POINTER(Track), ctypes.c_uint]
    lib.scr_track_load_segment.argtypes = [ctypes.POINTER(Track), ctypes.c_uint8]
    machine = Machine(CPUType.M68000, 2048)
    mem, cpu = machine.mem, machine.cpu
    for base, data in zip(BASES, segments):
        mem.w_block(base, bytes(data))
    mem.w32(0, 0x1f0000)
    mem.w32(4, CODE_BASE)
    cpu.execute(cpu.pulse_reset())
    end = machine.create_execute_end('contact routine returned')
    trap = machine.traps.alloc(lambda opcode, pc: end)
    mem.w16(0x1000, 0xa000 | trap)
    rng = random.Random(0xc017ac7)
    completed = {}

    def execute(address, sample):
        mem.w_block(GAME_BASE, bytes(sample))
        for reg in range(16):
            cpu.w_reg(reg, 0)
        cpu.w_sr(0x2000)
        cpu.w_sp(0x1f0000)
        mem.w32(0x1f0000, 0x1000)
        cpu.w_pc(address)
        result = machine.execute(1000000)
        if result.result is not end:
            raise RuntimeError(f'contact routine did not return: pc={cpu.r_pc():#x}')
        return bytes(mem.r_block(GAME_BASE, SIZE))

    def compare(name, case, native, expected):
        if native != expected:
            differences = [i for i, (a, b) in enumerate(zip(native, expected)) if a != b]
            detail = [(hex(i), native[i], expected[i]) for i in differences[:20]]
            raise AssertionError(f'{name} case {case}: {len(differences)} state byte mismatches: {detail}')

    try:
        for operation, (name, address) in enumerate(operations.items()):
            for case in range(args.cases):
                sample = bytearray(game)
                sample[0xd400:0xdc00] = rng.randbytes(0x800)
                if case < 8:
                    sample[0xd400:0xdc00] = bytes([0, 1, 0x7f, 0x80, 0xff, 0x55, 0xaa, 0x40][case:case+1]) * 0x800
                expected = execute(address, sample)
                native = (ctypes.c_uint8 * SIZE).from_buffer(sample)
                physics = Physics()
                if lib.scr_physics_init(ctypes.byref(physics), native, SIZE, 0) != 0:
                    raise RuntimeError('physics init failed')
                if lib.scr_contact_run(ctypes.byref(physics), operation) != 0:
                    raise RuntimeError('native contact routine rejected valid state')
                compare(name, case, sample, expected)
            completed[name] = args.cases
            print(f'PASS {name}: {args.cases} original-CPU/native complete-state comparisons', flush=True)
        expanded = []
        for index in range(8):
            sample = bytearray(game)
            sample[0xe333] = index
            native = (ctypes.c_uint8 * SIZE).from_buffer(sample)
            track = Track()
            if lib.scr_track_init(ctypes.byref(track), native, SIZE) != 0 or \
                    lib.scr_track_expand(ctypes.byref(track), index) != 0:
                raise RuntimeError(f'track {index} expansion failed')
            expanded.append(bytes(sample))
        track_cases = [0] * 8
        for case in range(args.cases):
            index = case % 8
            sample = bytearray(expanded[index])
            sample[0xd400:0xdc00] = rng.randbytes(0x800)
            native = (ctypes.c_uint8 * SIZE).from_buffer(sample)
            track = Track()
            if lib.scr_track_init(ctypes.byref(track), native, SIZE) != 0:
                raise RuntimeError('track context init failed')
            count = sample[0xe31a]
            player_segment = (case // 8) % count
            sample[0xd41c] = player_segment
            if lib.scr_track_load_segment(ctypes.byref(track), player_segment) != 0:
                raise RuntimeError('track segment setup failed')
            mode = sample[0xd46a]
            # Exercise near boundaries, both transition directions, lateral
            # bounds/bounce and valid centered positions on the real geometry.
            road = rng.choice((-48, 0, 64, 192, 320, 383, 400, 448))
            forward = rng.choice((-128, 0, 128, max(0, mode * 256 - 128), mode * 256))
            put16(sample, 0xd55c, road)
            put16(sample, 0xd410, forward)
            for wheel in range(3):
                put16(sample, 0xd602 + wheel * 2, rng.randrange(-512, 513))
                put16(sample, 0xd608 + wheel * 2, rng.randrange(-512, 513))
                put32(sample, 0xd5a4 + wheel * 4, rng.randrange(-0x10000, 0x80000))
            put16(sample, 0xd65c, rng.choice((0, 0x100, 0x900, 0xa00, 0x7fff, 0x8000)))
            put16(sample, 0xd5e4, rng.choice((-0x600, -0x100, 0, 0x100, 0x600, 0x8000)))
            expected = execute(heights_address, sample)
            result = lib.scr_contact_update_heights(ctypes.byref(track))
            if result != 0:
                raise RuntimeError(f'wheel heights case {case}, track {index}: native status {result}')
            compare('wheel_heights', case, sample, expected)
            track_cases[index] += 1
        completed['wheel_heights'] = args.cases
        print(f'PASS wheel heights: {args.cases} complete-state comparisons across 8 real tracks', flush=True)
        geometry_types = set()
        for case in range(args.cases):
            index = case % 8
            sample = bytearray(expanded[index])
            native = (ctypes.c_uint8 * SIZE).from_buffer(sample)
            track = Track()
            physics = Physics()
            if lib.scr_track_init(ctypes.byref(track), native, SIZE) != 0 or \
                    lib.scr_physics_init(ctypes.byref(physics), native, SIZE, 0) != 0:
                raise RuntimeError('geometry context init failed')
            player_segment = (case // 8) % sample[0xe31a]
            sample[0xd485] = player_segment
            coordinate = sample[0xde88 + player_segment]
            geometry_types.add(sample[0xdeec + player_segment] & 15)
            put32(sample, 0xd5d8, (coordinate & 15) * 0x800000 + rng.randrange(0x800000))
            put32(sample, 0xd5e0, (coordinate >> 4) * 0x800000 + rng.randrange(0x800000))
            put32(sample, 0xd5dc, rng.randrange(0x2000000))
            put16(sample, 0xd5e6, rng.randrange(65536))
            put16(sample, 0xd5e4, rng.randrange(65536))
            put16(sample, 0xd638, rng.randrange(65536))
            if lib.scr_contact_run(ctypes.byref(physics), 4) != 0:
                raise RuntimeError('camera precondition failed')
            expected = execute(geometry_address, sample)
            result = lib.scr_contact_apply_geometry(ctypes.byref(track))
            if result != 0:
                raise RuntimeError(f'geometry case {case} track {index}: native status {result}')
            compare('track_geometry', case, sample, expected)
        completed['track_geometry'] = args.cases
        print(f'PASS track geometry: {args.cases} complete-state comparisons, types={sorted(geometry_types)}', flush=True)
        # Explicit hardware/rendering boundaries, patched only in emulator RAM.
        # Caller source routines, particle validation, RNG and animation execute
        # unchanged; leaf submissions are recorded as ordered arguments.
        originals = {}
        for name, address in leaf_addresses.items():
            originals[name] = bytes(mem.r_block(address, 2)).hex()
            mem.w16(address, 0x4e75)
        calls = []
        color = [0]
        viewport = 0x180000
        def leaf_hook(pc):
            if pc == leaf_addresses['play_sample']:
                calls.append(('sample', cpu.r_reg(0) & 255))
            elif pc == leaf_addresses['set_pixel_color']:
                color[0] = cpu.r_reg(0) & 255
            elif pc == leaf_addresses['plot_pixel']:
                calls.append(('pixel', color[0], cpu.r_reg(8), cpu.r_reg(4) & 65535))
            elif pc == leaf_addresses['graphic_at_position']:
                calls.append(('graphic', cpu.r_reg(0) & 255,
                              cpu.r_reg(4) & 65535, cpu.r_reg(5) & 65535))
            elif pc == leaf_addresses['masked_object']:
                object_id = cpu.r_reg(0) & 255
                parameters = GAME_BASE + 0x5ba6c + object_id * 16
                calls.append(('masked', object_id, mem.r16(parameters + 8), mem.r16(parameters + 10)))
        def expand_events(events):
            result = []
            for item in list(events.command)[:events.count]:
                if item.kind == 0:
                    result.append(('sample', item.value))
                elif item.kind == 1:
                    word_address = viewport + (item.x // 16) * 2 + item.y * 40
                    result.extend((('pixel', 3, word_address, item.x),
                                   ('pixel', 3, word_address, item.x + 1),
                                   ('pixel', 3, word_address - 40, item.x),
                                   ('pixel', 15, word_address - 40, item.x + 1)))
                elif item.kind == 2:
                    result.append(('graphic', item.value, item.x, item.y))
                elif item.kind == 3:
                    result.append(('masked', item.value, item.x, item.y))
                else:
                    raise AssertionError('unknown native contact event')
            return result
        cpu.set_instr_hook_callback(leaf_hook)
        event_counts = {'sample': 0, 'pixel': 0, 'graphic': 0, 'masked': 0}
        for operation, (name, address) in enumerate(collision_addresses.items()):
            for case in range(args.cases):
                sample = bytearray(game)
                sample[0xd400:0xde00] = rng.randbytes(0xa00)
                sample[0x53ea2:0x53ea7] = rng.randbytes(5)
                sample[0xd49c] = rng.choice((0, 0x40, 0x80, 0xc0))
                sample[0xd47e] = rng.choice((0, 1, 0x80, 0xff))
                sample[0xd65c] = rng.choice((0, 1, 15, 16, 31, 50, 0x7f, 0x80, 0xff))
                sample[0xd4da] = rng.choice((0, 1, 0x80))
                sample[0xd5a2] = rng.choice((0, 1, 2))
                sample[0xd4df] = rng.choice((0, 1, 0xe0))
                sample[0xd4ea] = case & 255
                sample[0xd4e9] = rng.randrange(16)
                sample[0x539b7] = rng.choice((0, 1, 6, 7, 0x7f, 0x80, 0xff))
                sample[0x4953c] = case & 1
                put32(sample, 0x5be90, viewport)
                for point in range(32):
                    put16(sample, 0xdc80 + point * 2, rng.choice((0, 15, 16, 127, 253, 254, 255, 256, 65535)))
                    put16(sample, 0xdcc0 + point * 2, rng.choice((0, 1, 63, 126, 127, 128, 0xd2, 65535)))
                    put16(sample, 0xdd00 + point * 2, rng.randrange(-16, 17))
                    put16(sample, 0xdd40 + point * 2, rng.randrange(-16, 17))
                calls.clear()
                expected = execute(address, sample)
                native = (ctypes.c_uint8 * SIZE).from_buffer(sample)
                physics = Physics()
                events = ContactEvents()
                if lib.scr_physics_init(ctypes.byref(physics), native, SIZE, 0) != 0:
                    raise RuntimeError('collision physics context init failed')
                if operation < 2:
                    result = lib.scr_contact_collision_run(ctypes.byref(physics), operation, ctypes.byref(events))
                else:
                    result = lib.scr_contact_chain(ctypes.byref(physics), ctypes.byref(events))
                if result != 0:
                    raise RuntimeError(f'{name}: native status {result}')
                compare(name, case, sample, expected)
                actual = expand_events(events)
                if actual != calls:
                    raise AssertionError(f'{name} case {case}: ordered leaf arguments differ: '
                                         f'native={actual[:12]} original={calls[:12]}')
                for call in calls:
                    event_counts[call[0]] += 1
            completed[name] = args.cases
            print(f'PASS {name}: {args.cases} complete-state + ordered leaf-call comparisons', flush=True)
    finally:
        cpu.set_instr_hook_callback(None)
        machine.traps.free(trap)
        machine.cleanup()
    report = {
        'oracle': 'machine68k 0.5.1 / Musashi 68000; supplied recovered executable instructions',
        'hunk_sha256': hashlib.sha256(hunk).hexdigest(),
        'game_data_sha256': hashlib.sha256(game).hexdigest(),
        'native_library_sha256': hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
        'routine_addresses': {name: hex(value) for name, value in operations.items()} |
                             {'wheel_heights': hex(heights_address), 'track_geometry': hex(geometry_address)} |
                             {name: hex(value) for name, value in collision_addresses.items()},
        'collision_render_audio_boundaries': {name: {'address': hex(address),
                                                      'original_word': originals[name],
                                                      'emulator_word': '4e75'}
                                                for name, address in leaf_addresses.items()},
        'ordered_leaf_calls_compared': event_counts,
        'passed_cases': completed,
        'wheel_height_cases_per_track': track_cases,
        'track_geometry_types_covered': sorted(geometry_types),
        'total_cpu_invocations': sum(completed.values()),
        'comparison': 'all 408540 game-state bytes after every original/native call',
        'random_seed': '0xc017ac7',
        'limitations': ['Isolated routine calls, not a full racing trace',
                        'Track preconditions expanded by native track module, not validated here',
                        'Source contact handles at most one segment transition per wheel',
                        'Collision/chain rendering and audio leaf bodies excluded at recorded call boundaries',
                        'No AROS/PPC64 runtime or native graphics device execution'],
    }
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, indent=2) + '\n')


if __name__ == '__main__':
    main()
