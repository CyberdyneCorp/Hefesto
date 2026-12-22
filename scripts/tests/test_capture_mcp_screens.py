# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""scripts/capture_mcp_screens.py converts Xvfb's -fbdir screen (XWD) to PNG."""

import importlib.util
import struct
import unittest
import zlib
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
_spec = importlib.util.spec_from_file_location("capture_mcp_screens", REPO / "scripts" / "capture_mcp_screens.py")
cms = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(cms)


def xwd(width: int, height: int, pixels: list[tuple[int, int, int]], lsb: bool = True, pad: int = 0) -> bytes:
    """A 32-bit ZPixmap XWD image as Xvfb writes it (red 0xff0000), rows padded by `pad` bytes."""
    name = b"Xvfb\0"
    header_size = cms.XWD_HEADER.size + len(name)
    bytes_per_line = 4 * width + pad
    fields = [header_size, 7, 2, 24, width, height, 0, 0 if lsb else 1, 32, 0 if lsb else 1, 32, 32,
              bytes_per_line, 4, 0xFF0000, 0x00FF00, 0x0000FF, 8, 256, 1, width, height, 0, 0, 0]
    data = bytearray()
    for y in range(height):
        for x in range(width):
            r, g, b = pixels[y * width + x]
            value = (r << 16) | (g << 8) | b
            data += struct.pack("<I" if lsb else ">I", value)
        data += b"\xee" * pad
    return cms.XWD_HEADER.pack(*fields) + name + b"\0" * 12 + bytes(data)


class XwdToPng(unittest.TestCase):
    PIXELS = [(255, 0, 0), (0, 255, 0), (0, 0, 255), (10, 20, 30), (40, 50, 60), (70, 80, 90)]

    def test_lsb_first_pixels_become_rgb_rows(self):
        width, height, rgb = cms.xwd_to_rgb(xwd(3, 2, self.PIXELS, pad=4))
        self.assertEqual((width, height), (3, 2))
        self.assertEqual(rgb, bytes(v for p in self.PIXELS for v in p))

    def test_msb_first_pixels_become_rgb_rows(self):
        _, _, rgb = cms.xwd_to_rgb(xwd(3, 2, self.PIXELS, lsb=False))
        self.assertEqual(rgb, bytes(v for p in self.PIXELS for v in p))

    def test_not_a_zpixmap_is_refused(self):
        with self.assertRaises(ValueError):
            cms.xwd_to_rgb(b"\0" * 10)
        bad = bytearray(xwd(1, 1, [(0, 0, 0)]))
        bad[8:12] = struct.pack(">I", 1)  # XYPixmap
        with self.assertRaises(ValueError):
            cms.xwd_to_rgb(bytes(bad))

    def test_png_holds_the_rows(self):
        png = cms.png_bytes(3, 2, bytes(range(18)))
        self.assertTrue(png.startswith(b"\x89PNG\r\n\x1a\n"))
        length = struct.unpack(">I", png[33:37])[0]
        self.assertEqual(png[37:41], b"IDAT")
        raw = zlib.decompress(png[41:41 + length])
        self.assertEqual(raw, b"\0" + bytes(range(9)) + b"\0" + bytes(range(9, 18)))


if __name__ == "__main__":
    unittest.main()
