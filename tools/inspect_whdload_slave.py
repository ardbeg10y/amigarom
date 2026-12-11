"""Read a single-code-hunk WHDLoad slave without executing it.

This deliberately supports the small, relocation-free layout in the supplied
StuntTrackRacer installer. Other HUNK layouts fail instead of being guessed.
Offsets in the output refer to original file bytes or the code-hunk payload,
never to host pointers. This is an inspector, not a game port or emulator.
"""
import argparse
import hashlib
import json
import struct
from pathlib import Path


def inspect_slave(data):
    def read(fmt, offset):
        size = struct.calcsize(fmt)
        if offset < 0 or offset + size > len(data):
            raise ValueError(f"truncated field at file offset {offset:#x}")
        return struct.unpack_from(fmt, data, offset)[0]

    if read('>I', 0) != 0x3F3:
        raise ValueError('not an Amiga HUNK_HEADER')
    if read('>I', 4) != 0:
        raise ValueError('resident-name tables are unsupported')
    if tuple(read('>I', n) for n in (8, 12, 16)) != (1, 0, 0):
        raise ValueError('only a single code hunk is supported')
    allocation = read('>I', 20)
    if allocation & 0xC0000000:
        raise ValueError('hunk memory attributes are unsupported')
    if read('>I', 24) != 0x3E9:
        raise ValueError('expected HUNK_CODE')
    code_size = read('>I', 28) * 4
    code_end = 32 + code_size
    if allocation * 4 < code_size:
        raise ValueError('code exceeds hunk allocation')
    if code_end + 4 != len(data) or read('>I', code_end) != 0x3F2:
        raise ValueError('expected one complete code hunk and HUNK_END only')
    code = data[32:code_end]
    if len(code) < 42 or code[4:12] != b'WHDLOADS':
        raise ValueError('missing WHDLoad header signature')
    version = read('>H', 32 + 12)
    if version < 10:
        raise ValueError('header versions below 10 are unsupported')

    def word(offset):
        return read('>H', 32 + offset)

    def longword(offset):
        return read('>I', 32 + offset)

    def relative_string(offset):
        pos = word(offset)
        if pos == 0:
            return None
        if pos >= len(code):
            raise ValueError('relative string pointer outside code hunk')
        end = code.find(b'\0', pos)
        if end < 0:
            raise ValueError('unterminated header string')
        return code[pos:end].decode('latin-1')

    entry = word(24)
    if entry < 42 or entry >= len(code) or entry % 2:
        raise ValueError('invalid slave entry offset')
    return {
        'sha256': hashlib.sha256(data).hexdigest(),
        'file_bytes': len(data),
        'format': 'Amiga HUNK; one relocation-free code hunk',
        'code_file_offset': 32,
        'code_bytes': code_size,
        'code_sha256': hashlib.sha256(code).hexdigest(),
        'whdload': {
            'version': version,
            'flags_raw': hex(word(14)),
            'base_memory_bytes': longword(16),
            'exec_install_raw': longword(20),
            'entry_code_offset': hex(entry),
            'entry_file_offset': hex(32 + entry),
            'current_directory': relative_string(26),
            'dont_cache_raw': word(28),
            'debug_key_raw': code[30],
            'exit_key_raw': code[31],
            'expansion_memory_bytes': longword(32),
            'name': relative_string(36),
            'copyright': relative_string(38),
            'info': relative_string(40),
        },
        'limitations': [
            'Header parsing establishes declarations, not runtime behavior.',
            'CPU identification requires separate code or format evidence.',
            'Contains no reconstruction of the external game disk.',
        ],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('slave', type=Path)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--code-output', type=Path)
    args = parser.parse_args()
    data = args.slave.read_bytes()
    try:
        result = inspect_slave(data)
    except ValueError as error:
        parser.exit(2, f'{error}\n')
    result['source_path'] = str(args.slave.resolve())
    if args.code_output:
        args.code_output.parent.mkdir(parents=True, exist_ok=True)
        args.code_output.write_bytes(data[32:32 + result['code_bytes']])
    output = json.dumps(result, indent=2, ensure_ascii=True) + '\n'
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(output, encoding='utf-8')
    else:
        print(output, end='')


if __name__ == '__main__':
    main()
