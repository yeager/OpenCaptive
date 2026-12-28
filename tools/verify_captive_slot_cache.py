#!/usr/bin/env python3
"""Verify CAPPO 5D46's slot cache against local DOS code."""
import argparse
import ctypes
from pathlib import Path
import subprocess
import tempfile

from verify_captive_gm_map import read_dos_executable, unpack_lzexe
from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                               UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_DI)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    scales = image[0xe3f0 + 0x9ba8:0xe3f0 + 0x9ba8 + 64]
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as directory:
        source = Path(directory) / "cache.c"
        library = Path(directory) / "cache.so"
        source.write_text('#include "captive_combat_math.h"\n'
                          'int cache(const uint8_t *r,const uint8_t *s,uint16_t *w,uint8_t *b) '
                          '{return captive_combat_slot_cache(r,s,w,b);}\n')
        subprocess.run(["cc", "-shared", "-fPIC", "-I", str(root / "include"),
                        str(source), "-o", str(library)], check=True)
        cache = ctypes.CDLL(str(library)).cache
        cache.argtypes = [ctypes.POINTER(ctypes.c_uint8), ctypes.POINTER(ctypes.c_uint8),
                          ctypes.POINTER(ctypes.c_uint16), ctypes.POINTER(ctypes.c_uint8)]
        table = (ctypes.c_uint8 * 64).from_buffer_copy(scales)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0x10000, image)
        cpu.mem_write(0x30000 + 0x9ba8, scales)
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                           (UC_X86_REG_SS, 0x8000)):
            cpu.reg_write(reg, value)
        record, slot = 0x8dc7, 0x8dc7 + 0x96
        count = 0
        for kind in range(1, 25):
            for variant in range(256):
                for condition in (0, 1, 63, 128, 254, 255):
                    raw = bytes((0, kind, variant, condition))
                    cpu.mem_write(0x30000 + slot, raw)
                    cpu.mem_write(0x8ff00, b"\x00\x01")
                    for reg, value in ((UC_X86_REG_SP, 0xff00), (UC_X86_REG_SI, slot),
                                       (UC_X86_REG_DI, record)):
                        cpu.reg_write(reg, value)
                    cpu.emu_start(0x15d46, 0x10100, count=500)
                    actual = bytes(cpu.mem_read(0x30000 + slot + 0x28, 3))
                    word, byte = ctypes.c_uint16(), ctypes.c_uint8()
                    data = (ctypes.c_uint8 * 4).from_buffer_copy(raw)
                    if not cache(data, table, ctypes.byref(word), ctypes.byref(byte)):
                        raise AssertionError("rejected supported slot")
                    expected = word.value.to_bytes(2, "little") + bytes([byte.value])
                    if actual != expected:
                        raise AssertionError((kind, variant, condition, actual, expected))
                    count += 1
        print(f"{count} CAPPO slot caches matched")


if __name__ == "__main__":
    main()
