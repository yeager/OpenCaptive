#!/usr/bin/env python3
"""Compare the native return update with local CAPPO instructions using Unicorn."""
import argparse
import ctypes as c
import random
import struct
import subprocess
import tempfile
from pathlib import Path

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_EFLAGS


class Point(c.Structure):
    _fields_ = [("x", c.c_int16), ("y", c.c_int16)]


class Metadata(c.Structure):
    _fields_ = [(name, c.c_uint8) for name in ("x", "y", "flags", "type")]


class Points(c.Structure):
    _fields_ = [("a", Point * 50), ("b", Point * 100),
                ("ma", Metadata * 50), ("mb", Metadata * 100)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", help="local authenticated CAPPO.EXE")
    parser.add_argument("unpacker", help="built captive_cappo_unpack executable")
    parser.add_argument("library", help="shared library built from captive_navigation.c")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        module_path = Path(directory) / "module.bin"
        subprocess.run([args.unpacker, args.exe, str(module_path)], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        module = module_path.read_bytes()
    lib = c.CDLL(args.library)
    update = lib.captive_navigation_apply_return
    update.argtypes = [c.POINTER(Points), c.c_uint16, c.c_uint16, c.c_uint16,
                       c.POINTER(c.c_uint16), c.POINTER(c.c_uint16)]
    update.restype = c.c_bool
    rng = random.Random(6400)
    cs, ds = 0x1000, 0x5000
    code_base, data_base = cs * 16, ds * 16
    for _ in range(500):
        index = rng.randrange(151)
        selector, special = rng.choice((0, 1, 2, 6, 14)), rng.choice((0, 1, 65535))
        seed_value, count_value = rng.randrange(65536), rng.randrange(65536)
        marker_type, flags = rng.randrange(11), rng.randrange(256)
        points = Points()
        if index:
            marker = points.ma[index - 1] if index <= 50 else points.mb[index - 51]
            marker.type, marker.flags = marker_type, flags
        seed, count = c.c_uint16(seed_value), c.c_uint16(count_value)
        advanced = update(c.byref(points), index, selector, special,
                          c.byref(count), c.byref(seed))

        machine = Uc(UC_ARCH_X86, UC_MODE_16)
        machine.mem_map(0, 0x100000)
        machine.mem_write(code_base, module[:0x10000])
        machine.reg_write(UC_X86_REG_CS, cs)
        machine.reg_write(UC_X86_REG_DS, ds)
        machine.reg_write(UC_X86_REG_EFLAGS, 2)

        def put_word(offset, value):
            machine.mem_write(data_base + offset, struct.pack("<H", value))

        for offset, value in ((0x92e4, index), (0x9320, selector),
                              (0x92f4, special), (0x92e0, seed_value),
                              (0x92f0, count_value)):
            put_word(offset, value)
        if index:
            machine.mem_write(data_base + 0x9652 + 4 * (index - 1),
                              bytes((flags, marker_type)))
        stops = {code_base + x for x in (0x64d6, 0x64f9, 0x6500)}

        def stop_at_boundary(uc, address, size, user):
            if address in stops:
                uc.emu_stop()

        machine.hook_add(UC_HOOK_CODE, stop_at_boundary)
        machine.emu_start(code_base + 0x64a2, code_base + 0x6500, count=100)
        def word(offset):
            return struct.unpack("<H", machine.mem_read(data_base + offset, 2))[0]

        assert seed.value == word(0x92e0) and count.value == word(0x92f0)
        assert advanced == (selector != 0 and special != 0)
        if index:
            marker = points.ma[index - 1] if index <= 50 else points.mb[index - 51]
            actual = machine.mem_read(data_base + 0x9652 + 4 * (index - 1), 1)[0]
            assert marker.flags == actual
    print("CAPPO return update matched 500 local instruction comparisons")


if __name__ == "__main__":
    main()
