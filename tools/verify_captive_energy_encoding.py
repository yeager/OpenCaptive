#!/usr/bin/env python3
"""Compare the packed energy update with local CAPPO 5DFC."""
import argparse
import ctypes
from pathlib import Path
import subprocess
import tempfile

from verify_captive_gm_map import read_dos_executable, unpack_lzexe
from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                               UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_DI,
                               UC_X86_REG_CX)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as directory:
        source = Path(directory) / "energy.c"
        library = Path(directory) / "energy.so"
        source.write_text('#include "captive_combat_math.h"\n'
                          'void encode(uint8_t *r,uint8_t s,uint32_t e) '
                          '{captive_combat_encode_energy(r,s,e);}\n')
        subprocess.run(["cc", "-shared", "-fPIC", "-I", str(root / "include"),
                        str(source), "-o", str(library)], check=True)
        encode = ctypes.CDLL(str(library)).encode
        encode.argtypes = [ctypes.POINTER(ctypes.c_uint8), ctypes.c_uint8, ctypes.c_uint32]
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0x10000, image)
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                           (UC_X86_REG_SS, 0x8000)):
            cpu.reg_write(reg, value)
        record, slot = 0x8dc7, 0x8e5d
        count = 0
        for scale in (0, 1, 2, 20, 40, 100, 255):
            limit = (scale or 1) << 16
            for value in (0, 1, 511, 512, limit // 3, limit - 1, limit):
                for high in range(8):
                    for low in (0, 1, 31, 63):
                        raw = bytes((0, 11, high << 5, low | 0xc0))
                        cpu.mem_write(0x30000 + slot, raw)
                        cpu.mem_write(0x30000 + record + 0x2a, value.to_bytes(4, "little"))
                        cpu.mem_write(0x8ff00, b"\x00\x01")
                        for reg, v in ((UC_X86_REG_SP, 0xff00), (UC_X86_REG_SI, slot),
                                       (UC_X86_REG_DI, record), (UC_X86_REG_CX, scale << 8)):
                            cpu.reg_write(reg, v)
                        cpu.emu_start(0x15dfc, 0x10100, count=100)
                        actual = bytes(cpu.mem_read(0x30000 + slot, 4))
                        buf = (ctypes.c_uint8 * 4).from_buffer_copy(raw)
                        encode(buf, scale, value)
                        if actual != bytes(buf):
                            raise AssertionError((scale, value, raw, actual, bytes(buf)))
                        count += 1
        print(f"{count} CAPPO energy encodings matched")


if __name__ == "__main__":
    main()
