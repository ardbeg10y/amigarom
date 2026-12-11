"""Build a small RDB hard disk from a native OFS partition, without proprietary code."""
from pathlib import Path
import argparse
import hashlib
import json
import struct
import subprocess

def set32(block, index, value):
    struct.pack_into('>I', block, index * 4, value & 0xffffffff)

def block(kind):
    b = bytearray(512)
    b[:4] = kind
    set32(b, 1, 64)
    set32(b, 3, 7)
    return b

def finish(b):
    set32(b, 2, 0)
    set32(b, 2, -sum(struct.unpack_from('>64I', b)))
    assert sum(struct.unpack_from('>64I', b)) & 0xffffffff == 0
    return b

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--disk-dir', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--copytoafs', type=Path, required=True)
    parser.add_argument('--install-bootblock', type=Path, required=True)
    parser.add_argument('--cylinders', type=int, default=512)
    parser.add_argument('--volume-name', default='AROS-Native')
    parser.add_argument('--dos-name', default='DH0')
    parser.add_argument('--no-bootable', action='store_true')
    args = parser.parse_args()
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    heads, sectors, cylinders = 4, 32, args.cylinders
    if not 4 <= cylinders <= 65535:
        parser.error('--cylinders must be in 4..65535')
    cylblocks = heads * sectors
    part_sectors = (cylinders - 1) * cylblocks
    partition = out / 'partition.ofs'
    subprocess.run([str(args.copytoafs), str(partition), '--type', 'OFS', '--name', args.volume_name, '--size', str(part_sectors), str(args.disk_dir.resolve())], check=True)
    subprocess.run([str(args.install_bootblock), str(partition)], check=True)
    rdb = block(b'RDSK')
    for i, value in {4:512, 5:7, 6:0xffffffff, 7:1, 8:0xffffffff, 9:0xffffffff,
                     16:cylinders, 17:sectors, 18:heads, 19:1, 20:cylinders - 1,
                     24:cylinders - 1, 25:cylinders - 1, 26:3,
                     32:0, 33:cylblocks - 1, 34:1, 35:cylinders - 1,
                     36:cylblocks, 38:1}.items():
        set32(rdb, i, value)
    rdb[160:168] = b'AROS    '
    rdb[168:184] = b'Native boot test'
    rdb[184:188] = b'0001'
    part = block(b'PART')
    set32(part, 4, 0xffffffff)
    set32(part, 5, 0 if args.no_bootable else 1)  # PBFF_BOOTABLE
    dos_bytes = args.dos_name.encode('ascii')
    if not 1 <= len(dos_bytes) <= 30:
        parser.error('--dos-name must be 1..30 ASCII chars')
    part[36] = len(dos_bytes)
    part[37:37 + len(dos_bytes)] = dos_bytes
    # Conventional RDB partitions boot through DOS, not a raw-device boot block.
    env = [16, 128, 0, heads, 1, sectors, 2, 0, 1, 1, cylinders - 1,
           30, 1, 0x1fe00, 0x7ffffffe, 10, 0x444f5300, 0, 0, 0]
    for i, value in enumerate(env):
        set32(part, 32 + i, value)
    image = out / 'native-test.hdf'
    with image.open('wb') as stream:
        stream.truncate(cylinders * cylblocks * 512)
        stream.seek(0)
        stream.write(finish(rdb))
        stream.write(finish(part))
        stream.seek(cylblocks * 512)
        stream.write(partition.read_bytes())
    metadata = {'image': image.name, 'sha256': hashlib.sha256(image.read_bytes()).hexdigest(),
                'geometry': {'cylinders': cylinders, 'heads': heads, 'sectors': sectors},
                'partition_offset': cylblocks * 512, 'partition_size': part_sectors * 512,
                'partition_name': 'DH0', 'dos_type': 'DOS0/OFS',
                'format_authority': 'AROS compiler/include/devices/hardblocks.h and dos/filehandler.h'}
    (out / 'image.json').write_text(json.dumps(metadata, indent=2), encoding='utf-8')
    print(json.dumps(metadata, indent=2))

if __name__ == '__main__':
    main()
