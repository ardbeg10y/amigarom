"""Generate physical EPROM/Flash images and layout manifest from a packaged Kickstart."""

import argparse
import hashlib
import json
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[1]
BANK_SIZE = 512 * 1024


def byteswap16(data: bytes) -> bytes:
    """Swap bytes within each 16-bit word for standard EPROM programmers."""
    if len(data) % 2:
        raise ValueError('Data length must be even for 16-bit byte swap')
    arr = bytearray(data)
    arr[0::2], arr[1::2] = data[1::2], data[0::2]
    return bytes(arr)


def split_32bit_hilo(data: bytes) -> tuple[bytes, bytes]:
    """Split 32-bit big-endian ROM into HI (D31..D16) and LO (D15..D0) 16-bit banks."""
    if len(data) % 4:
        raise ValueError('Data length must be a multiple of 4 for 32-bit split')
    hi = bytearray()
    lo = bytearray()
    for i in range(0, len(data), 4):
        hi.extend(data[i:i + 2])
        lo.extend(data[i + 2:i + 4])
    return bytes(hi), bytes(lo)


def split_8bit_evenodd(data: bytes) -> tuple[bytes, bytes]:
    """Split 16-bit ROM into EVEN (D15..D8) and ODD (D7..D0) 8-bit EPROM images."""
    return data[0::2], data[1::2]


