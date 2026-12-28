#!/usr/bin/env python3
"""Compare bounded native slot selection with local CAPPO 8B13."""
import argparse
import ctypes
from pathlib import Path
import subprocess
import tempfile

from verify_captive_gm_map import read_dos_executable, unpack_lzexe
from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CS,
                               UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_SP,
                               UC_X86_REG_SI)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    steps = image[0xe3f0 + 0x9c48:0xe3f0 + 0x9c48 + 10]
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as directory:
        source = Path(directory) / "select.c"
        library = Path(directory) / "select.so"
        source.write_text('#include "captive_combat_math.h"\n'
                          'uint8_t select_slot(const uint16_t *c,const uint8_t *s,uint8_t i) '
                          '{return captive_combat_select_slot(c,s,10,i);}\n')
        subprocess.run(["cc", "-shared", "-fPIC", "-I", str(root / "include"),
                        str(source), "-o", str(library)], check=True)
        select = ctypes.CDLL(str(library)).select_slot
        select.argtypes = [ctypes.POINTER(ctypes.c_uint16),
                           ctypes.POINTER(ctypes.c_uint8), ctypes.c_uint8]
        select.restype = ctypes.c_uint8
        table = (ctypes.c_uint8 * 10).from_buffer_copy(steps)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0x10000, image)
        cpu.mem_write(0x30000 + 0x9c48, steps)
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                           (UC_X86_REG_SS, 0x8000)):
            cpu.reg_write(reg, value)
        count = 0
        for mask in range(1024):
            cached = (ctypes.c_uint16 * 10)(*[int(bool(mask & (1 << i))) for i in range(10)])
            for i in range(10):
                cpu.mem_write(0x30000 + 0x8dc7 + 0x96 + i * 4 + 0x28,
                              int(cached[i]).to_bytes(2, "little"))
            for start in range(10):
                cpu.mem_write(0x8ff00, b"\x00\x01")
                for reg, value in ((UC_X86_REG_AX, 0), (UC_X86_REG_BX, start),
                                   (UC_X86_REG_SP, 0xff00)):
                    cpu.reg_write(reg, value)
                cpu.emu_start(0x18b13, 0x10100, count=500)
                actual = (cpu.reg_read(UC_X86_REG_SI) - 0x8dc7 - 0x96) // 4
                expected = select(cached, table, start)
                if actual != expected:
                    raise AssertionError((mask, start, actual, expected))
                count += 1
        print(f"{count} CAPPO slot selections matched")


if __name__ == "__main__":
    main()
