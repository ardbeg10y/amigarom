"""Compare native extraction with a Python translation of the 68k loader.

Usage: python check_disk_output.py path/to/Disk.1 path/to/native-game-data.bin
Reads caller-supplied game files; no original data is bundled with this test.
This compares implementations, not native game execution.
"""
import hashlib
import json
import struct
import sys
from pathlib import Path


def decode(disk):
    if len(disk) != 468480:
        raise ValueError('expected 468480-byte disk')
    if disk[0x2c00:0x2c04] == bytes.fromhex('6000007a'):
        seed = 0x59f3a592
        values = []
        for encrypted, in struct.iter_unpack('>I', disk[0xe898:0xe898 + 408544]):
            seed = (seed * 2) % (1 << 32)
            if bool(seed & (1 << 5)) != bool(seed & (1 << 27)):
                seed = (seed + 1) % (1 << 32)
            plain = (encrypted + seed) % (1 << 32)
            values.append(plain)
            seed = (seed + plain) % (1 << 32)
        result = struct.pack('>' + 'I' * len(values), *values)[4:]
    else:
        result = disk[0xdc00:0xdc00 + 408540]
    if result[:4] != bytes.fromhex('207c0000'):
        raise ValueError('unrecognized decoded header')
    return result


if __name__ == '__main__':
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    disk = Path(sys.argv[1]).read_bytes()
    native = Path(sys.argv[2]).read_bytes()
    expected = decode(disk)
    if native != expected:
        raise SystemExit('Native output differs from reference translation')
    print(json.dumps({
        'disk_sha256': hashlib.sha256(disk).hexdigest(),
        'native_data_sha256': hashlib.sha256(native).hexdigest(),
        'bytes_compared': len(native),
        'native_matches_reference': True,
    }, indent=2))
