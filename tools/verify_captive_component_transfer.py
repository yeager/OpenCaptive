#!/usr/bin/env python3
"""Verify CAPPO 5D88's packed component transfer preparation."""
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
        source, library = Path(directory) / "transfer.c", Path(directory) / "transfer.so"
        source.write_text('#include "captive_combat_math.h"\n'
                          'int transfer(uint8_t *r,const uint8_t *s,uint32_t e) '
                          '{return captive_combat_prepare_transfer(r,s,e);}\n')
        subprocess.run(["cc", "-shared", "-fPIC", "-I", str(root / "include"),
                        str(source), "-o", str(library)], check=True)
        transfer = ctypes.CDLL(str(library)).transfer
        transfer.argtypes = [ctypes.POINTER(ctypes.c_uint8),
                             ctypes.POINTER(ctypes.c_uint8), ctypes.c_uint32]
        table = (ctypes.c_uint8 * 64).from_buffer_copy(scales)
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0x10000, image)
        cpu.mem_write(0x30000, image[0xe3f0:0xe3f0 + 0x9bd0])
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                           (UC_X86_REG_SS, 0x8000)):
            cpu.reg_write(reg, value)
        record, slot = 0x8dc7, 0x8e5d

        def call(address):
            cpu.mem_write(0x8ff00, b"\x00\x01")
            for reg, value in ((UC_X86_REG_SP, 0xff00), (UC_X86_REG_SI, slot),
                               (UC_X86_REG_DI, record)):
                cpu.reg_write(reg, value)
            cpu.emu_start(0x10000 + address, 0x10100, count=500)

        count = 0
        for kind in range(1, 25):
            for variant in (0, 1, 31, 32, 63, 128, 224, 255):
                for condition in (0, 1, 63, 128, 254, 255):
                    for energy in (0, 512, 123456):
                        raw = bytes((0, kind, variant, condition))
                        cpu.mem_write(0x30000 + slot, raw)
                        call(0x5d46)
                        cpu.mem_write(0x30000 + record + 0x2a, energy.to_bytes(4, "little"))
                        call(0x5d88)
                        actual = bytes(cpu.mem_read(0x30000 + slot, 4))
                        buf = (ctypes.c_uint8 * 4).from_buffer_copy(raw)
                        if not transfer(buf, table, energy) or bytes(buf) != actual:
                            raise AssertionError((kind, variant, condition, energy, actual, bytes(buf)))
                        count += 1
        print(f"{count} CAPPO transfer preparations matched")


if __name__ == "__main__":
    main()
