#!/usr/bin/env python3
"""Compare native panel copies with isolated local CAPPO execution using Unicorn."""
import argparse
from pathlib import Path
import random
import subprocess
import os
import tempfile

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (
    UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_SP,
    UC_X86_REG_AX, UC_X86_REG_DX, UC_X86_REG_SI, UC_X86_REG_DI, UC_X86_REG_IP,
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("build", type=Path)
    args = parser.parse_args()
    suffix = ".exe" if os.name == "nt" else ""
    with tempfile.TemporaryDirectory() as directory:
        module = Path(directory) / "module"
        subprocess.run([args.build / ("captive_cappo_unpack" + suffix), args.cappo, module],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        code = module.read_bytes()
    rng = random.Random(8271)
    count = 0
    flags_to_test = (*range(16), 0x18, 0x28, 0x38, 0x48, 0x58, 0x68,
                     0x78, 0x88, 0x98, 0xa8, 0xb8, 0xc0, 0xc7)
    for flags in flags_to_test:
        for groups in (1, 2, 5, 8):
            for height in (1, 2, 7):
                raw = rng.randbytes(200 * height)
                native = subprocess.run(
                    [args.build / ("captive_panel_copy_check" + suffix)],
                    input=bytes((groups, height, flags)) + raw,
                    stdout=subprocess.PIPE, check=True).stdout
                cpu = Uc(UC_ARCH_X86, UC_MODE_16)
                cpu.mem_map(0, 0x100000)
                # Enter the complete command wrapper, including flag dispatch
                # and split geometry. The inner pixel routines alone cannot
                # establish the meaning of descriptor flags.
                cpu.mem_write(0, code)
                cpu.mem_write(0xa, b"\x00")
                cpu.mem_write(0x423c, b"\x00\x50")
                cpu.mem_write(0xe3f0 + 0x4000, bytes((groups, height, flags, 0)))
                cpu.mem_write(0x50001, raw)
                cpu.mem_write(0x1baa0, b"\x7f" * (160 * height))
                registers = (
                    (UC_X86_REG_CS, 0), (UC_X86_REG_DS, 0xe3f),
                    (UC_X86_REG_SS, 0x7000), (UC_X86_REG_SP, 0xfffc),
                    (UC_X86_REG_SI, 1), (UC_X86_REG_DI, 0x4000),
                    (UC_X86_REG_AX, 0), (UC_X86_REG_DX, 0),
                )
                for register, value in registers:
                    cpu.reg_write(register, value)
                cpu.mem_write(0x7fffc, b"\x00\x80")
                cpu.emu_start(0x2c06, 0x8000, count=100000)
                if cpu.reg_read(UC_X86_REG_IP) != 0x8000:
                    raise ValueError("CAPPO copy did not return")
                rows = len(native) // (groups * 8)
                original = b"".join(bytes(cpu.mem_read(0x1baa0 + y * 160, groups * 8))
                                    for y in range(rows))
                if native != original:
                    at = next(i for i, (a, b) in enumerate(zip(native, original)) if a != b)
                    raise SystemExit(f"panel mismatch flags={flags:02x} groups={groups} height={height} "
                                     f"pixel={at} native={native[at]} original={original[at]}")
                count += 1
    print(f"{count} native panel copies matched original execution")


if __name__ == "__main__":
    main()
