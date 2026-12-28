#!/usr/bin/env python3
"""Compare native energy decoding with CAPPO 5DC4 using a local executable."""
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
        source = Path(directory) / "decode.c"
        library = Path(directory) / "decode.so"
        source.write_text('#include "captive_combat_math.h"\n'
                          'int decode(const uint8_t *r,uint8_t s,uint32_t *c,uint32_t *m) '
                          '{return captive_combat_decode_energy(r,s,c,m);}\n')
        subprocess.run(["cc", "-shared", "-fPIC", "-I", str(root / "include"),
                        str(source), "-o", str(library)], check=True)
        decode = ctypes.CDLL(str(library)).decode
        decode.argtypes = [ctypes.POINTER(ctypes.c_uint8), ctypes.c_uint8,
                           ctypes.POINTER(ctypes.c_uint32), ctypes.POINTER(ctypes.c_uint32)]
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0x10000, image)
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                           (UC_X86_REG_SS, 0x8000)):
            cpu.reg_write(reg, value)
        count = 0
        for scale in range(256):
            for factor in range(128):
                for low in (0, 63):
                    packed = (factor << 6) | low
                    raw = (ctypes.c_uint8 * 4)(0, 11, packed >> 8, packed & 255)
                    cpu.mem_write(0x38e5d, bytes(raw))
                    cpu.mem_write(0x8ff00, b"\x00\x01")
                    for reg, value in ((UC_X86_REG_SP, 0xff00), (UC_X86_REG_SI, 0x8e5d),
                                       (UC_X86_REG_DI, 0x8dc7), (UC_X86_REG_CX, scale << 8)):
                        cpu.reg_write(reg, value)
                    cpu.emu_start(0x15dc4, 0x10100, count=100)
                    current, maximum = ctypes.c_uint32(), ctypes.c_uint32()
                    if not decode(raw, scale, ctypes.byref(current), ctypes.byref(maximum)):
                        raise AssertionError("Rejected energy record")
                    actual = bytes(cpu.mem_read(0x38dc7 + 0x2a, 8))
                    expected = current.value.to_bytes(4, "little") + maximum.value.to_bytes(4, "little")
                    if actual != expected:
                        raise AssertionError((scale, factor, low, actual, expected))
                    count += 1
        print(f"{count} CAPPO energy decodings matched")


if __name__ == "__main__":
    main()
