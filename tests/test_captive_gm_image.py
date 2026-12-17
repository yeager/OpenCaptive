import struct
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from verify_captive_gm_map import load_gm_image


class GmImageTest(unittest.TestCase):
    def test_unpacked_module(self):
        image = bytearray(80)
        image[0x25:0x28] = bytes.fromhex("b8cf02")
        header = bytearray(32)
        header[:2] = b"MZ"
        struct.pack_into("<H", header, 8, 2)
        self.assertEqual(load_gm_image(header + image), image)

    def test_rejects_invalid_modules(self):
        for data in (b"", b"MZ", bytes(64), b"MZ" + bytes(62)):
            with self.subTest(data=data), self.assertRaises(ValueError):
                load_gm_image(data)
        header = bytearray(96)
        header[:2] = b"MZ"
        struct.pack_into("<H", header, 8, 2)
        with self.assertRaises(ValueError):
            load_gm_image(header)

    def test_packed_dispatch(self):
        header = bytearray(32)
        header[:2] = b"MZ"
        header[28:32] = b"LZ91"
        with patch("verify_captive_gm_map.unpack_lzexe", return_value=b"module") as unpack:
            self.assertEqual(load_gm_image(header), b"module")
            unpack.assert_called_once_with(header)


if __name__ == "__main__":
    unittest.main()
