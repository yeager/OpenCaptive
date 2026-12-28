#!/usr/bin/env python3
"""Verify CAPPO 8D69's request to disable a droid."""
import argparse
import ctypes
from pathlib import Path
import subprocess
import tempfile

from verify_captive_gm_map import read_dos_executable, unpack_lzexe
from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                               UC_X86_REG_SP, UC_X86_REG_DI)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as directory:
        source, library = Path(directory) / "check.c", Path(directory) / "check.so"
        source.write_text('#include "captive_combat_math.h"\n'
                          'int check(uint16_t s,uint8_t c,uint32_t e) '
                          '{return captive_combat_should_disable(s,c,e);}\n')
        subprocess.run(["cc", "-shared", "-fPIC", "-I", str(root / "include"),
                        str(source), "-o", str(library)], check=True)
        check = ctypes.CDLL(str(library)).check
        check.argtypes = [ctypes.c_uint16, ctypes.c_uint8, ctypes.c_uint32]
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0x10000, image)
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                           (UC_X86_REG_SS, 0x8000), (UC_X86_REG_DI, 0x8dc7)):
            cpu.reg_write(reg, value)
        requested = [False]

        def stop(uc, address, size, data):
            if address == 0x1835a:
                requested[0] = True
                uc.emu_stop()

        cpu.hook_add(UC_HOOK_CODE, stop)
        base, count = 0x30000 + 0x8dc7, 0
        for status in (0, 1, 2, 3, 65535):
            for current in (0, 1, 127, 255):
                for energy in (0, 1, 255, 256, 65536, 0xffffffff):
                    cpu.mem_write(base + 0x32, status.to_bytes(2, "little"))
                    cpu.mem_write(base + 0xc4, bytes([current]))
                    cpu.mem_write(base + 0x2a, energy.to_bytes(4, "little"))
                    cpu.mem_write(0x8ff00, b"\x00\x01")
                    cpu.reg_write(UC_X86_REG_SP, 0xff00)
                    requested[0] = False
                    cpu.emu_start(0x18d69, 0x10100, count=100)
                    if requested[0] != bool(check(status, current, energy)):
                        raise AssertionError((status, current, energy))
                    count += 1
        print(f"{count} CAPPO disable decisions matched")


if __name__ == "__main__":
    main()
