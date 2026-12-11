"""Bounds and format checks using synthetic data, without original game files."""
import struct
import unittest
from inspect_whdload_slave import inspect_slave


def fixture():
    code = bytearray(64)
    code[:4] = bytes.fromhex('70ff4e75')
    code[4:12] = b'WHDLOADS'
    struct.pack_into('>HHIIH', code, 12, 10, 6, 0x80000, 0, 48)
    struct.pack_into('>H', code, 36, 52)
    code[52:57] = b'Test\0'
    return bytearray(struct.pack('>8I', 0x3f3, 0, 1, 0, 0, 16, 0x3e9, 16) + code + struct.pack('>I', 0x3f2))


class SlaveInspectorTest(unittest.TestCase):
    def test_offsets_are_file_and_hunk_relative(self):
        result = inspect_slave(fixture())
        self.assertEqual(result['code_bytes'], 64)
        self.assertEqual(result['whdload']['entry_code_offset'], '0x30')
        self.assertEqual(result['whdload']['entry_file_offset'], '0x50')
        self.assertEqual(result['whdload']['name'], 'Test')
        self.assertEqual(result['whdload']['base_memory_bytes'], 524288)

    def test_truncation_is_rejected_at_every_boundary(self):
        data = fixture()
        for end in range(len(data)):
            with self.subTest(end=end), self.assertRaises(ValueError):
                inspect_slave(data[:end])

    def test_unknown_layouts_and_bad_pointers_are_rejected(self):
        for offset, fmt, value in [(8, '>I', 2), (20, '>I', 1),
                                   (24, '>I', 0x3ea), (28, '>I', 0xffffffff),
                                   (56, '>H', 65), (68, '>H', 64)]:
            data = fixture()
            struct.pack_into(fmt, data, offset, value)
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                inspect_slave(data)


if __name__ == '__main__':
    unittest.main()
