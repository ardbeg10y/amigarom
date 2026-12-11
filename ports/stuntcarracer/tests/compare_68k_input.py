"""Compare translated input with the supplied recovered 68k executable.

Requires machine68k==0.5.1 and an unsanitized host shared library containing
scr_input.c. No original executable bytes are embedded here. Hardware addresses
are ordinary RAM inside the CPU emulator; no physical input devices are opened.
"""
import argparse
import ctypes
import hashlib
import json
import random
import struct
from pathlib import Path

from compare_68k_physics import BASES, CODE_BASE, GAME_BASE, SIZE, load_hunks


FIELDS = (
    ('wheel_movement_active', 0xd47e), ('race_start_timer', 0xd4df),
    ('local_velocity_z', 0xd630), ('post_wreck', 0xd5a2),
    ('acceleration_state', 0xd4a8), ('gas_input_intensity', 0xd3fa),
    ('gas_input_accumulator', 0xd3fb), ('steering_direction', 0xd4c6),
    ('race_active', 0xd470), ('gas_output_intensity', 0xd62b),
    ('gas_output_accumulator', 0xd62a),
)


class Player(ctypes.Structure):
    _fields_ = [(name, ctypes.c_uint8) for name, _ in FIELDS]


def unique(code, pattern):
    positions = [i for i in range(len(code)) if code.startswith(pattern, i)]
    if len(positions) != 1:
        raise ValueError(f'expected unique instruction signature, got {positions}')
    return CODE_BASE + positions[0]


def absolute(opcode, offset):
    return bytes.fromhex(opcode) + struct.pack('>I', GAME_BASE + offset)


