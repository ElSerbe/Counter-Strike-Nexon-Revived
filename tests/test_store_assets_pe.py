import struct
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import export_shop_assets as shop
from pe_image import read_pe32


IMAGE_BASE = 0x10000000


def make_dll():
    image = bytearray(0x600)
    image[:2] = b"MZ"
    struct.pack_into("<I", image, 0x3C, 0x80)
    struct.pack_into("<4sHH12xH", image, 0x80, b"PE\0\0", 0x14C, 2, 0xE0)
    optional = 0x98
    struct.pack_into("<H", image, optional, 0x10B)
    struct.pack_into("<I", image, optional + 28, IMAGE_BASE)
    struct.pack_into("<II", image, optional + 56, 0x3000, 0x200)
    sections = optional + 0xE0
    struct.pack_into("<8s4I", image, sections, b".text", 0x240, 0x1000, 0x200, 0x200)
    struct.pack_into("<8s4I", image, sections + 40, b".rdata", 0x80, 0x2000, 0x200, 0x400)
    return image


def add_pushes(image, strings):
    offset = 0x400
    for index, value in enumerate(strings):
        value = value.encode("ascii") + b"\0"
        image[offset:offset + len(value)] = value
        struct.pack_into("<BI", image, 0x200 + 5 * index, 0x68, IMAGE_BASE + 0x2000 + offset - 0x400)
        offset += len(value)


class StoreAssetPeTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.game = Path(tmp.name)
        self.bin = self.game / "Bin"
        self.bin.mkdir()

    def test_maps_section_rvas_and_zero_fills_virtual_tail(self):
        dll = make_dll()
        dll[0x200] = 0xCC
        dll[0x400] = 0x42
        path = self.bin / "sample.dll"
        path.write_bytes(dll)
        base, image, text = read_pe32(path)
        self.assertEqual(base, IMAGE_BASE)
        self.assertEqual(image[0x2000], 0x42)
        self.assertEqual(text, b"\xCC" + bytes(0x23F))
        self.assertEqual(image[0x1240:0x2000], bytes(0xDC0))

    def test_rejects_truncated_and_64_bit_files(self):
        path = self.bin / "sample.dll"
        dll = make_dll()
        path.write_bytes(dll[:-1])
        with self.assertRaises(ValueError):
            read_pe32(path)
        struct.pack_into("<H", dll, 0x98, 0x20B)
        path.write_bytes(dll)
        with self.assertRaises(ValueError):
            read_pe32(path)

    def test_reads_store_model_metadata_without_pefile(self):
        dll = make_dll()
        add_pushes(dll, ["rifle", "models/p_example.mdl"])
        (self.bin / "mp.dll").write_bytes(dll)
        dll = make_dll()
        add_pushes(dll, ["models/p_nataknifesnow.mdl", "models/p_example.mdl", "@snow_"])
        (self.bin / "hw.dll").write_bytes(dll)
        with patch.object(shop, "GAME", str(self.game)), patch.dict("sys.modules", {"pefile": None}):
            self.assertEqual(shop.weapon_anim_extensions(), {"models/p_example.mdl": "rifle"})
            self.assertEqual(shop.skin_redirects(), {"models/p_nataknifesnow.mdl": ("models/p_example.mdl", "@snow_")})


if __name__ == "__main__":
    unittest.main()
