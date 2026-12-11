"""Compare native audio operations with the supplied game's 68000 instructions.

Requires machine68k==0.5.1 and a host shared library containing scr_audio.c.
Caller supplies the original embedded HUNK and recovered game data. Hardware
register writes are captured in plain memory, not presented as real Paula IO.
No original executable or sample bytes are embedded in this script.
"""
import argparse
import ctypes
import hashlib
import json
import random
import struct
from pathlib import Path

from compare_68k_physics import BASES, CODE_BASE, GAME_BASE, SIZE, load_hunks, locate

BANK_BYTES = 46482
ENGINE_BYTES = 3172
DOWNSAMPLED_BYTES = 3200


class Sample(ctypes.Structure):
    _fields_ = [('bank_offset', ctypes.c_uint32), ('length_words', ctypes.c_uint16),
                ('period', ctypes.c_uint16), ('volume', ctypes.c_uint16),
                ('channel', ctypes.c_uint16)]


class Channel(ctypes.Structure):
    _fields_ = [('samples', ctypes.POINTER(ctypes.c_uint8)),
                ('length_bytes', ctypes.c_uint32), ('period', ctypes.c_uint16),
                ('volume', ctypes.c_uint16), ('position_q32', ctypes.c_uint64),
                ('active', ctypes.c_uint8), ('loop', ctypes.c_uint8)]


class Audio(ctypes.Structure):
    _fields_ = [('bank', ctypes.c_uint8 * BANK_BYTES),
                ('engine_downsampled', ctypes.c_uint8 * DOWNSAMPLED_BYTES),
                ('engine_offsets', ctypes.c_uint32 * 8),
                ('engine_words', ctypes.c_uint16 * 8),
                ('sample', Sample * 8), ('channel', Channel * 4),
                ('clock_hz', ctypes.c_uint32), ('output_rate', ctypes.c_uint32)]


class Pitch(ctypes.Structure):
    _fields_ = [('accumulator', ctypes.c_uint16), ('delta', ctypes.c_uint16),
                ('noise', ctypes.c_uint8), ('game_exit', ctypes.c_uint8)]


class Command(ctypes.Structure):
    _fields_ = [('period', ctypes.c_uint16), ('level', ctypes.c_uint8),
                ('stop', ctypes.c_uint8)]


def unique_pattern(code, pattern):
    positions = [i for i in range(len(code)) if code.startswith(pattern, i)]
    if len(positions) != 1:
        raise ValueError(f'expected one matching routine, found {positions}')
    return positions[0]


