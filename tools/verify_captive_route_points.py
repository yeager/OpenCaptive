#!/usr/bin/env python3
"""Compare CAPPO point generation and reset with local execution. Requires Unicorn."""
import argparse
import ctypes as c
from pathlib import Path
import random
import struct
import subprocess
import tempfile

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_ES,
                               UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP)
from verify_captive_gm_map import unpack_lzexe


class Point(c.Structure):
    _fields_ = [("x", c.c_int16), ("y", c.c_int16)]


class Metadata(c.Structure):
    _fields_ = [(name, c.c_uint8) for name in ("x", "y", "flags", "type")]


class Points(c.Structure):
    _fields_ = [("a", Point * 50), ("b", Point * 100),
                ("ma", Metadata * 50), ("mb", Metadata * 100),
                ("reserved", Point), ("valid", c.c_bool)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path, help="local CAPPO.EXE")
    args = parser.parse_args()
    image = unpack_lzexe(args.cappo.read_bytes())
    if image[0xd98d:0xd993] != bytes.fromhex("e80001e8fd00"):
        raise ValueError("unexpected CAPPO point generator")
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as directory:
        library = Path(directory) / "points.so"
        subprocess.run(["cc", "-shared", "-fPIC", "-I", str(root / "include"),
                        str(root / "src/engine/captive_navigation_points.c"),
                        "-o", str(library)], check=True)
        native = c.CDLL(str(library)).captive_navigation_points_generate
        native.argtypes = [c.c_uint16, c.POINTER(Point), c.POINTER(Points)]
        native.restype = c.c_bool
        rng = random.Random(9384)
        seeds = [0, 1, 10, 65535] + [rng.randrange(65536) for _ in range(256)]
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x200000)
        cpu.mem_write(0x10000, image)
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                           (UC_X86_REG_ES, 0x3000),
                           (UC_X86_REG_SS, 0x9000)):
            cpu.reg_write(reg, value)
        cpu.mem_write(0x3c4a0, bytes(i + i // 4 for i in range(32)))
        offsets = (Point * 8)()
        for seed in seeds:
            result = Points()
            if not native(seed, offsets, c.byref(result)):
                raise ValueError("native generation failed")
            for entry in (0xd98d, 0xd8e4):
                cpu.mem_write(0x9fffc, b"\x00\x70")
                cpu.reg_write(UC_X86_REG_SP, 0xfffc)
                cpu.reg_write(UC_X86_REG_AX, seed)
                cpu.emu_start(0x10000 + entry, 0x17000, count=100000)
                if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
                    raise ValueError("CAPPO generator did not return")
            actual = struct.unpack("<102h", cpu.mem_read(0x393f4, 51 * 4))
            expected = [result.reserved, *result.a]
            if not result.valid or any((p.x, p.y) != actual[i*2:i*2+2]
                                       for i, p in enumerate(expected)):
                raise ValueError(f"point mismatch for seed {seed}")
        # D7CC is called by the reset path when its context is empty.
        # Use synthetic displacements in both implementations.
        offsets = (Point * 8)(*(Point(i * 37 - 120, 91 - i * 23) for i in range(8)))
        data = 0x30000
        cpu.mem_write(data + 0xC4A0, bytes(i + i // 4 for i in range(32)))
        cpu.mem_write(data + 0xC80A, bytes(offsets))
        for seed in seeds[:20]:
            result = Points()
            if not native(seed, offsets, c.byref(result)):
                raise ValueError("native reset generation failed")
            cpu.mem_write(data + 0x92E0, struct.pack("<H", seed))
            cpu.mem_write(0x9FFFC, b"\x00\x70")
            cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
            cpu.emu_start(0x1D7CC, 0x17000, count=3000000)
            if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
                raise ValueError("CAPPO reset generation did not return")
            for offset, expected in ((0x93F4, [result.reserved, *result.a]),
                                     (0x94C0, result.b)):
                raw = struct.unpack(f"<{2 * len(expected)}h",
                                    cpu.mem_read(data + offset, 4 * len(expected)))
                if tuple(raw) != tuple(v for p in expected for v in (p.x, p.y)):
                    raise ValueError(f"reset coordinates differ for seed {seed}")
            metadata = b"".join(bytes(m) for m in [*result.ma, *result.mb])
            if bytes(cpu.mem_read(data + 0x9650, len(metadata))) != metadata:
                raise ValueError(f"reset metadata differs for seed {seed}")
    print(f"CAPPO A points matched for {len(seeds)} seeds, including index zero")
    print("CAPPO reset coordinates and metadata matched for 20 seeds")


if __name__ == "__main__":
    main()
