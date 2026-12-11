"""Synthetic, independently constructed format fixtures; contains no original ROM data."""
import struct
import unittest
from rom_catalog import analyze, checksum, function_vectors, interleave, residents, swap16


def fixture(base=0xf80000):
    data = bytearray(8192)
    off = 0x80
    struct.pack_into('>HIIBBBbIII', data, off, 0x4afc, base + off,
                     base + 0x300, 0x80, 1, 9, -5, base + 0x100,
                     base + 0x140, base + 0x200)
    data[0x100:0x10c] = b'test.device\0'
    data[0x140:0x152] = b'test.device 1.0\r\n\0'
    struct.pack_into('>IIII', data, 0x200, 64, base + 0x220, 0, base + 0x240)
    return data


class FormatTests(unittest.TestCase):
    def test_carry_checksum_and_corruption(self):
        self.assertEqual(checksum(bytes.fromhex('ffffffff00000001')), 1)
        data = bytearray(8192)
        struct.pack_into('>I', data, 100, 0x12345678)
        struct.pack_into('>I', data, 104, checksum(data) ^ 0xffffffff)
        self.assertEqual(checksum(data), 0xffffffff)
        data[300] = 1
        self.assertNotEqual(checksum(data), 0xffffffff)

    def test_resident_layout_and_signed_priority(self):
        data = fixture()
        self.assertEqual(len(data), 8192)
        rs = residents(data)
        self.assertEqual(len(rs), 1)
        self.assertEqual(rs[0]['name'], 'test.device')
        self.assertEqual(rs[0]['priority'], -5)
        self.assertEqual(rs[0]['autoinit']['init_routine'], '0xf80240')

    def test_reject_signature_and_invalid_pointers(self):
        data = fixture()
        struct.pack_into('>I', data, 0x80 + 14, 0xfffffffe)
        self.assertEqual(residents(data), [])
        self.assertEqual(residents(b'\x4a\xfc' * 4096), [])

    def test_split_widths_and_swap(self):
        data = bytes(range(16))
        self.assertEqual(interleave(data[0::2], data[1::2], 1), data)
        self.assertEqual(interleave(b'\0\1\4\5', b'\2\3\6\7', 2), bytes(range(8)))
        self.assertEqual(swap16(swap16(data)), data)

    def test_relative_and_absolute_vector_tables(self):
        data = bytearray(64)
        struct.pack_into('>hhhh', data, 0, -1, 20, 30, -1)
        info = function_vectors(data, 0x1000, 0x1000)
        self.assertEqual(info['status'], 'terminated')
        self.assertEqual([v['lvo'] for v in info['entries']], [-6, -12])
        self.assertEqual([v['target'] for v in info['entries']], ['0x1014', '0x101e'])
        struct.pack_into('>IIi', data, 16, 0x1020, 0, -1)
        info = function_vectors(data, 0x1010, 0x1000)
        self.assertEqual(info['encoding'], 'absolute32')
        self.assertEqual(info['count'], 2)
        self.assertIsNone(info['entries'][1]['target'])
        self.assertEqual(function_vectors(data, 0, 0x1000)['status'], 'unmapped')

    def test_header_footer(self):
        data = fixture()
        struct.pack_into('>HHI', data, 0, 0x1114, 0x4ef9, 0xf800d2)
        struct.pack_into('>I8H', data, len(data) - 20, len(data), *range(0x18, 0x20))
        info = analyze(data)
        self.assertEqual(info['boot_header']['absolute_jump'], '0xf800d2')
        self.assertTrue(info['footer']['size_matches'])
        self.assertTrue(info['footer']['standard_tail'])


if __name__ == '__main__':
    unittest.main()
