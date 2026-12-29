#!/usr/bin/env python3
"""Compare native navigation names with local CAPPO D681 in Unicorn."""
import argparse
import ctypes
from pathlib import Path
import random
import subprocess
import tempfile

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_CS, UC_X86_REG_DS,
                               UC_X86_REG_DX, UC_X86_REG_IP, UC_X86_REG_SI, UC_X86_REG_SP,
                               UC_X86_REG_SS)
from verify_captive_gm_map import unpack_lzexe


class Tables(ctypes.Structure):
    _fields_ = [("syllables", (ctypes.c_uint8 * 32) * 4),
                ("fixed", ctypes.c_char * 16)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    module = unpack_lzexe(args.cappo.read_bytes())
    with tempfile.TemporaryDirectory() as temporary:
        library = Path(temporary) / "labels.so"
        subprocess.run(["cc", "-shared", "-fPIC", "-I", str(root / "include"),
                        str(root / "src/engine/captive_navigation_labels.c"),
                        "-o", str(library)], check=True)
        native = ctypes.CDLL(str(library)).captive_navigation_label_generate
        native.argtypes = [ctypes.POINTER(Tables), ctypes.c_uint16,
                           ctypes.c_uint16, ctypes.c_char_p]
        native.restype = ctypes.c_bool
        data = 0xE3F0
        tables = Tables()
        for i in range(4):
            tables.syllables[i][:] = module[data + 0xCA58 + i * 32:
                                            data + 0xCA58 + (i + 1) * 32]
        tables.fixed = module[data + 0xCA50:data + 0xCA60].split(b"\0")[0]
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x200000)
        cpu.mem_write(0x10000, module[:0x10000])
        cpu.mem_write(0x1E3F0, module[data:data + 0x10000])
        cpu.mem_write(0x1000A, b"\0")
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1E3F),
                           (UC_X86_REG_SS, 0x9000)):
            cpu.reg_write(reg, value)
        rng = random.Random(0xD681)
        cases = [(seed, code) for seed in (0, 1, 0x7FFF, 0x8000, 0xFFFF)
                 for code in (0, 0x1F, 0x63, 0x95, 0x96, 0x196, 0xFFFF)]
        cases += [(rng.randrange(65536), rng.randrange(65536))
                  for _ in range(2000)]
        for seed, code in cases:
            cpu.mem_write(0x1E3F0 + 0x92E0, seed.to_bytes(2, "little"))
            cpu.mem_write(0x9FFFC, b"\x00\xff")
            cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
            cpu.reg_write(UC_X86_REG_DX, code)
            cpu.emu_start(0x1D681, 0x1FF00, count=1000)
            if cpu.reg_read(UC_X86_REG_IP) != 0xFF00:
                raise ValueError("Original label routine did not return")
            address = 0x1E3F0 + cpu.reg_read(UC_X86_REG_SI)
            length = cpu.reg_read(UC_X86_REG_AX)
            if length > 15:
                raise ValueError(f"Unexpected original length {length}")
            expected = bytes(cpu.mem_read(address, length))
            output = ctypes.create_string_buffer(16)
            if not native(ctypes.byref(tables), seed, code, output):
                raise ValueError("Native label generation failed")
            if output.value != expected:
                raise ValueError(f"Label mismatch for seed {seed:04x}, code {code:04x}")
        print(f"Navigation labels: {len(cases)} cases, no differences")


if __name__ == "__main__":
    main()