def main():
    from machine68k import CPUType, Machine
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('hunk', type=Path)
    parser.add_argument('game_data', type=Path)
    parser.add_argument('native_library', type=Path)
    parser.add_argument('--cases', type=int, default=2000)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if args.cases < 1 or args.cases > 100000:
        parser.error('--cases must be 1..100000')
    original_hunk = args.hunk.read_bytes()
    segments = load_hunks(original_hunk)
    game = args.game_data.read_bytes()
    if len(game) != SIZE:
        raise ValueError('unexpected recovered game-data size')
    code = segments[0]
    # Read the actual relocated instruction operands. The original routine is
    # identified by its engine length and instruction sequence, not invented
    # load addresses for the sample arrays.
    engine_offset = unique_pattern(code, bytes.fromhex('2c3c00000c64227c'))
    if code[engine_offset + 12:engine_offset + 14] != bytes.fromhex('247c'):
        raise ValueError('unexpected engine generation prologue')
    downsampled, = struct.unpack_from('>I', code, engine_offset + 8)
    engine_source, = struct.unpack_from('>I', code, engine_offset + 14)
    if code[engine_offset + 18:engine_offset + 26] != bytes.fromhex('2a3c000000062a7c'):
        raise ValueError('unexpected engine loop-count/parameter pointer instructions')
    parameters, = struct.unpack_from('>I', code, engine_offset + 26)
    if parameters != GAME_BASE + 0xd74:
        raise ValueError('unexpected relocated engine parameter table')
    bank_base = engine_source - 43310
    if not (BASES[5] <= bank_base < engine_source < downsampled and
            downsampled + DOWNSAMPLED_BYTES <= BASES[5] + len(segments[5])):
        raise ValueError('sample locations do not fit the supplied ChipBSS segment')
    pitch_address = locate(code, '3039', 0xd534,
                           bytes.fromhex('d079') + struct.pack('>I', GAME_BASE + 0xd4f4))
    delta_address = locate(code, '1039', 0xd47e,
                           after=(10, bytes.fromhex('303c00001039') +
                                  struct.pack('>I', GAME_BASE + 0xd447)))
    addresses = {'generate_engine_samples': CODE_BASE + engine_offset,
                 'vertical_blank_pitch_section': pitch_address,
                 'update_engine_audio_pitch': delta_address}
    lib = ctypes.CDLL(str(args.native_library.resolve()))
    lib.scr_audio_init.argtypes = [ctypes.POINTER(Audio), ctypes.POINTER(ctypes.c_uint8),
                                  ctypes.c_size_t, ctypes.c_uint32, ctypes.c_uint32]
    lib.scr_audio_engine_tick.argtypes = [ctypes.POINTER(Pitch), ctypes.POINTER(Command)]
    lib.scr_audio_update_engine_delta.argtypes = [ctypes.POINTER(Pitch), ctypes.c_uint8,
                                                ctypes.c_uint8, ctypes.c_uint16]
    original = (ctypes.c_uint8 * SIZE).from_buffer_copy(game)
    audio = Audio()
    if lib.scr_audio_init(ctypes.byref(audio), original, SIZE, 3546895, 48000) != 0:
        raise RuntimeError('native audio init failed')
    # A 16 MiB address space also captures custom-register writes at 0xdffxxx.
    # Those locations are ordinary bytes here; device behavior is not emulated.
    machine = Machine(CPUType.M68000, 16384)
    mem, cpu = machine.mem, machine.cpu
    for base, data in zip(BASES, segments):
        mem.w_block(base, bytes(data))
    mem.w_block(GAME_BASE, game)
    mem.w32(0, 0x1f0000)
    mem.w32(4, CODE_BASE)
    cpu.execute(cpu.pulse_reset())
    end = machine.create_execute_end('audio routine returned')
    trap = machine.traps.alloc(lambda opcode, pc: end)
    mem.w16(0x1000, 0xa000 | trap)

    def execute(address):
        for register in range(16):
            cpu.w_reg(register, 0)
        cpu.w_sr(0x2000)
        cpu.w_sp(0x1f0000)
        mem.w32(0x1f0000, 0x1000)
        cpu.w_pc(address)
        result = machine.execute(1000000)
        if result.result is not end:
            raise RuntimeError(f'audio routine did not return: pc={cpu.r_pc():#x}')

    try:
        first_sample_address, = struct.unpack_from('>I', game, 0xcfca)
        first_offset = first_sample_address - 0xe700
        converted = bytes(value ^ 0x80 for value in game[first_offset:first_offset + BANK_BYTES])
        if bytes(audio.bank) != converted:
            raise AssertionError('native sample conversion disagrees with the XOR precondition')
        # generateEngineSamples is called after the original XOR conversion;
        # seed that exact precondition and run the unmodified recovered routine.
        mem.w_block(bank_base, converted)
        mem.w_block(downsampled, bytes(DOWNSAMPLED_BYTES))
        execute(addresses['generate_engine_samples'])
        expected_downsampled = bytes(mem.r_block(downsampled, DOWNSAMPLED_BYTES))
        if bytes(audio.engine_downsampled) != expected_downsampled:
            differing = [i for i, (a, b) in enumerate(zip(audio.engine_downsampled, expected_downsampled)) if a != b]
            raise AssertionError(f'{len(differing)} engine-buffer byte mismatches: {differing[:16]}')
        expected_levels = []
        for level in range(8):
            pointer = mem.r32(parameters + level * 8)
            words = mem.r32(parameters + level * 8 + 4)
            native_pointer = (bank_base if level == 0 else downsampled) + audio.engine_offsets[level]
            if pointer != native_pointer or words != audio.engine_words[level]:
                raise AssertionError(f'engine level {level}: pointer/word count differs')
            expected_levels.append({'pointer': hex(pointer), 'length_words': words})
        if mem.r32(GAME_BASE + 0xd03a) != engine_source or mem.r32(GAME_BASE + 0xd03e) != ENGINE_BYTES:
            raise AssertionError('engine descriptor pointer or byte length differs')
        print('PASS generateEngineSamples: all 3200 destination bytes, 8 descriptors and engine pointer/size', flush=True)
        rng = random.Random(0xa0d1068)
        edge_words = (0, 1, 0x7f, 0x80, 0xff, 0x100, 0x7fff, 0x8000, 0xfffe, 0xffff)
        stops = 0
        for case in range(args.cases):
            if case < len(edge_words) ** 2:
                accumulator = edge_words[case // len(edge_words)]
                delta = edge_words[case % len(edge_words)]
            else:
                accumulator, delta = rng.randrange(65536), rng.randrange(65536)
            noise = rng.randrange(256)
            game_exit = rng.choice((0, 1, 0x80, 0xff))
            pitch = Pitch(accumulator, delta, noise, game_exit)
            command = Command()
            mem.w16(GAME_BASE + 0xd534, accumulator)
            mem.w16(GAME_BASE + 0xd4f4, delta)
            mem.w8(GAME_BASE + 0x4cf46, noise)
            mem.w8(GAME_BASE + 0xd463, game_exit)
            mem.w16(0xdff096, 0)
            mem.w16(0xdff09a, 0)
            execute(pitch_address)
            if lib.scr_audio_engine_tick(ctypes.byref(pitch), ctypes.byref(command)) != 0:
                raise RuntimeError('native pitch tick rejected valid input')
            if pitch.accumulator != mem.r16(GAME_BASE + 0xd534):
                raise AssertionError(f'pitch case {case}: accumulator differs')
            stopped = mem.r16(0xdff096) == 1 and mem.r16(0xdff09a) == 0x80
            if bool(command.stop) != stopped:
                raise AssertionError(f'pitch case {case}: stop decision differs')
            if stopped:
                stops += 1
            else:
                expected_pointer = int(expected_levels[command.level]['pointer'], 16)
                if (command.period != mem.r16(GAME_BASE + 0xcfc8) or
                        expected_pointer != mem.r32(0xdff0a0) or
                        audio.engine_words[command.level] != mem.r16(0xdff0a4)):
                    raise AssertionError(f'pitch case {case}: period/bank differs, '
                                         f'acc={accumulator:#x} delta={delta:#x} noise={noise:#x}')
        print(f'PASS VBlank pitch section: {args.cases} original-CPU/native outputs ({stops} stops)', flush=True)
        for case in range(args.cases):
            accumulator = edge_words[case] if case < len(edge_words) else rng.randrange(65536)
            velocity = edge_words[case] if case < len(edge_words) else rng.randrange(65536)
            movement = rng.choice((0, 1, 0x7f, 0x80, 0xff))
            flags = rng.randrange(256)
            pitch = Pitch(accumulator, rng.randrange(65536), rng.randrange(256), 0)
            mem.w16(GAME_BASE + 0xd534, accumulator)
            mem.w16(GAME_BASE + 0xd630, velocity)
            mem.w8(GAME_BASE + 0xd47e, movement)
            mem.w8(GAME_BASE + 0xd447, flags)
            execute(delta_address)
            if lib.scr_audio_update_engine_delta(ctypes.byref(pitch), movement, flags, velocity) != 0:
                raise RuntimeError('native engine delta rejected valid input')
            if pitch.delta != mem.r16(GAME_BASE + 0xd4f4) or pitch.noise != mem.r8(GAME_BASE + 0x4cf46):
                raise AssertionError(f'engine delta case {case}: native delta={pitch.delta:#x} '
                                     f'original={mem.r16(GAME_BASE + 0xd4f4):#x}, '
                                     f'accumulator={accumulator:#x} velocity={velocity:#x} '
                                     f'movement={movement:#x} flags={flags:#x}')
        print(f'PASS updateEngineAudioPitch: {args.cases} original-CPU/native delta/noise outputs', flush=True)
    finally:
        machine.traps.free(trap)
        machine.cleanup()
    report = {
        'oracle': 'machine68k 0.5.1 / Musashi 68000; supplied recovered HUNK instructions',
        'hunk_sha256': hashlib.sha256(original_hunk).hexdigest(),
        'game_data_sha256': hashlib.sha256(game).hexdigest(),
        'native_library_sha256': hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
        'routine_addresses': {name: hex(address) for name, address in addresses.items()},
        'relocated_sample_bank': hex(bank_base),
        'relocated_original_engine': hex(engine_source),
        'relocated_downsampled_engine': hex(downsampled),
        'relocated_engine_parameter_table': hex(parameters),
        'engine_generation': {'compared_destination_bytes': DOWNSAMPLED_BYTES,
                              'compared_descriptors': 8,
                              'descriptor_pointer_and_size_match': True,
                              'levels': expected_levels},
        'pitch_comparisons': args.cases,
        'pitch_stops': stops,
        'pitch_delta_comparisons': args.cases,
        'total_cpu_invocations': 1 + 2 * args.cases,
        'random_seed': '0xa0d1068',
        'limitations': [
            'Engine generation is seeded after signed-sample conversion; original XOR loop is not executed',
            'Isolated routines with zeroed entry registers, not a complete gameplay trace',
            'VBlank pitch section only; other VBlank tasks are not executed',
            'updateEngineAudioPitch compares delta/noise only; the original also advances shared RNG state',
            'Custom register writes captured as memory; no Paula DMA/IRQ or analog audio behavior',
            'Host PCM mixer and AHI device backend are outside this CPU comparison',
            'No AROS or PPC64 runtime execution',
        ],
    }
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, indent=2) + '\n')


if __name__ == '__main__':
    main()
