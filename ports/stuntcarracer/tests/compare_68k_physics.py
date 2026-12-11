"""Run supplied 68k routines under machine68k and compare native state bytes.

Requires machine68k==0.5.1 and an unsanitized host shared library containing
scr_physics.c. Caller supplies the original embedded HUNK and recovered data.
No copyrighted executable bytes are embedded in this script.
"""
import argparse
import ctypes
import hashlib
import json
import random
import struct
from pathlib import Path

SIZE = 408540
CODE_BASE = 0x10000
BASES = [CODE_BASE, 0x30000, 0xa0000, 0xb0000, 0xc0000, 0xe0000]
GAME_BASE = BASES[1] + 4


def load_hunks(data):
    pos = 0

    def word():
        nonlocal pos
        if pos + 4 > len(data):
            raise ValueError('truncated HUNK')
        result, = struct.unpack_from('>I', data, pos)
        pos += 4
        return result

    if [word(), word(), word(), word(), word()] != [0x3f3, 0, 6, 0, 5]:
        raise ValueError('expected the identified six-segment game HUNK')
    allocation = [word() & 0x3fffffff for _ in range(6)]
    segments, relocations = [], []
    for index in range(6):
        kind = word() & 0x3fffffff
        size = word() * 4
        if size != allocation[index] * 4:
            raise ValueError('unexpected allocation size')
        if kind in (0x3e9, 0x3ea):
            if pos + size > len(data):
                raise ValueError('truncated segment')
            segment = bytearray(data[pos:pos + size])
            pos += size
        elif kind == 0x3eb:
            segment = bytearray(size)
        else:
            raise ValueError(f'unsupported HUNK type {kind:#x}')
        relocs = []
        while (kind := word()) != 0x3f2:
            if kind != 0x3ec:
                raise ValueError(f'unsupported relocation record {kind:#x}')
            while (count := word()) != 0:
                target = word()
                if target >= 6:
                    raise ValueError('bad relocation target')
                for _ in range(count):
                    offset = word()
                    if offset + 4 > size:
                        raise ValueError('bad relocation offset')
                    relocs.append((target, offset))
        segments.append(segment)
        relocations.append(relocs)
    if pos != len(data):
        raise ValueError('trailing executable records')
    for segment, relocs in zip(segments, relocations):
        for target, offset in relocs:
            original, = struct.unpack_from('>I', segment, offset)
            struct.pack_into('>I', segment, offset, (original + BASES[target]) & 0xffffffff)
    return segments


def locate(code, opcode, offset, suffix=b'', after=None):
    pattern = bytes.fromhex(opcode) + struct.pack('>I', GAME_BASE + offset) + suffix
    positions = [i for i in range(len(code)) if code.startswith(pattern, i)]
    if after is not None:
        distance, tail = after
        positions = [i for i in positions if code.startswith(tail, i + distance)]
    if len(positions) != 1:
        raise ValueError(f'expected one routine pattern {pattern.hex()}, got {positions}')
    return CODE_BASE + positions[0]


class Physics(ctypes.Structure):
    _fields_ = [('data', ctypes.POINTER(ctypes.c_uint8)), ('size', ctypes.c_size_t),
                ('frame_multiplier', ctypes.c_uint8), ('timestep', ctypes.c_uint8)]