def write_bin(out_dir: Path, rel_path: str, data: bytes, description: str, records: list):
    target = out_dir / rel_path
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(data)
    records.append({
        'file': rel_path,
        'bytes': len(data),
        'sha256': hashlib.sha256(data).hexdigest(),
        'description': description,
    })


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package', type=Path, default=ROOT / 'artifacts/universal-kickstart-r6',
                        help='Packaged Kickstart directory containing aros-universal-kickstart.rom and aros-cdtv-kickstart.rom')
    parser.add_argument('--output', type=Path, default=None,
                        help='Output directory (defaults to <package>/physical-roms)')
    args = parser.parse_args()

    pkg = args.package.resolve()
    out = args.output.resolve() if args.output else (pkg / 'physical-roms')
    gen_data = (pkg / 'aros-universal-kickstart.rom').read_bytes()
    cdtv_data = (pkg / 'aros-cdtv-kickstart.rom').read_bytes()
    if len(gen_data) != 2 * BANK_SIZE or len(cdtv_data) != 2 * BANK_SIZE:
        raise ValueError('Expected 1 MiB combined ROM images')

    gen_ext, gen_rom = gen_data[:BANK_SIZE], gen_data[BANK_SIZE:]
    cdtv_ext, cdtv_rom = cdtv_data[:BANK_SIZE], cdtv_data[BANK_SIZE:]
    records = []

    # 16-bit single-socket targets (A500 rev 6A+, A500+, A600, A2000): 27C400 / 27C800
    write_bin(out, '16bit-single/aros-rom-f8-raw.bin', gen_rom,
              'Main 512 KiB bank (0xF80000), raw big-endian', records)
    write_bin(out, '16bit-single/aros-rom-f8-byteswap16.bin', byteswap16(gen_rom),
              'Main 512 KiB bank (0xF80000) for 27C400 (16-bit byte-swapped)', records)
    write_bin(out, '16bit-single/aros-ext-e0-raw.bin', gen_ext,
              'Extension 512 KiB bank (0xE00000), raw big-endian', records)
    write_bin(out, '16bit-single/aros-ext-e0-byteswap16.bin', byteswap16(gen_ext),
              'Extension 512 KiB bank (0xE00000) for 27C400 (16-bit byte-swapped)', records)
    write_bin(out, '16bit-single/aros-1mb-e0f8-byteswap16.bin', byteswap16(gen_data),
              'Combined 1 MiB (0xE00000 + 0xF80000) for 27C800 / CD32 U6A (16-bit byte-swapped)', records)

    # 32-bit dual-socket targets (A1200 U6A/U6B, A3000/A4000/A4000T U180/U181): 2x 27C400 / 2x 27C800
    rom_hi, rom_lo = split_32bit_hilo(gen_rom)
    ext_hi, ext_lo = split_32bit_hilo(gen_ext)
    comb_hi, comb_lo = split_32bit_hilo(gen_data)
    write_bin(out, '32bit-dual/aros-rom-f8-hi-byteswap16.bin', byteswap16(rom_hi),
              '32-bit HI (D31..D16, U6A/U180) main 512 KiB bank (256 KiB half, byte-swapped)', records)
    write_bin(out, '32bit-dual/aros-rom-f8-lo-byteswap16.bin', byteswap16(rom_lo),
              '32-bit LO (D15..D0, U6B/U181) main 512 KiB bank (256 KiB half, byte-swapped)', records)
    write_bin(out, '32bit-dual/aros-ext-e0-hi-byteswap16.bin', byteswap16(ext_hi),
              '32-bit HI (D31..D16, U6A/U180) ext 512 KiB bank (256 KiB half, byte-swapped)', records)
    write_bin(out, '32bit-dual/aros-ext-e0-lo-byteswap16.bin', byteswap16(ext_lo),
              '32-bit LO (D15..D0, U6B/U181) ext 512 KiB bank (256 KiB half, byte-swapped)', records)
    write_bin(out, '32bit-dual/aros-1mb-e0f8-hi-byteswap16.bin', byteswap16(comb_hi),
              '32-bit HI (D31..D16, U6A/U180) combined 1 MiB (512 KiB half for 27C400/27C800, byte-swapped)', records)
    write_bin(out, '32bit-dual/aros-1mb-e0f8-lo-byteswap16.bin', byteswap16(comb_lo),
              '32-bit LO (D15..D0, U6B/U181) combined 1 MiB (512 KiB half for 27C400/27C800, byte-swapped)', records)

    # CDTV 8-bit even/odd + 16-bit (0xF00000 + 0xF80000)
    cdtv_rom_even, cdtv_rom_odd = split_8bit_evenodd(cdtv_rom)
    cdtv_ext_even, cdtv_ext_odd = split_8bit_evenodd(cdtv_ext)
    write_bin(out, 'cdtv/aros-cdtv-rom-f8-byteswap16.bin', byteswap16(cdtv_rom),
              'CDTV main 512 KiB bank (0xF80000, 16-bit byte-swapped)', records)
    write_bin(out, 'cdtv/aros-cdtv-ext-f0-byteswap16.bin', byteswap16(cdtv_ext),
              'CDTV ext 512 KiB bank (0xF00000, 16-bit byte-swapped)', records)
    write_bin(out, 'cdtv/aros-cdtv-rom-f8-even-u34.bin', cdtv_rom_even,
              'CDTV main bank even bytes (D15..D8, U34)', records)
    write_bin(out, 'cdtv/aros-cdtv-rom-f8-odd-u35.bin', cdtv_rom_odd,
              'CDTV main bank odd bytes (D7..D0, U35)', records)
    write_bin(out, 'cdtv/aros-cdtv-ext-f0-even.bin', cdtv_ext_even,
              'CDTV ext bank even bytes (0xF00000, D15..D8)', records)
    write_bin(out, 'cdtv/aros-cdtv-ext-f0-odd.bin', cdtv_ext_odd,
              'CDTV ext bank odd bytes (0xF00000, D7..D0)', records)

    manifest = {
        'package': str(pkg),
        'a1000_note': 'Original A1000 256 KiB WCS cannot hold the 1 MiB (2x512 KiB) universal ROM; A1000 requires a 512 KiB/1 MiB Kickstart adapter or ReKick.',
        'images': records,
    }
    (out / 'physical-manifest.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    print(f'Wrote {len(records)} physical ROM images to {out}')


if __name__ == '__main__':
    main()
