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
    UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_SS,
    UC_X86_REG_SP, UC_X86_REG_CX, UC_X86_REG_SI, UC_X86_REG_DI,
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
    for flags in (0, 4, 5, 7, 0x40, 0x44, 0x80, 0x84, 0xc0, 0xc7):
        for groups in (1, 2, 5, 8):
            for height in (1, 2, 7):
                raw = rng.randbytes(200 * height)
                native = subprocess.run(
                    [args.build / ("captive_panel_copy_check" + suffix)],
                    input=bytes((groups, height, flags)) + raw,
                    stdout=subprocess.PIPE, check=True).stdout
                cpu = Uc(UC_ARCH_X86, UC_MODE_16)
                cpu.mem_map(0, 0x100000)
                cpu.mem_write(0x10000, code)
                cpu.mem_write(0x1000a, b"\x00")
                stride = -200 if flags & 0x40 else 200
                cpu.mem_write(0x14258, (stride & 0xffff).to_bytes(2, "little"))
                cpu.mem_write(0x50001, raw)
                cpu.mem_write(0x60000, b"\x7f" * (160 * height))
                registers = (
                    (UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x5000),
                    (UC_X86_REG_ES, 0x6000), (UC_X86_REG_SS, 0x7000),
                    (UC_X86_REG_SP, 0xfffc), (UC_X86_REG_CX, height * 256 + groups),
                    (UC_X86_REG_SI, 1 + (height - 1) * 200 if stride < 0 else 1),
                    (UC_X86_REG_DI, 0),
                )
                for register, value in registers:
                    cpu.reg_write(register, value)
                cpu.mem_write(0x7fffc, b"\x00\x80")
                cpu.emu_start(0x10000 + (0x3d60 if flags & 0x80 else 0x393f),
                              0x18000, count=100000)
                original = b"".join(bytes(cpu.mem_read(0x60000 + y * 160, groups * 8))
                                    for y in range(height))
                if native != original:
                    raise SystemExit(f"panel mismatch flags={flags:02x} groups={groups} height={height}")
                count += 1
    print(f"{count} native panel copies matched original execution")


if __name__ == "__main__":
    main()