def main():
    from machine68k import CPUType, Machine
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('hunk', type=Path)
    parser.add_argument('game_data', type=Path)
    parser.add_argument('native_library', type=Path)
    parser.add_argument('--cases', type=int, default=1000,
                        help='Additional random player-input cases beyond the exhaustive byte/flag grid')
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if args.cases < 0:
        parser.error('--cases must not be negative')
    hunk, game = args.hunk.read_bytes(), args.game_data.read_bytes()
    if len(game) != SIZE:
        raise ValueError('unexpected recovered game-data length')
    segments = load_hunks(hunk)
    code = segments[0]
    joy_address = unique(code, bytes.fromhex('48e718804204303900dff00c'))
    # Start after processPlayerInput's readControllerInput JSR, leaving the
    # original steering/throttle instructions untouched. The first short/word
    # branch and next timer load disambiguate other wheelMovementActive reads.
    player_address = unique(code, absolute('1039', 0xd47e) +
                            bytes.fromhex('6700002e') + absolute('1039', 0xd4df))
    tail = unique(code, absolute('13c1', 0xd62b) + absolute('13c2', 0xd62a))
    stop_address = tail + 12
    stop_offset = stop_address - CODE_BASE
    if code[stop_offset:stop_offset + 2] != bytes.fromhex('4eb9'):
        raise ValueError('expected updateTurboBoostSystem JSR at segment boundary')
    if code[player_address - CODE_BASE - 6:player_address - CODE_BASE - 4] != bytes.fromhex('4eb9'):
        raise ValueError('expected skipped readControllerInput JSR before player segment')
    lib = ctypes.CDLL(str(args.native_library.resolve()))
    lib.scr_input_decode_joystick.argtypes = [ctypes.c_uint16, ctypes.c_uint8]
    lib.scr_input_decode_joystick.restype = ctypes.c_uint8
    lib.scr_input_process_player.argtypes = [ctypes.c_uint8, ctypes.POINTER(Player)]
    lib.scr_input_process_player.restype = ctypes.c_int
    # 16 MiB RAM covers the 68000's absolute JOY1DAT/CIAA addresses. Those
    # addresses are test bytes in the emulator, not mapped host I/O registers.
    machine = Machine(CPUType.M68000, 16384)
    mem, cpu = machine.mem, machine.cpu
    for base, segment in zip(BASES, segments):
        mem.w_block(base, bytes(segment))
    mem.w_block(GAME_BASE, game)
    mem.w32(0, 0x1f0000); mem.w32(4, CODE_BASE)
    cpu.execute(cpu.pulse_reset())
    end = machine.create_execute_end('input boundary reached')
    trap = machine.traps.alloc(lambda opcode, pc: end)
    mem.w16(0x1000, 0xa000 | trap)
    # Replace only the first word of the trailing JSR in emulator RAM with a
    # test trap. It stops before turbo processing, which the native API excludes.
    mem.w16(stop_address, 0xa000 | trap)

    def call(address):
        cpu.w_sr(0x2000)
        cpu.w_sp(0x1f0000); mem.w32(0x1f0000, 0x1000)
        cpu.w_pc(address)
        execution = machine.execute(10000)
        if execution.result is not end:
            raise RuntimeError(f'input routine did not reach boundary: pc={cpu.r_pc():#x}')

    joystick_count = 0
    player_count = 0
    try:
        for reg in range(16):
            cpu.w_reg(reg, 0)
        for joy in range(65536):
            for fire_released in (False, True):
                cia = 0xff if fire_released else 0x7f
                mem.w16(0xdff00c, joy)
                mem.w8(0xbfe001, cia)
                mem.w8(0xbfe201, 0xff)
                call(joy_address)
                expected = mem.r8(GAME_BASE + 0xd18e)
                actual = lib.scr_input_decode_joystick(joy, cia)
                if actual != expected:
                    raise AssertionError(f'joystick {joy:#06x}, CIAA {cia:#04x}: native={actual:#04x}, CPU={expected:#04x}')
                if mem.r8(0xbfe201) != 0x7f:
                    raise AssertionError('original routine did not clear emulated CIAA data-direction bit 7')
                joystick_count += 1
        print(f'PASS joystick: {joystick_count} original-CPU/native byte comparisons', flush=True)
        rng = random.Random(0x1a6800064)
        # Every 8-bit velocity and every five-bit controller combination, with
        # the ordinary driving gates open. Additional random/boundary cases
        # cover countdown/wreck gates, sticky acceleration and wrap/sign bytes.
        cases = [(flags, (1, 0, velocity, 0, 0, 9, 37, 0xa5, 0x5a, 0xcc, 0xdd))
                 for flags in range(32) for velocity in range(256)]
        edge = (0, 1, 0x7f, 0x80, 0xff)
        for wheel in edge:
            for countdown in edge:
                for wreck in edge:
                    for acceleration in edge:
                        cases.append((0x0d, (wheel, countdown, 0x80, wreck, acceleration,
                                             0xfe, 0xff, 0xa5, 0x5a, 0xcc, 0xdd)))
        cases += [(rng.randrange(256), tuple(rng.randrange(256) for _ in FIELDS))
                  for _ in range(args.cases)]
        for index, (flags, values) in enumerate(cases):
            sample = bytearray(game)
            for (_, offset), value in zip(FIELDS, values):
                sample[offset] = value
            sample[0xd447] = flags
            mem.w_block(GAME_BASE, bytes(sample))
            for reg in range(16):
                cpu.w_reg(reg, 0)
            call(player_address)
            expected = bytes(mem.r_block(GAME_BASE, SIZE))
            player = Player(*values)
            if lib.scr_input_process_player(flags, ctypes.byref(player)) != 1:
                raise RuntimeError('native input routine rejected valid state')
            for name, offset in FIELDS:
                sample[offset] = getattr(player, name)
            if sample != expected:
                mismatches = [(hex(offset), sample[offset], expected[offset])
                              for offset in range(SIZE) if sample[offset] != expected[offset]]
                raise AssertionError(f'player case {index}: {mismatches[:12]}')
            player_count += 1
        print(f'PASS player input segment: {player_count} original-CPU/native complete-state comparisons', flush=True)
    finally:
        machine.traps.free(trap)
        machine.cleanup()
    report = {
        'oracle': 'machine68k 0.5.1 / Musashi 68000; supplied recovered HUNK',
        'hunk_sha256': hashlib.sha256(hunk).hexdigest(),
        'game_data_sha256': hashlib.sha256(game).hexdigest(),
        'native_library_sha256': hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
        'routine_addresses': {'readJoystickState': hex(joy_address),
                              'processPlayerInput_segment': hex(player_address),
                              'processPlayerInput_stop_before_turbo': hex(stop_address)},
        'emulated_ram_hardware_samples': {'JOY1DAT': '0xdff00c', 'CIAA_port_A': '0xbfe001',
                                         'CIAA_DDRA': '0xbfe201'},
        'memory_size_bytes': 16 * 1024 * 1024,
        'boundary_patch': {'address': hex(stop_address),
                           'original_jsr_bytes': bytes(code[stop_offset:stop_offset + 6]).hex(),
                           'effect': 'Emulator RAM test trap replaces only first JSR word; original input files unchanged'},
        'passed_cases': {'readJoystickState': joystick_count,
                         'processPlayerInput_segment': player_count},
        'total_cases': joystick_count + player_count,
        'comparison': 'joystick byte and emulated DDRA side effect; all 408540 game-state bytes after player segment',
        'limitations': ['No real hardware register accesses', 'No AROS or PPC64 execution',
                        'Player segment starts after readControllerInput and stops before updateTurboBoostSystem',
                        'RNG, controller polling/network sync and turbo boost are excluded from the player segment',
                        'Rawkey/serial handlers and menu scan are covered by source-semantics tests, not this CPU comparison'],
    }
    if args.output:
        args.output.write_text(json.dumps(report, indent=2) + '\n')


if __name__ == '__main__':
    main()
