#!/usr/bin/env python3
"""Compare panel hit regions with local CAPPO instructions using Unicorn."""
import argparse
import ctypes
from pathlib import Path

from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("library", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_BX, UC_X86_REG_DX,
                                   UC_X86_REG_DI, UC_X86_REG_AX)

    module = unpack_lzexe(args.cappo.read_bytes())
    if module[0x7A5A:0x7A62] != bytes.fromhex("83c70233c083fa4b"):
        raise SystemExit("Unexpected CAPPO panel entry")
    native = ctypes.CDLL(str(args.library.resolve())).captive_iris_corner_at
    native.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.POINTER(ctypes.c_uint)]
    native.restype = ctypes.c_bool
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(0x10000, module[:0x10000])
    cpu.reg_write(UC_X86_REG_CS, 0x1000)
    boundary = []

    def stop(uc, address, size, _):
        if address in (0x17AA1, 0x176FB):
            boundary.append(address)
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, stop)
    for y in range(200):
        for x in range(320):
            boundary.clear()
            cpu.reg_write(UC_X86_REG_BX, x)
            cpu.reg_write(UC_X86_REG_DX, y)
            cpu.reg_write(UC_X86_REG_DI, 0x1000)
            cpu.emu_start(0x17A5A, 0x17B00, count=40)
            if not boundary:
                raise SystemExit("CAPPO did not reach a panel boundary")
            corner = ctypes.c_uint()
            accepted = native(x, y, ctypes.byref(corner))
            expected = boundary[0] == 0x17AA1
            if accepted != expected or (expected and corner.value != cpu.reg_read(UC_X86_REG_AX)):
                raise SystemExit(f"Panel mismatch at ({x},{y})")
    print("All 64000 panel coordinates match local CAPPO")


if __name__ == "__main__":
    main()