def main():
    from machine68k import CPUType, Machine
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('hunk', type=Path)
    parser.add_argument('game_data', type=Path)
    parser.add_argument('native_library', type=Path)
    parser.add_argument('--cases', type=int, default=250)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--trig', action='store_true', help='Compare all 65536 sine and cosine inputs')
    args = parser.parse_args()
    if args.cases<1:
        parser.error('--cases must be positive')
    original_hunk = args.hunk.read_bytes()
    segments = load_hunks(original_hunk)
    game = args.game_data.read_bytes()
    if len(game) != SIZE:
        raise ValueError('unexpected game-data length')
    code = segments[0]
    addresses = {
        'velocity': locate(code, '3039', 0xd5f6, bytes.fromhex('143c0027')),
        'angular_velocity': locate(code, '3039', 0xd5fc, bytes.fromhex('143c0027')),
        'world_position': locate(code, '3039', 0xd5ea, bytes.fromhex('143c0027')),
        'damping': locate(code, '3639', 0xd5f0, bytes.fromhex('4a39')),
        'wheel_corners': locate(code, '3839', 0xdb6e),
        'matrices': locate(code, '2a7c', 0xdb30),
        'expected_heights': locate(code, '3039', 0xd5e4, bytes.fromhex('4eb9'),
                                   after=(12, bytes.fromhex('33c0') + struct.pack('>I', GAME_BASE + 0xd4f6))),
        'orientation': locate(code, '3039', 0xd610),
        'collision_drag': code.find(bytes.fromhex('2e3c000000014a39') + struct.pack('>I', GAME_BASE + 0xd47e)) + CODE_BASE,
        'spring_forces': locate(code, '33fc0000', 0xd64a),
        'world_to_local': locate(code, '343c00022a7c', 0x10546,
                                 bytes.fromhex('287c')+struct.pack('>I',GAME_BASE+0xd62c)),
        'view_angles': locate(code, '33c0', 0xd610)-10,
        'secondary_coordinates': locate(code, '343c00022a7c', 0x10546,
                                        bytes.fromhex('287c')+struct.pack('>I',GAME_BASE+0xd5f6)),
        'tertiary_coordinates': locate(code, '343c00012a7c', 0x10546,
                                       bytes.fromhex('287c')+struct.pack('>I',GAME_BASE+0xd63a)),
    }
    lib = ctypes.CDLL(str(args.native_library.resolve()))
    lib.scr_physics_init.argtypes = [ctypes.POINTER(Physics), ctypes.POINTER(ctypes.c_uint8), ctypes.c_size_t, ctypes.c_int]
    lib.scr_physics_run.argtypes = [ctypes.POINTER(Physics), ctypes.c_int]
    lib.scr_physics_trig.argtypes = [ctypes.POINTER(Physics), ctypes.c_uint16,
                                    ctypes.c_int, ctypes.POINTER(ctypes.c_uint16)]
    lib.scr_physics_random.argtypes = [ctypes.POINTER(Physics), ctypes.POINTER(ctypes.c_uint16)]
    machine = Machine(CPUType.M68000, 2048)
    mem, cpu = machine.mem, machine.cpu
    for base, data in zip(BASES, segments):
        mem.w_block(base, bytes(data))
    mem.w32(0, 0x1f0000)
    mem.w32(4, CODE_BASE)
    cpu.execute(cpu.pulse_reset())
    end = machine.create_execute_end('routine returned')
    trap_id = machine.traps.alloc(lambda opcode, pc: end)
    mem.w16(0x1000, 0xa000 | trap_id)
    rng = random.Random(0x68c64)
    completed = {}
    try:
        for operation, (name, address) in enumerate(addresses.items()):
            for case in range(args.cases):
                sample = bytearray(game)
                sample[0xd400:0xdc00] = rng.randbytes(0x800)
                # Keep original lookup tables, but cover all word/sign boundaries
                # and state-byte combinations in the mutable original region.
                if case < 8:
                    sample[0xd400:0xdc00] = bytes([0, 1, 0x7f, 0x80, 0xff, 0x55, 0xaa, 0x40][case:case+1]) * 0x800
                native = (ctypes.c_uint8 * SIZE).from_buffer(sample)
                physics = Physics()
                if lib.scr_physics_init(ctypes.byref(physics), native, SIZE, 0) != 0:
                    raise RuntimeError('native init failed')
                mem.w_block(GAME_BASE, bytes(sample))
                for reg in range(16):
                    cpu.w_reg(reg, 0)
                cpu.w_sr(0x2000)
                cpu.w_sp(0x1f0000)
                mem.w32(0x1f0000, 0x1000)
                cpu.w_pc(address)
                execution = machine.execute(100000)
                if execution.result is not end:
                    raise RuntimeError(f'{name}: routine did not return: pc={cpu.r_pc():#x}')
                expected = bytes(mem.r_block(GAME_BASE, SIZE))
                if lib.scr_physics_run(ctypes.byref(physics), operation) != 0:
                    raise RuntimeError('native routine rejected valid context')
                if sample != expected:
                    mismatches = [i for i, (a, b) in enumerate(zip(sample, expected)) if a != b]
                    details = [(hex(i), sample[i], expected[i]) for i in mismatches[:12]]
                    raise AssertionError(f'{name} case {case}: {len(mismatches)} state byte differences: {details}')
            completed[name] = args.cases
            print(f'PASS {name}: {args.cases} original-CPU/native state comparisons', flush=True)
        rng_address = locate(code, '3039', 0x53ea4, bytes.fromhex('e848'))
        sample = bytearray(game)
        native = (ctypes.c_uint8 * SIZE).from_buffer(sample)
        physics = Physics()
        lib.scr_physics_init(ctypes.byref(physics), native, SIZE, 0)
        mem.w_block(GAME_BASE, game)
        result = ctypes.c_uint16()
        for case in range(args.cases):
            # Repeated calls use the updated shared seed, not independent RNGs.
            cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000)
            cpu.w_pc(rng_address)
            execution = machine.execute(10000)
            if execution.result is not end:
                raise RuntimeError('RNG did not return')
            status = lib.scr_physics_random(ctypes.byref(physics), ctypes.byref(result))
            if status != 0 or result.value != (cpu.r_reg(0)&65535) or sample != bytes(mem.r_block(GAME_BASE,SIZE)):
                raise AssertionError(f'RNG state/result case {case}')
        completed['shared_rng'] = args.cases
        addresses['shared_rng'] = rng_address
        print(f'PASS shared_rng: {args.cases} consecutive original-CPU/native state comparisons', flush=True)
        if args.trig:
            sine_address, = struct.unpack_from('>I', code, addresses['expected_heights'] - CODE_BASE + 8)
            cosine_address = locate(code, '3a3c4000207c', 0xe342)
            sample = bytearray(game)
            native = (ctypes.c_uint8 * SIZE).from_buffer(sample)
            physics = Physics()
            lib.scr_physics_init(ctypes.byref(physics), native, SIZE, 0)
            mem.w_block(GAME_BASE, game)
            result = ctypes.c_uint16()
            for cosine, address in enumerate((sine_address, cosine_address)):
                for angle in range(65536):
                    cpu.w_sr(0x2000)
                    cpu.w_sp(0x1f0000)
                    mem.w32(0x1f0000, 0x1000)
                    cpu.w_pc(address)
                    cpu.w_reg(0, angle)
                    execution = machine.execute(10000)
                    if execution.result is not end:
                        raise RuntimeError('trig routine did not return')
                    status = lib.scr_physics_trig(ctypes.byref(physics), angle, cosine, ctypes.byref(result))
                    if status != 0 or result.value != (cpu.r_reg(0) & 65535):
                        raise AssertionError(f'trig cosine={cosine} angle={angle:#x}')
                name = 'cosine' if cosine else 'sine'
                completed[name] = 65536
                print(f'PASS {name}: all 65536 original-CPU/native word comparisons', flush=True)
    finally:
        machine.traps.free(trap_id)
        machine.cleanup()
    report = {
        'oracle': 'machine68k 0.5.1 / Musashi 68000; recovered supplied HUNK',
        'hunk_sha256': hashlib.sha256(original_hunk).hexdigest(),
        'game_data_sha256': hashlib.sha256(game).hexdigest(),
        'native_library_sha256': hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
        'source_mode': 'supplied PAL Unleashed binary, timestep 39',
        'entry_registers': 'D0-D7/A0-A6 zero; isolated routine calls; no hardware startup',
        'comparison': 'all 408540 original game-state bytes after every call',
        'routine_addresses': {name: hex(addr) for name, addr in addresses.items()},
        'passed_cases': completed,
        'total_cases': sum(completed.values()),
        'limitations': ['Not a complete gameplay trace', 'No AROS or PPC64 execution',
                        'NTSC-specific timestep is not covered by this PAL binary'],
    }
    if args.output:
        args.output.write_text(json.dumps(report, indent=2) + '\n')


if __name__ == '__main__':
    main()
