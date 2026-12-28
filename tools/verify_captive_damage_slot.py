#!/usr/bin/env python3
"""Verify the packed condition update against local CAPPO 8B93..8BC8."""
import argparse
import ctypes
from pathlib import Path
import subprocess
import tempfile

from verify_captive_gm_map import read_dos_executable, unpack_lzexe
from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SI,
                               UC_X86_REG_CX)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as directory:
        source = Path(directory) / "slot.c"
        library = Path(directory) / "slot.so"
        source.write_text('#include "captive_combat_math.h"\n'
                          'uint8_t slot(uint8_t p,uint8_t t,uint16_t c,uint8_t h,uint16_t d) '
                          '{return captive_combat_damage_slot(p,t,c,h,d);}\n')
        subprocess.run(["cc", "-shared", "-fPIC", "-I", str(root / "include"),
                        str(source), "-o", str(library)], check=True)
        slot = ctypes.CDLL(str(library)).slot
        slot.argtypes = [ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint16,
                         ctypes.c_uint8, ctypes.c_uint16]
        slot.restype = ctypes.c_uint8
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0x10000, image)
        cpu.reg_write(UC_X86_REG_CS, 0x1000)
        cpu.reg_write(UC_X86_REG_DS, 0x3000)
        cpu.reg_write(UC_X86_REG_SI, 0x1000)
        base = 0x31000

        def stop_before_recalculation(uc, address, size, data):
            if address in (0x18bcb, 0x18bd6):
                uc.emu_stop()

        cpu.hook_add(UC_HOOK_CODE, stop_before_recalculation)
        count = 0
        for packed in range(256):
            for kind in (0, 10, 11, 20, 21, 255):
                for cached in (0, 1, 65535):
                    for current in (0, 1, 63, 127, 254, 255, packed):
                        for damage in (0, 1, 63, 127, 254, 255, 256, 32768, 65535):
                            cpu.mem_write(base + 1, bytes([kind]))
                            cpu.mem_write(base + 3, bytes([packed]))
                            cpu.mem_write(base + 0x28, cached.to_bytes(2, "little"))
                            cpu.mem_write(base + 0x2a, bytes([current]))
                            cpu.reg_write(UC_X86_REG_CX, damage)
                            cpu.emu_start(0x18b93, 0x18bd6, count=50)
                            actual = cpu.mem_read(base + 3, 1)[0]
                            expected = slot(packed, kind, cached, current, damage)
                            if actual != expected:
                                raise AssertionError((packed, kind, cached, damage, actual, expected))
                            count += 1
        print(f"{count} CAPPO packed slot updates matched")


if __name__ == "__main__":
    main()
