#!/usr/bin/env python3
"""Verify the ordinary-door record behavior against a local CAPPO executable."""
import argparse
import hashlib
from pathlib import Path
import struct

from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_IP)
    image = unpack_lzexe(args.cappo_exe.read_bytes())
    if hashlib.sha256(image[0x7054:0x705b]).hexdigest() != (
            "aebd8f7ae89a31d6ece79058c995f9821ad5ddb250e1808319816ceb34f4f32b"):
        raise ValueError("unexpected CAPPO door handler")
    base = 0xe3f0
    cases = 0
    for phase in range(5):
        for occupied in range(-1, 4):
            for destination in (None, (20, 13), (90, 40)):
                for marker in (0, 0x80):
                    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
                    cpu.mem_map(0, 0x200000)
                    cpu.mem_write(0x10000, image)
                    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0xe3f),
                                       (UC_X86_REG_SS, 0x9000), (UC_X86_REG_SP, 0xfffc)):
                        cpu.reg_write(reg, value)
                    def put(offset, data):
                        cpu.mem_write(base + offset, data)
                    def get(offset, size):
                        return bytes(cpu.mem_read(base + offset, size))
                    put(0x931e, struct.pack("<H", phase))
                    put(0x5e95, bytes((10, 12)))
                    put(0x5e80, struct.pack("<H", 9))
                    put(0x5e82, struct.pack("<H", 12))
                    put(0x5ea4, b"\xff" * 16)
                    if occupied >= 0:
                        put(0x5eb3 - 4 * occupied, bytes((10, 12, 0, 0)))
                    put(0x7b8f, b"\xff" * 128)
                    if destination is not None:
                        put(0x7b8f, bytes((10, 12, *destination)))
                    put(0x7cb3 + 12 * 64 + 10, bytes((0x13 | marker,)))
                    put(0x7cb3 + 13 * 64 + 20, b"\xa6")
                    cpu.mem_write(0x9fffc, b"\x00\x70")
                    cpu.emu_start(0x17054, 0x17000, count=3000)
                    if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
                        raise ValueError("door handler did not return")
                    opened = phase <= 1 and occupied < 0
                    expected = (0x17 if opened else 0x13) | marker
                    assert get(0x7cb3 + 12 * 64 + 10, 1) == bytes((expected,))
                    linked = opened and destination is not None
                    assert get(0x7b8f, 4) == (b"\xff" * 4 if linked else
                        bytes((10, 12, *destination)) if destination else b"\xff" * 4)
                    cleared = linked and destination == (20, 13)
                    assert get(0x7cb3 + 13 * 64 + 20, 1) == (b"\x20" if cleared else b"\xa6")
                    assert get(0x5e80, 2) == struct.pack("<H", 9)
                    assert get(0x5e82, 2) == struct.pack("<H", 12)
                    cases += 1
    print(f"Door handler cases={cases}, differences=0")


if __name__ == "__main__":
    main()
