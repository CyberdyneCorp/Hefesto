#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""Captures of the desktop MCP screens for docs/design/m11-mcp-ui-conformance.md.

openspec/changes/m11-agent-mcp-server tasks 17.2 and 17.4 (round 3). The MCP
Server window and the MCP Activity window are utility windows (Q-AGENT-76),
separate from the main window, so the app's own --capture (the main window
only) does not show them. On Linux the app runs under Xvfb with `-fbdir`:
Xvfb keeps its screen in an XWD file, which is copied while the app runs and
converted to PNG here. Runs (reported, not gating):

  server    `hefesto::mcp_server`: the MCP Server window ("MCP server: off",
            the classes, Approve without asking, Scratch, the attach line);
  activity  `hefesto::mcp_activity`: the MCP Activity window (search, class
            filter, Problems only, the call list).

Each run keeps mcp-<run>-<leg>.png (the whole screen), the main window's PPM
capture and the app's output. Linux only: the macOS runner has no way to read
the screen without a permission prompt.
"""
from __future__ import annotations

import argparse
import os
import platform
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

RUNS = {
    "server": "hefesto::mcp_server",
    "activity": "hefesto::mcp_activity",
}
SCREEN = "1920x1080x24"
SNAPSHOT_AFTER_S = 12
XWD_HEADER = struct.Struct(">25I")


def _channel(data: bytes, mask: int, bpp: int, lsb_first: bool) -> bytes:
    """The bytes of one 8-bit colour channel of 32-bit pixels whose channel is `mask`."""
    shift = (mask & -mask).bit_length() - 1
    if mask >> shift != 0xFF or bpp != 32 or shift % 8:
        raise ValueError(f"unsupported XWD pixel layout: mask {mask:#x}, {bpp} bits per pixel")
    index = shift // 8 if lsb_first else 3 - shift // 8
    return data[index::4]


def xwd_to_rgb(xwd: bytes) -> tuple[int, int, bytes]:
    """Width, height and packed RGB rows of a 24/32-bit ZPixmap XWD image (Xvfb's -fbdir file)."""
    if len(xwd) < XWD_HEADER.size:
        raise ValueError("XWD file too short")
    h = XWD_HEADER.unpack_from(xwd)
    header_size, version, fmt, width, height = h[0], h[1], h[2], h[4], h[5]
    byte_order, bpp, bytes_per_line = h[7], h[11], h[12]
    red, green, blue, ncolors = h[14], h[15], h[16], h[19]
    if version != 7 or fmt != 2:
        raise ValueError(f"not a ZPixmap XWD file (version {version}, format {fmt})")
    start = header_size + 12 * ncolors
    lsb = byte_order == 0
    rows = []
    for y in range(height):
        line = xwd[start + y * bytes_per_line: start + y * bytes_per_line + 4 * width]
        r, g, b = (_channel(line, m, bpp, lsb) for m in (red, green, blue))
        row = bytearray(3 * width)
        row[0::3], row[1::3], row[2::3] = r, g, b
        rows.append(bytes(row))
    return width, height, b"".join(rows)


def png_bytes(width: int, height: int, rgb: bytes) -> bytes:
    """An 8-bit RGB PNG of packed rows."""
    def chunk(kind: bytes, body: bytes) -> bytes:
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    stride = 3 * width
    raw = b"".join(b"\0" + rgb[y * stride:(y + 1) * stride] for y in range(height))
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")


def run_app(app: str, leg: str, out: Path, name: str, command: str) -> bool:
    """Runs the app with `command`, keeps the screen as PNG; True when the screen was captured."""
    capture = out / f"mcp-{name}-{leg}.ppm"
    args = [app, "--width", "1280", "--height", "800", "--run", command, "--input", "wait 20000",
            "--capture", str(capture), "--capture-frames", "60", "--no-vsync"]
    with tempfile.TemporaryDirectory() as fb:
        xwd = out / f"mcp-{name}-{leg}.xwd"
        shot = f'"$@" & pid=$!; sleep {SNAPSHOT_AFTER_S}; cp "{fb}/Xvfb_screen0" "{xwd}"; wait "$pid"'
        argv = ["xvfb-run", "-a", "-s", f"-screen 0 {SCREEN} -fbdir {fb}", "bash", "-c", shot, "_", *args]
        env = dict(os.environ, RAVEN_WINDOW_SYSTEM="x11")
        print(f"== {name}: {' '.join(argv)}", flush=True)
        done = subprocess.run(argv, env=env, capture_output=True, text=True, timeout=300, check=False)
    log = done.stdout + done.stderr
    (out / f"mcp-{name}-{leg}.log").write_text(log)
    print(log, flush=True)
    if not xwd.is_file():
        print(f"{name}: no screen snapshot (exit status {done.returncode})", flush=True)
        return False
    width, height, rgb = xwd_to_rgb(xwd.read_bytes())
    (out / f"mcp-{name}-{leg}.png").write_bytes(png_bytes(width, height, rgb))
    xwd.unlink()
    print(f"{name}: mcp-{name}-{leg}.png {width} x {height}, exit status {done.returncode}", flush=True)
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--app", required=True, help="the desktop app (build/<preset>/src/shell/desktop/hefesto)")
    parser.add_argument("--leg", required=True, help="the CI leg's name, kept in the file names")
    parser.add_argument("--out", required=True, type=Path, help="the output directory")
    opts = parser.parse_args()
    if platform.system() != "Linux":
        print("capture_mcp_screens: Linux only (Xvfb); nothing captured")
        return 0
    opts.out.mkdir(parents=True, exist_ok=True)
    results = {name: run_app(opts.app, opts.leg, opts.out, name, command) for name, command in RUNS.items()}
    summary = [f"{name}: {'captured' if ok else 'missing'}" for name, ok in results.items()]
    (opts.out / "summary.txt").write_text("\n".join(summary) + "\n")
    print("\n".join(summary))
    return 0


if __name__ == "__main__":
    sys.exit(main())
