#!/usr/bin/env python3
"""Compare all encoded damage words against local CAPPO 93FC."""
import argparse
import ctypes
from pathlib import Path
import subprocess
import tempfile

from verify_captive_gm_map import read_dos_executable, unpack_lzexe
from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_DI,
                               UC_X86_REG_SS, UC_X86_REG_SP)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path, help="Local CAPPO.EXE or DOS archive")
    args = parser.parse_args()
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as directory:
        source = Path(directory) / "combat.c"
        library = Path(directory) / "combat.so"
        source.write_text('#include "captive_combat_math.h"\n'
                          'uint16_t damage(uint16_t x) { return captive_combat_scaled_damage(x); }\n')
        subprocess.run(["cc", "-shared", "-fPIC", "-I", str(root / "include"),
                        str(source), "-o", str(library)], check=True)
        damage = ctypes.CDLL(str(library)).damage
        damage.argtypes, damage.restype = [ctypes.c_uint16], ctypes.c_uint16
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0x10000, image)
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1e3f),
                           (UC_X86_REG_DI, 0x6000), (UC_X86_REG_SS, 0x8000)):
            cpu.reg_write(reg, value)
        from unicorn.x86_const import UC_X86_REG_CX
        for word in range(65536):
            cpu.mem_write(0x1e3f0 + 0x6006, word.to_bytes(2, "little"))
            cpu.mem_write(0x8ff00, b"\x00\x01")
            cpu.reg_write(UC_X86_REG_SP, 0xff00)
            cpu.emu_start(0x193fc, 0x10100, count=50)
            actual = cpu.reg_read(UC_X86_REG_CX)
            if actual != damage(word):
                raise AssertionError(f"{word:04x}: CAPPO {actual:04x}, native {damage(word):04x}")
    print("65536 CAPPO scaled damage words matched")


if __name__ == "__main__":
    main()
